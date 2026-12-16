// The daylight rig: values from the tiles, one rig per map, updated in place by a re-import.
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "EngineUtils.h"
#include "L2TestWorld.h"
#include "L2TileManifest.h"
#include "L2WorldDaylight.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
FL2TileManifest Tile(const TCHAR* Name, double SunYaw, TOptional<FLinearColor> FogColor, float Start, float End)
{
	FL2TileManifest T;
	T.Tile = Name;
	T.Sun.Emplace();
	T.Sun->Rotation = FRotator(-60.0, SunYaw, 0.0);
	T.Sun->Color = FLinearColor(1.f, 0.9f, 0.8f);
	T.Fog.Emplace();
	T.Fog->Color = FogColor;
	T.Fog->StartCm = Start;
	T.Fog->EndCm = End;
	return T;
}

template <typename T>
TArray<T*> All(UWorld* World)
{
	TArray<T*> Out;
	for (TActorIterator<T> It(World); It; ++It)
	{
		Out.Add(*It);
	}
	return Out;
}
} // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FL2DaylightFromTilesTest, "L2Import.World.Daylight.FromTiles",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FL2DaylightFromTilesTest::RunTest(const FString& Parameters)
{
	const FLinearColor Grey(0.64f, 0.67f, 0.68f);
	const FL2Daylight D = L2WorldDaylight::FromTiles(
		{Tile(TEXT("16_24"), 90.0, {}, 12000.f, 60000.f), Tile(TEXT("16_25"), 90.0, {}, 12000.f, 60000.f),
		 Tile(TEXT("17_25"), 45.0, Grey, 8000.f, 40000.f)});
	TestEqual(TEXT("the most common sun"), D.SunRotation, FRotator(-60.0, 90.0, 0.0));
	TestEqual(TEXT("sun colour"), D.SunColor, FLinearColor(1.f, 0.9f, 0.8f));
	TestTrue(TEXT("the first fog that has a colour"), D.FogColor == TOptional<FLinearColor>(Grey));
	TestEqual(TEXT("its start"), D.FogStartCm, 8000.f);
	TestEqual(TEXT("95% opaque at its end: 1000 * ln(20) / (end - start)"), D.FogDensity, 1000.f * FMath::Loge(20.f) / 32000.f,
	          1e-6f);
	const FL2Daylight None = L2WorldDaylight::FromTiles({});
	TestEqual(TEXT("no tile: a high sun"), None.SunRotation, FRotator(-50.0, 0.0, 0.0));
	TestFalse(TEXT("no tile: no fog colour"), None.FogColor.IsSet());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FL2DaylightUpdateTest, "L2Import.World.Daylight.Update",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FL2DaylightUpdateTest::RunTest(const FString& Parameters)
{
	FL2TestWorld W(TEXT("L2DaylightTest"));
	// A light the editor's default level makes: it is not ours, and it goes.
	W.World->SpawnActor<ADirectionalLight>();
	FL2Daylight D;
	D.SunRotation = FRotator(-60.0, 90.0, 0.0);
	D.FogColor = FLinearColor(0.5f, 0.5f, 0.5f);
	D.FogStartCm = 12000.f;
	D.FogDensity = 0.06f;
	const FL2DaylightResult First = L2WorldDaylight::Update(W.World, D);
	TestEqual(TEXT("six actors made"), First.Made, 6);
	TestEqual(TEXT("the stray sun removed"), First.Removed, 1);
	D.SunRotation = FRotator(-30.0, 10.0, 0.0);
	const FL2DaylightResult Second = L2WorldDaylight::Update(W.World, D);
	TestEqual(TEXT("updated in place"), Second.Made, 0);
	TestEqual(TEXT("nothing to remove"), Second.Removed, 0);
	const TArray<ADirectionalLight*> Suns = All<ADirectionalLight>(W.World);
	if (!TestEqual(TEXT("one sun"), Suns.Num(), 1))
	{
		return false;
	}
	TestTrue(TEXT("tagged"), Suns[0]->Tags.Contains(FName(L2WorldDaylight::Tag)));
	TestTrue(TEXT("the new direction"), Suns[0]->GetActorRotation().Equals(FRotator(-30.0, 10.0, 0.0), 1e-3));
	TestTrue(TEXT("lights the atmosphere"), Suns[0]->GetComponent()->IsUsedAsAtmosphereSunLight());
	const TArray<ASkyLight*> Skies = All<ASkyLight>(W.World);
	TestTrue(TEXT("one real-time sky light"), Skies.Num() == 1 && Skies[0]->GetLightComponent()->bRealTimeCapture);
	const TArray<AExponentialHeightFog*> Fogs = All<AExponentialHeightFog>(W.World);
	if (TestEqual(TEXT("one fog"), Fogs.Num(), 1))
	{
		const UExponentialHeightFogComponent* F = Fogs[0]->GetComponent();
		TestEqual(TEXT("fog start"), F->StartDistance, 12000.f);
		TestEqual(TEXT("fog density"), F->FogDensity, 0.06f);
		TestEqual(TEXT("fog colour"), F->FogInscatteringLuminance, FLinearColor(0.5f, 0.5f, 0.5f));
	}
	const TArray<APostProcessVolume*> Volumes = All<APostProcessVolume>(W.World);
	if (TestEqual(TEXT("one post-process volume"), Volumes.Num(), 1))
	{
		// World Partition loads only the tiles' boxes; a spatially loaded rig actor at the origin would
		// be unseen by the next import, which would spawn another.
		TestFalse(TEXT("the volume is always loaded"), Volumes[0]->GetIsSpatiallyLoaded());
		const FPostProcessSettings& S = Volumes[0]->Settings;
		TestTrue(TEXT("unbound"), Volumes[0]->bUnbound);
		TestTrue(TEXT("Lumen GI"), S.bOverride_DynamicGlobalIlluminationMethod &&
		                               S.DynamicGlobalIlluminationMethod == EDynamicGlobalIlluminationMethod::Lumen);
		TestTrue(TEXT("Lumen reflections"),
		         S.bOverride_ReflectionMethod && S.ReflectionMethod == EReflectionMethod::Lumen);
	}
	D.FogColor.Reset();
	L2WorldDaylight::Update(W.World, D);
	TestEqual(TEXT("no fog colour: back to UE's default"), Fogs[0]->GetComponent()->FogInscatteringLuminance, FLinearColor::Black);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FL2DaylightOlderRigTest, "L2Import.World.Daylight.OlderRig",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FL2DaylightOlderRigTest::RunTest(const FString& Parameters)
{
	// The first 3C import left an unbound, spatially loaded volume; an unbound volume refuses
	// SetIsSpatiallyLoaded (a check() that ends the editor), so the update must go around it.
	FL2TestWorld W(TEXT("L2DaylightOlderRig"));
	APostProcessVolume* Old = W.World->SpawnActor<APostProcessVolume>();
	Old->Tags.Add(FName(L2WorldDaylight::Tag));
	Old->bUnbound = true;
	TestTrue(TEXT("the older volume is spatially loaded"), Old->GetIsSpatiallyLoaded());
	const FL2DaylightResult R = L2WorldDaylight::Update(W.World, FL2Daylight());
	TestEqual(TEXT("found, not doubled"), All<APostProcessVolume>(W.World).Num(), 1);
	TestEqual(TEXT("the other five made"), R.Made, 5);
	TestFalse(TEXT("now always loaded"), Old->GetIsSpatiallyLoaded());
	TestTrue(TEXT("still unbound"), Old->bUnbound);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FL2DaylightFromDirTest, "L2Import.World.Daylight.FromDir",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FL2DaylightFromDirTest::RunTest(const FString& Parameters)
{
	// Every normalized tile counts, not only the ones a run re-imports.
	const FString Dir = FPaths::AutomationTransientDir() / TEXT("L2DaylightTiles");
	IFileManager::Get().DeleteDirectory(*Dir, false, true);
	const auto Write = [&](const TCHAR* Tile, const TCHAR* Sun)
	{
		const FString Json = FString::Printf(TEXT(R"({"schema_version": "1", "tile": "%s", "map": "%s_Classic",
  "source_manifest": "10_raw/World/%s/manifest.json", "scale_cm_per_unit": 4.0, "terrain": {},
  "placements": [], "unresolved": [], "deleted_actors": 0, "bsp": null, "lights": [], "unlit_lights": 0,
  "sun": %s, "fog": null, "emitters": []})"), Tile, Tile, Tile, Sun);
		FFileHelper::SaveStringToFile(Json, *(Dir / Tile / TEXT("tile.json")));
	};
	const TCHAR* East = TEXT(R"({"actor": "S", "rotation_deg": [-60.0, 90.0, 0.0], "color": [1.0, 1.0, 1.0], "brightness": 64.0})");
	Write(TEXT("16_24"), East);
	Write(TEXT("16_25"), East);
	Write(TEXT("17_25"), TEXT("null"));
	FString Error;
	const TOptional<FL2Daylight> D = L2WorldDaylight::FromTileDir(Dir, Error);
	TestTrue(TEXT("read"), D.IsSet() && Error.IsEmpty());
	TestTrue(TEXT("the batch's sun, though one tile has none"), D.IsSet() && D->SunRotation == FRotator(-60.0, 90.0, 0.0));
	FFileHelper::SaveStringToFile(FString(TEXT("{")), *(Dir / TEXT("17_24") / TEXT("tile.json")));
	TestFalse(TEXT("a broken tile.json is an error"), L2WorldDaylight::FromTileDir(Dir, Error).IsSet());
	TestTrue(TEXT("naming it"), Error.Contains(TEXT("17_24")));
	IFileManager::Get().DeleteDirectory(*Dir, false, true);
	return true;
}

#endif
