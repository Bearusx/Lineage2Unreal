// Copyright: private project. The plugin loads and its modules are present.
#include "Misc/AutomationTest.h"
#include "Modules/ModuleManager.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FL2ImportSmokeTest, "L2Import.Core.Smoke",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FL2ImportSmokeTest::RunTest(const FString& Parameters)
{
	for (const TCHAR* Module : {TEXT("L2ImportCore"), TEXT("L2ImportAssets"), TEXT("L2ImportCommandlet")})
	{
		TestTrue(FString::Printf(TEXT("%s loaded"), Module), FModuleManager::Get().IsModuleLoaded(Module));
	}
	return true;
}

#endif
