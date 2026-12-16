// A whole run in-process: two indexes, one good object, one broken, saving to disk, the report.
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "L2ImportRun.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "L2TestWorkspace.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
const TCHAR* BadRel = TEXT("20_normalized/Environment/Props/Test/Bad/object.json");
const TCHAR* BrokenRel = TEXT("20_normalized/Environment/Props/Test/Broken/object.json"); // fails at its mesh
const TCHAR* Root = TEXT("/Temp/L2ImportTests/Run");

FString AssetFile(const FString& PackageName)
{
	return FPackageName::LongPackageNameToFilename(PackageName, FPackageName::GetAssetPackageExtension());
}

FString WriteIndex(const FString& Ws, const TCHAR* Package, std::initializer_list<const TCHAR*> Objects)
{
	FString Json = FString::Printf(TEXT(R"({"schema_version": "1", "package": "%s", "objects": [)"), Package);
	bool bFirst = true;
	for (const TCHAR* O : Objects)
	{
		Json += FString::Printf(TEXT("%s\"%s\""), bFirst ? TEXT("") : TEXT(", "), O);
		bFirst = false;
	}
	Json += TEXT("], \"empty_slots\": 1}"); // the shape normalize writes
	const FString Path = Ws / TEXT("20_normalized") / FString(Package) + TEXT(".index.json");
	FFileHelper::SaveStringToFile(Json, *Path);
	return Path;
}
} // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FL2ImportRunTest, "L2Import.Assets.Run",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FL2ImportRunTest::RunTest(const FString& Parameters)
{
	const FString Ws = L2TestWorkspace::MakeWorkspace(TEXT("L2RunWs"), TEXT("masked"));
	FString Box;
	FFileHelper::LoadFileToString(Box, *(Ws / L2TestWorkspace::BoxRel));
	FFileHelper::SaveStringToFile(Box.Replace(TEXT("Texture/wall.png"), TEXT("Texture/gone.png")), *(Ws / BadRel));
	FFileHelper::SaveStringToFile(Box.Replace(TEXT("StaticMesh/Box.gltf"), TEXT("StaticMesh/Gone.gltf")), *(Ws / BrokenRel));
	IFileManager::Get().DeleteDirectory(*FPackageName::LongPackageNameToFilename(Root), false, true);

	FL2RunOptions Options;
	Options.Workspace = Ws;
	// Box is listed by both indexes: imported once.
	Options.Indexes = {WriteIndex(Ws, TEXT("A_S"), {L2TestWorkspace::BoxRel, BadRel, BrokenRel}),
	                   WriteIndex(Ws, TEXT("B_S"), {L2TestWorkspace::BoxRel})};
	Options.ContentRoot = Root;
	Options.MastersFolder = FString(Root) / TEXT("L2/Materials/Masters");
	Options.GcEvery = 1;
	const auto Run = L2ImportRun::Run(Options);
	if (!TestTrue(TEXT("run ok"), Run.HasValue()))
	{
		AddError(Run.GetError());
		return false;
	}
	const FL2ImportReport& Report = Run.GetValue();
	TestEqual(TEXT("objects once"), Report.Objects.Num(), 3);
	TestEqual(TEXT("two failures"), Report.FailedCount(), 2);
	// Broken made its texture and MIs before its mesh failed: none of it may stay in memory.
	TestNull(TEXT("failed object's MI freed"),
	         FindObject<UObject>(nullptr, TEXT("/Temp/L2ImportTests/Run/L2/Environment/Props/Test/Broken/Materials/MI_wall.MI_wall")));
	TestNull(TEXT("failed object's texture freed"),
	         FindObject<UObject>(nullptr, TEXT("/Temp/L2ImportTests/Run/L2/Environment/Props/Test/Broken/Textures/T_wall.T_wall")));
	TestTrue(TEXT("box ok"), Report.Objects[0].Ok());
	TestTrue(TEXT("bad names png"), !Report.Objects[1].Ok() && Report.Objects[1].Errors[0].Contains(TEXT("gone.png")));
	TestTrue(TEXT("memory measured"), Report.PeakMemoryMiB > 0);
	for (const FString& Asset : Report.Objects[0].Assets)
	{
		TestTrue(FString::Printf(TEXT("%s saved"), *Asset), FPaths::FileExists(AssetFile(Asset)));
	}
	TestEqual(TEXT("box assets"), Report.Objects[0].Assets.Num(), 5);
	const FString BadFolder = FString(Root) / TEXT("L2/Environment/Props/Test/Bad");
	TArray<FString> BadFiles;
	IFileManager::Get().FindFilesRecursive(BadFiles, *FPackageName::LongPackageNameToFilename(BadFolder), TEXT("*.uasset"), true, false);
	TestEqual(TEXT("nothing of the broken object saved"), BadFiles.Num(), 0);
	for (const TCHAR* Kind : {TEXT("Masked"), TEXT("Opaque"), TEXT("Invisible")})
	{
		TestTrue(FString::Printf(TEXT("master %s saved"), Kind),
		         FPaths::FileExists(AssetFile(Options.MastersFolder / FString::Printf(TEXT("M_L2_%s"), Kind))));
	}

	// Run-level errors: no index, unreadable index, wrong schema, object outside the workspace tree.
	FL2RunOptions Empty = Options;
	Empty.Indexes.Reset();
	TestTrue(TEXT("no index"), L2ImportRun::Run(Empty).HasError());
	FL2RunOptions Missing = Options;
	Missing.Indexes = {Ws / TEXT("20_normalized/Nope.index.json")};
	const auto MissingRun = L2ImportRun::Run(Missing);
	TestTrue(TEXT("missing index names it"), MissingRun.HasError() && MissingRun.GetError().Contains(TEXT("Nope.index.json")));
	FL2RunOptions Old = Options;
	const FString OldIndex = Ws / TEXT("20_normalized/Old.index.json");
	FFileHelper::SaveStringToFile(TEXT(R"({"schema_version": "0", "package": "Old", "objects": []})"), *OldIndex);
	Old.Indexes = {OldIndex};
	const auto OldRun = L2ImportRun::Run(Old);
	TestTrue(TEXT("old index"), OldRun.HasError() && OldRun.GetError().Contains(TEXT("schema_version")));
	FL2RunOptions Unknown = Options;
	const FString UnknownIndex = Ws / TEXT("20_normalized/Unknown.index.json");
	FFileHelper::SaveStringToFile(TEXT(R"({"schema_version": "1", "package": "U", "objects": [], "empty_slots": 0, "extra": 1})"),
	                              *UnknownIndex);
	Unknown.Indexes = {UnknownIndex};
	const auto UnknownRun = L2ImportRun::Run(Unknown);
	TestTrue(TEXT("unknown key"), UnknownRun.HasError() && UnknownRun.GetError().Contains(TEXT("extra")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FL2ImportArgsTest, "L2Import.Assets.RunArgs",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FL2ImportArgsTest::RunTest(const FString& Parameters)
{
	const auto Ok = L2ImportRun::ParseArgs(
		TEXT(R"(-workspace="/a b/ws" -index="/a b/ws/20_normalized/X_S.index.json,/a b/ws/20_normalized/Y_S.index.json" -report="/a b/r.json")"));
	if (!TestTrue(TEXT("parsed"), Ok.HasValue()))
	{
		AddError(Ok.GetError());
		return false;
	}
	TestEqual(TEXT("workspace"), Ok.GetValue().Options.Workspace, FString(TEXT("/a b/ws")));
	TestEqual(TEXT("indexes"), Ok.GetValue().Options.Indexes.Num(), 2);
	TestEqual(TEXT("report"), Ok.GetValue().ReportPath, FString(TEXT("/a b/r.json")));
	TestEqual(TEXT("production root"), Ok.GetValue().Options.ContentRoot, FString(TEXT("/Game")));
	// Unquoted (how the pipeline passes it when no path has a space): FParse stops at commas by default.
	const auto Unquoted = L2ImportRun::ParseArgs(TEXT("-workspace=/ws -index=/ws/a.index.json,/ws/b.index.json -report=/r.json"));
	TestTrue(TEXT("unquoted parsed"), Unquoted.HasValue() && Unquoted.GetValue().Options.Indexes.Num() == 2);
	const auto Commas = L2ImportRun::ParseArgs(TEXT("-workspace=/w,s -index=/ws/a.index.json -report=/r,1.json"));
	TestTrue(TEXT("commas in workspace and report"), Commas.HasValue() && Commas.GetValue().Options.Workspace == TEXT("/w,s") &&
	                                                      Commas.GetValue().ReportPath == TEXT("/r,1.json"));
	if (Commas.HasError())
	{
		AddError(Commas.GetError());
	}

	const auto NoReport = L2ImportRun::ParseArgs(TEXT("-workspace=/ws -index=/ws/x.index.json"));
	TestTrue(TEXT("report required"), NoReport.HasError() && NoReport.GetError().Contains(TEXT("-report")));
	const auto Relative = L2ImportRun::ParseArgs(TEXT("-workspace=ws -index=/ws/x.index.json -report=/r.json"));
	TestTrue(TEXT("absolute paths"), Relative.HasError() && Relative.GetError().Contains(TEXT("absolute")));
	return true;
}

#endif
