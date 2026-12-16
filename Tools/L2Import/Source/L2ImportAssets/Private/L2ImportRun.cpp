#include "L2ImportRun.h"

#include "Dom/JsonObject.h"
#include "HAL/PlatformMemory.h"
#include "HAL/PlatformTime.h"
#include "L2MasterMaterials.h"
#include "L2ObjectImporter.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "UObject/UObjectGlobals.h"
#include "UObject/UObjectHash.h"

namespace
{
/** The object.json paths one normalize index lists (PackageIndex in the pipeline's normalize stage:
 *  schema_version "1", package, objects, empty_slots; an unknown key is an error). */
TValueOrError<TArray<FString>, FString> ReadIndex(const FString& Path)
{
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *Path))
	{
		return MakeError(FString::Printf(TEXT("%s: cannot read the index"), *Path));
	}
	TSharedPtr<FJsonObject> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
	{
		return MakeError(FString::Printf(TEXT("%s: not JSON"), *Path));
	}
	FString Version;
	if (!Root->TryGetStringField(TEXT("schema_version"), Version) || Version != TEXT("1"))
	{
		return MakeError(FString::Printf(TEXT("%s: schema_version must be \"1\" (run normalize again)"), *Path));
	}
	for (const TPair<FString, TSharedPtr<FJsonValue>>& Field : Root->Values)
	{
		static const TSet<FString> Known = {TEXT("schema_version"), TEXT("package"), TEXT("objects"), TEXT("empty_slots")};
		if (!Known.Contains(Field.Key))
		{
			return MakeError(FString::Printf(TEXT("%s: unknown key \"%s\""), *Path, *Field.Key));
		}
	}
	const TArray<TSharedPtr<FJsonValue>>* Objects = nullptr;
	FString Package;
	if (!Root->TryGetStringField(TEXT("package"), Package) || !Root->TryGetArrayField(TEXT("objects"), Objects))
	{
		return MakeError(FString::Printf(TEXT("%s: needs a package string and an objects array"), *Path));
	}
	TArray<FString> Out;
	for (const TSharedPtr<FJsonValue>& Value : *Objects)
	{
		FString Rel;
		if (!Value->TryGetString(Rel))
		{
			return MakeError(FString::Printf(TEXT("%s: objects[%d] is not a string"), *Path, Out.Num()));
		}
		Out.Add(MoveTemp(Rel));
	}
	return MakeValue(MoveTemp(Out));
}

/** Saves `Package` to its file under the content root's mount point. */
bool Save(UPackage* Package, FString& OutError)
{
	FString File;
	if (!FPackageName::TryConvertLongPackageNameToFilename(Package->GetName(), File, FPackageName::GetAssetPackageExtension()))
	{
		OutError = FString::Printf(TEXT("%s: no file location (is its root mounted?)"), *Package->GetName());
		return false;
	}
	FSavePackageArgs Args;
	Args.TopLevelFlags = RF_Public | RF_Standalone;
	Args.SaveFlags = SAVE_NoError;
	Args.bSlowTask = false;
	if (!UPackage::SavePackage(Package, nullptr, *File, Args))
	{
		OutError = FString::Printf(TEXT("%s: save to %s failed"), *Package->GetName(), *File);
		return false;
	}
	return true;
}

/** Lets GC free a saved package's objects: the run never touches them again. */
void Release(UPackage* Package)
{
	ForEachObjectWithPackage(Package, [](UObject* Object) {
		Object->ClearFlags(RF_Standalone);
		return true;
	});
}
} // namespace

namespace L2ImportRun
{
TValueOrError<FL2RunArgs, FString> ParseArgs(const FString& Params)
{
	FL2RunArgs Args;
	FString Indexes;
	const TCHAR* Cmd = *Params;
	if (!FParse::Value(Cmd, TEXT("-workspace="), Args.Options.Workspace, /*bShouldStopOnSeparator=*/false) || !FParse::Value(Cmd, TEXT("-index="), Indexes, /*bShouldStopOnSeparator=*/false) ||
	    !FParse::Value(Cmd, TEXT("-report="), Args.ReportPath, /*bShouldStopOnSeparator=*/false))
	{
		return MakeError(FString(TEXT("usage: -run=L2Import -workspace=<abs> -index=<abs>[,<abs>...] -report=<abs>")));
	}
	Indexes.ParseIntoArray(Args.Options.Indexes, TEXT(","));
	TArray<FString> All = Args.Options.Indexes;
	All.Add(Args.Options.Workspace);
	All.Add(Args.ReportPath);
	for (const FString& Path : All)
	{
		if (FPaths::IsRelative(Path))
		{
			return MakeError(FString::Printf(TEXT("%s: paths must be absolute"), *Path));
		}
	}
	return MakeValue(MoveTemp(Args));
}

TValueOrError<FL2ImportReport, FString> Run(const FL2RunOptions& Options)
{
	const double Start = FPlatformTime::Seconds();
	if (Options.Indexes.IsEmpty())
	{
		return MakeError(FString(TEXT("no index given")));
	}
	TArray<FString> Objects;
	for (const FString& Index : Options.Indexes)
	{
		auto Listed = ReadIndex(Index);
		if (Listed.HasError())
		{
			return MakeError(Listed.StealError());
		}
		for (FString& Rel : Listed.GetValue())
		{
			Objects.AddUnique(MoveTemp(Rel));
		}
	}

	FL2ImportReport Report;
	FL2MasterMaterials Masters(Options.MastersFolder);
	FL2ObjectImporter Importer(Options.Workspace, Options.ContentRoot, Masters);
	for (int32 I = 0; I < Objects.Num(); ++I)
	{
		TArray<UPackage*> Packages;
		FL2ObjectResult Result = Importer.Import(Objects[I], Packages);
		for (UPackage* Package : Masters.TakeChanged()) // before the instances that use them (2B M1)
		{
			FString Error;
			if (!Save(Package, Error))
			{
				return MakeError(Error);
			}
		}
		for (UPackage* Package : Result.Ok() ? Packages : TArray<UPackage*>())
		{
			FString Error;
			if (!Save(Package, Error))
			{
				Result.Errors.Add(Error); // packages saved before it stay: the object is reported failed
			}
		}
		for (UPackage* Package : Packages) // failed objects too: their in-memory edits are dropped
		{
			Release(Package);
		}
		UE_LOG(LogTemp, Display, TEXT("L2Import: [%d/%d] %s %s"), I + 1, Objects.Num(), Result.Ok() ? TEXT("ok") : TEXT("FAILED"),
		       *Objects[I]);
		Report.Objects.Add(MoveTemp(Result));
		if (Options.GcEvery > 0 && (I + 1) % Options.GcEvery == 0)
		{
			CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
		}
	}
	Report.Seconds = FPlatformTime::Seconds() - Start;
	Report.PeakMemoryMiB = static_cast<int64>(FPlatformMemory::GetStats().PeakUsedPhysical / (1024 * 1024));
	return MakeValue(MoveTemp(Report));
}
} // namespace L2ImportRun
