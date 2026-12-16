#include "L2ImportReport.h"

#include "Algo/Count.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonWriter.h"

namespace
{
using FWriter = TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>;

void WriteStrings(FWriter& W, const TCHAR* Key, const TArray<FString>& Values)
{
	W.WriteArrayStart(Key);
	for (const FString& Value : Values)
	{
		W.WriteValue(Value);
	}
	W.WriteArrayEnd();
}

void WriteVector(FWriter& W, const TCHAR* Key, const FVector3f& V)
{
	// As doubles: the float overload prints ~6 significant digits (0.04 cm lost at 10 000 cm).
	W.WriteArrayStart(Key);
	W.WriteValue(static_cast<double>(V.X));
	W.WriteValue(static_cast<double>(V.Y));
	W.WriteValue(static_cast<double>(V.Z));
	W.WriteArrayEnd();
}
} // namespace

int32 FL2ImportReport::FailedCount() const
{
	return Algo::CountIf(Objects, [](const FL2ObjectResult& O) { return !O.Ok(); });
}

FString FL2ImportReport::ToJson() const
{
	FString Out;
	const TSharedRef<FWriter> W = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Out);
	W->WriteObjectStart();
	W->WriteValue(TEXT("schema_version"), TEXT("1"));
	W->WriteValue(TEXT("seconds"), Seconds);
	W->WriteValue(TEXT("peak_memory_mib"), PeakMemoryMiB);
	W->WriteArrayStart(TEXT("objects"));
	for (const FL2ObjectResult& O : Objects)
	{
		W->WriteObjectStart();
		W->WriteValue(TEXT("object_json"), O.ObjectJson);
		W->WriteValue(TEXT("ok"), O.Ok());
		WriteStrings(*W, TEXT("assets"), O.Assets);
		W->WriteArrayStart(TEXT("meshes"));
		for (const FL2MeshBounds& B : O.Meshes)
		{
			W->WriteObjectStart();
			W->WriteValue(TEXT("mesh"), B.Mesh);
			WriteVector(*W, TEXT("min_cm"), B.MinCm);
			WriteVector(*W, TEXT("max_cm"), B.MaxCm);
			W->WriteValue(TEXT("sections"), B.Sections);
			W->WriteObjectEnd();
		}
		W->WriteArrayEnd();
		WriteStrings(*W, TEXT("warnings"), O.Warnings);
		WriteStrings(*W, TEXT("errors"), O.Errors);
		W->WriteObjectEnd();
	}
	W->WriteArrayEnd();
	W->WriteObjectEnd();
	W->Close();
	return Out;
}

bool FL2ImportReport::WriteAtomic(const FString& Path, FString& Error) const
{
	const FString Part = Path + TEXT(".part");
	if (!FFileHelper::SaveStringToFile(ToJson(), *Part, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		Error = FString::Printf(TEXT("cannot write %s"), *Part);
		return false;
	}
	if (!IFileManager::Get().Move(*Path, *Part, true, true))
	{
		IFileManager::Get().Delete(*Part);
		Error = FString::Printf(TEXT("cannot move %s to %s"), *Part, *Path);
		return false;
	}
	return true;
}
