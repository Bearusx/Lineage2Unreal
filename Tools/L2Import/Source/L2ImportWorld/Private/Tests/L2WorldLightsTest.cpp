// A tile's lights: one UE light per tile.json light, tagged with the tile (so PlaceTile removes them),
// with the L2 colour, candela, radius and cone, and a light function for flicker and pulse.
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/PointLight.h"
#include "Engine/SpotLight.h"
#include "EngineUtils.h"
#include "L2TestWorld.h"
#include "L2TileManifest.h"
#include "L2WorldActors.h"
#include "L2WorldLights.h"
#include "Materials/Material.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
const TCHAR* Functions = TEXT("/Temp/L2ImportTests/LightFunctions");

FL2TileLight Light(const TCHAR* Actor, bool bSpot, EL2LightEffect Effect)
{
	FL2TileLight L;
	L.Actor = Actor;
	L.bSpot = bSpot;
	L.LocationCm = FVector(100.0, 200.0, 300.0);
	L.Rotation = bSpot ? FRotator(-90.0, 0.0, 0.0) : FRotator::ZeroRotator;
	L.Color = FLinearColor(1.f, 0.5f, 0.25f);
	L.IntensityCd = 65.f;
	L.RadiusCm = 5100.f;
	L.ConeDeg = bSpot ? 22.5f : 0.f;
	L.Effect = Effect;
	return L;
}

FL2TileManifest Tile()
{
	FL2TileManifest T;
	T.Tile = TEXT("17_25");
	T.Map = TEXT("17_25_Classic");
	T.Lights = {Light(TEXT("Light8"), false, EL2LightEffect::Steady), Light(TEXT("Light9"), true, EL2LightEffect::Flicker),
	            Light(TEXT("StaticMeshActor5_Fire"), false, EL2LightEffect::Pulse)};
	T.Lights[2].bFire = true;
	return T;
}
} // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FL2WorldLightsTest, "L2Import.World.Lights",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FL2WorldLightsTest::RunTest(const FString& Parameters)
{
	FL2TestWorld W(TEXT("L2LightsTest"));
	const FL2TileManifest T = Tile();
	const FL2TileLightsResult R = L2WorldLights::PlaceLights(W.World, T, Functions);
	for (const FString& E : R.Errors)
	{
		AddError(E);
	}
	TestEqual(TEXT("three lights"), R.Placed, 3);
	TestEqual(TEXT("one of them a firelight"), R.Fires, 1);
	TestEqual(TEXT("tagged with the tile: PlaceTile removes them"), L2WorldActors::TileActors(W.World, T.Tile).Num(), 3);

	APointLight* Point = FindObject<APointLight>(W.World->PersistentLevel, *L2WorldActors::ActorName(T.Tile, TEXT("Light8")));
	if (TestNotNull(TEXT("the point light, named as a placement"), Point))
	{
		const UPointLightComponent* C = Cast<UPointLightComponent>(Point->GetLightComponent());
		TestTrue(TEXT("candela"), C->IntensityUnits == ELightUnits::Candelas);
		TestEqual(TEXT("intensity"), C->Intensity, 65.f);
		TestEqual(TEXT("radius"), C->AttenuationRadius, 5100.f);
		TestEqual(TEXT("location"), Point->GetActorLocation(), FVector(100.0, 200.0, 300.0));
		TestTrue(TEXT("colour"), C->GetLightColor().Equals(FLinearColor(1.f, 0.5f, 0.25f), 0.01f));
		TestNull(TEXT("steady: no light function"), C->LightFunctionMaterial.Get());
		TestTrue(TEXT("movable: Lumen lights it"), C->Mobility == EComponentMobility::Movable);
	}
	ASpotLight* Spot = FindObject<ASpotLight>(W.World->PersistentLevel, *L2WorldActors::ActorName(T.Tile, TEXT("Light9")));
	if (TestNotNull(TEXT("the spot light"), Spot))
	{
		const USpotLightComponent* C = Cast<USpotLightComponent>(Spot->GetLightComponent());
		TestEqual(TEXT("cone"), C->OuterConeAngle, 22.5f);
		TestTrue(TEXT("shines down"), Spot->GetActorForwardVector().Equals(FVector(0.0, 0.0, -1.0), 1e-4));
		const UMaterialInterface* F = C->LightFunctionMaterial;
		TestTrue(TEXT("flickers"), F != nullptr && F->GetMaterial()->GetName() == TEXT("M_L2_LightFlicker"));
	}
	APointLight* Fire =
		FindObject<APointLight>(W.World->PersistentLevel, *L2WorldActors::ActorName(T.Tile, TEXT("StaticMeshActor5_Fire")));
	if (TestNotNull(TEXT("the firelight"), Fire))
	{
		const UMaterialInterface* F = Fire->GetLightComponent()->LightFunctionMaterial;
		TestTrue(TEXT("pulses"), F != nullptr && F->GetMaterial()->GetName() == TEXT("M_L2_LightPulse"));
		const UMaterial* M = F ? F->GetMaterial() : nullptr;
		TestTrue(TEXT("a light function"), M != nullptr && M->MaterialDomain == MD_LightFunction);
	}
	return true;
}

#endif
