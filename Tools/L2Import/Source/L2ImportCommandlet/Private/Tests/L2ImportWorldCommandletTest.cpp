// The commandlet in process, for what it decides itself: its exit codes and when it writes a report.
// What a run imports and measures is L2Import.World.Run's (and Task 8's real run's).
#include "HAL/FileManager.h"
#include "L2ImportWorldCommandlet.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FL2ImportWorldCommandletTest, "L2Import.World.Commandlet",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FL2ImportWorldCommandletTest::RunTest(const FString& Parameters)
{
	const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::AutomationTransientDir() / TEXT("L2ImportWorldCommandlet"));
	const FString Report = Dir / TEXT("report.json");
	IFileManager::Get().Delete(*Report);
	UL2ImportWorldCommandlet* Commandlet = NewObject<UL2ImportWorldCommandlet>();

	AddExpectedError(TEXT("L2ImportWorld:"), EAutomationExpectedErrorFlags::Contains, 2);
	TestEqual(TEXT("bad arguments: exit 2"), Commandlet->Main(TEXT("-workspace=/ws -map=/Game/M -report=") + Report), 2);
	TestFalse(TEXT("and no report"), IFileManager::Get().FileExists(*Report));
	// -check never creates the map: an absent one fails the run before any tile.
	const FString Absent = FString::Printf(TEXT("-workspace=%s -map=/Game/L2Tests/NoSuchMap -tile=17_25 -report=%s -check"), *Dir, *Report);
	TestEqual(TEXT("a check of an absent map: exit 2"), Commandlet->Main(Absent), 2);
	TestFalse(TEXT("and no report"), IFileManager::Get().FileExists(*Report));
	return true;
}

#endif
