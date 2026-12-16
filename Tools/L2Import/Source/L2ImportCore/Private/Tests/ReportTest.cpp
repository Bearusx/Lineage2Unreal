// The import report (schemas/ue-import-report.schema.json, mirrored by the pipeline's S5 model).
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "L2ImportReport.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FL2ReportTest, "L2Import.Core.Report",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FL2ReportTest::RunTest(const FString& Parameters)
{
	FL2ImportReport Report;
	FL2ObjectResult& Ok = Report.Objects.AddDefaulted_GetRef();
	Ok.ObjectJson = TEXT("20_normalized/Environment/Props/A/X/object.json");
	Ok.Assets = {TEXT("/Game/L2/Environment/Props/A/X/Meshes/SM_X")};
	Ok.Meshes.Add({TEXT("SM_X"), FVector3f(-1.f, -2.f, 0.f), FVector3f(1.f, 2.f, 3.5f), 2});
	Ok.Warnings = {TEXT("MI_a: Darken drawn as Modulate")};
	FL2ObjectResult& Bad = Report.Objects.AddDefaulted_GetRef();
	Bad.ObjectJson = TEXT("20_normalized/Environment/Props/A/Y/object.json");
	Bad.Errors = {TEXT("T_b: cannot read 10_raw/b.png")};
	Report.Seconds = 1.5;
	Report.PeakMemoryMiB = 812;

	// Large walls span 10 000 cm: the report must keep float precision (S6 checks bounds to 0.01 cm).
	Ok.Meshes.Add({TEXT("SM_Wall"), FVector3f(1113.716f, 0.f, 0.f), FVector3f(10582.04f, 0.f, 0.f), 1});
	TestEqual(TEXT("failed count"), Report.FailedCount(), 1);
	const FString Json = Report.ToJson();
	// The contract with the pipeline: schemas/examples/ue-import-report.json, which the Python tests
	// validate against UeImportReport and the JSON schema. Byte for byte.
	const FString Repo = FPlatformMisc::GetEnvironmentVariable(TEXT("L2UE_REPO")); // set by unreal/scripts/test.sh
	if (Repo.IsEmpty())
	{
		AddError(TEXT("L2UE_REPO is not set: run the tests with unreal/scripts/test.sh"));
		return false;
	}
	const FString Golden = Repo / TEXT("schemas/examples/ue-import-report.json");
	FString Expected;
	TestTrue(TEXT("golden readable"), FFileHelper::LoadFileToString(Expected, *Golden));
	Expected.TrimEndInline();
	if (!TestEqual(TEXT("ToJson equals the golden report"), Json, Expected))
	{
		AddInfo(FString::Printf(TEXT("ToJson: %s"), *Json));
	}

	const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::AutomationTransientDir() / TEXT("L2ReportTest"));
	const FString Path = Dir / TEXT("report.json");
	IFileManager::Get().DeleteDirectory(*Dir, false, true);
	FString Error;
	TestTrue(TEXT("written"), Report.WriteAtomic(Path, Error));
	TestFalse(TEXT("no .part left"), IFileManager::Get().FileExists(*(Path + TEXT(".part"))));
	FString Read;
	TestTrue(TEXT("readable"), FFileHelper::LoadFileToString(Read, *Path) && Read == Json);
	TestFalse(TEXT("unwritable dir fails"), Report.WriteAtomic(TEXT("/dev/null/x/report.json"), Error));
	TestTrue(TEXT("error says where"), Error.Contains(TEXT("/dev/null/x/report.json")));
	return true;
}

#endif
