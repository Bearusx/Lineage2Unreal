// Effects: one lightweight Niagara system per effect.json (sprite emitters, their textures and
// particle materials, all under the FX folder), and the tile's effects placed as Niagara actors.
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "L2EffectManifest.h"
#include "L2Effects.h"
#include "L2TestWorkspace.h"
#include "L2TestWorld.h"
#include "L2TileManifest.h"
#include "L2WorldActors.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "NiagaraActor.h"
#include "NiagaraComponent.h"
#include "NiagaraEmitterHandle.h"
#include "NiagaraSpriteRendererProperties.h"
#include "NiagaraSystem.h"
#include "Stateless/Modules/NiagaraStatelessModule_SubUVAnimation.h"
#include "Stateless/NiagaraStatelessEmitter.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
const TCHAR* Fx = TEXT("/Temp/L2ImportTests/FX");
const TCHAR* EffectRel = TEXT("20_normalized/World/Effects/FX_Test_Fire/effect.json");

const TCHAR* EffectJson = TEXT(R"({
  "schema_version": "1", "name": "FX_Test_Fire", "source": "a test",
  "emitters": [
    {"name": "Flame", "texture_png": "10_raw/Box_T/Texture/wall.png", "blend": "additive",
     "sub_uv": {"columns": 4, "rows": 4, "frames": 16, "mode": "loop", "fps": 30.0},
     "rate_per_s": 18.0, "lifetime_s": [0.5, 1.0], "location_cm": [0.0, 0.0, 80.0], "box_cm": [20.0, 20.0, 10.0],
     "velocity_min_cm_s": [0.0, 0.0, 100.0], "velocity_max_cm_s": [0.0, 0.0, 200.0],
     "acceleration_cm_s2": [0.0, 0.0, 0.0], "size_cm": [150.0, 200.0],
     "size_over_life": [[0.0, 0.7], [0.3, 1.0], [1.0, 0.45]],
     "color_over_life": [[0.0, 2.0, 2.0, 2.0, 0.0], [0.2, 2.0, 2.0, 2.0, 1.0], [1.0, 1.0, 0.5, 0.2, 0.0]],
     "rotation_deg": [-10.0, 10.0], "spin_deg_s": [-5.0, 5.0]},
    {"name": "Smoke", "texture_png": "10_raw/Box_T/Texture/wall.png", "blend": "translucent", "sub_uv": null,
     "rate_per_s": 3.0, "lifetime_s": [2.5, 3.5], "location_cm": [0.0, 0.0, 300.0], "box_cm": [0.0, 0.0, 0.0],
     "velocity_min_cm_s": [0.0, 0.0, 10.0], "velocity_max_cm_s": [0.0, 0.0, 20.0],
     "acceleration_cm_s2": [0.0, 0.0, -5.0], "size_cm": [100.0, 150.0], "size_over_life": [[0.0, 0.6], [1.0, 2.5]],
     "color_over_life": [[0.0, 0.3, 0.3, 0.3, 0.0], [0.5, 0.3, 0.3, 0.3, 0.4], [1.0, 0.3, 0.3, 0.3, 0.0]],
     "rotation_deg": [0.0, 360.0], "spin_deg_s": [-25.0, 25.0]}]
})");

FString Workspace(const TCHAR* Name, const FString& Json = EffectJson)
{
	const FString Root = L2TestWorkspace::MakeWorkspace(Name, TEXT("opaque"));
	FFileHelper::SaveStringToFile(Json, *(Root / EffectRel));
	return Root;
}

const FNiagaraEmitterHandle* Handle(const UNiagaraSystem* S, const TCHAR* Name)
{
	return S->GetEmitterHandles().FindByPredicate([&](const FNiagaraEmitterHandle& H) { return H.GetName() == FName(Name); });
}

/** The emitter's FixedBounds: protected, read the way the editor's details panel does. */
FBox FixedBounds(const UNiagaraStatelessEmitter& E)
{
	const FStructProperty* P = FindFProperty<FStructProperty>(UNiagaraStatelessEmitter::StaticClass(), TEXT("FixedBounds"));
	return P != nullptr ? *P->ContainerPtrToValuePtr<FBox>(&E) : FBox(ForceInit);
}

UNiagaraSpriteRendererProperties* Sprite(const FNiagaraEmitterHandle& H)
{
	const UNiagaraStatelessEmitter* E = H.GetStatelessEmitter();
	return E != nullptr && E->GetRenderers().Num() == 1 ? Cast<UNiagaraSpriteRendererProperties>(E->GetRenderers()[0]) : nullptr;
}
} // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FL2EffectsBuildTest, "L2Import.World.Effects.Build",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FL2EffectsBuildTest::RunTest(const FString& Parameters)
{
	const FString Root = Workspace(TEXT("L2EffectsBuild"));
	FString Error;
	UNiagaraSystem* S = L2Effects::BuildSystem(Root, EffectRel, Fx, Error);
	if (!TestNotNull(TEXT("built"), S))
	{
		AddError(Error);
		return false;
	}
	TestEqual(TEXT("named after the effect"), S->GetName(), FString(TEXT("NS_FX_Test_Fire")));
	TestTrue(TEXT("compiled and ready"), S->IsValid() && S->IsReadyToRun());
	TestEqual(TEXT("two emitters"), S->GetEmitterHandles().Num(), 2);
	const FNiagaraEmitterHandle* Flame = Handle(S, TEXT("Flame"));
	const FNiagaraEmitterHandle* Smoke = Handle(S, TEXT("Smoke"));
	if (!TestNotNull(TEXT("Flame"), Flame) || !TestNotNull(TEXT("Smoke"), Smoke))
	{
		return false;
	}
	TestEqual(TEXT("lightweight"), Flame->GetEmitterMode(), ENiagaraEmitterMode::Stateless);
	const UNiagaraStatelessEmitter* E = Flame->GetStatelessEmitter();
	if (!TestNotNull(TEXT("stateless emitter"), E))
	{
		return false;
	}
	TestEqual(TEXT("one rate spawn"), E->GetNumSpawnInfos(), 1);
	if (E->GetNumSpawnInfos() == 1)
	{
		TestEqual(TEXT("rate"), const_cast<UNiagaraStatelessEmitter*>(E)->GetSpawnInfoByIndex(0)->Rate.Min, 18.f);
	}
	const FBox Bounds = FixedBounds(*E);
	TestTrue(TEXT("bounds hold the spawn box and the rise"),
	         Bounds.IsInside(FVector(20.0, 20.0, 70.0)) && Bounds.IsInside(FVector(0.0, 0.0, 80.0 + 10.0 + 200.0)));
	const auto* SubUv = Cast<UNiagaraStatelessModule_SubUVAnimation>(E->GetModule(UNiagaraStatelessModule_SubUVAnimation::StaticClass()));
	// Niagara's loop moves (frames - 1) frames per loop and wraps over the sheet: 30/15 loops is 30 fps
	TestTrue(TEXT("sub-UV loops 16 frames at 30 fps"), SubUv != nullptr && SubUv->IsModuleEnabled() && SubUv->NumFrames == 16 &&
	                                                       SubUv->AnimationMode == ENSMSubUVAnimation_Mode::InfiniteLoop &&
	                                                       FMath::IsNearlyEqual(SubUv->LoopsPerSecond, 30.f / 15.f));
	UNiagaraSpriteRendererProperties* FlameSprite = Sprite(*Flame);
	UNiagaraSpriteRendererProperties* SmokeSprite = Sprite(*Smoke);
	if (!TestNotNull(TEXT("Flame sprite"), FlameSprite) || !TestNotNull(TEXT("Smoke sprite"), SmokeSprite))
	{
		return false;
	}
	TestEqual(TEXT("4x4 frames"), FlameSprite->SubImageSize, FVector2D(4.0, 4.0));
	TestEqual(TEXT("smoke: one frame"), SmokeSprite->SubImageSize, FVector2D(1.0, 1.0));
	const UMaterialInterface* FlameMaterial = FlameSprite->Material;
	const UMaterialInterface* SmokeMaterial = SmokeSprite->Material;
	TestTrue(TEXT("flame: an additive material instance"),
	         FlameMaterial != nullptr && FlameMaterial->IsA<UMaterialInstanceConstant>() && FlameMaterial->GetBlendMode() == BLEND_Additive);
	TestTrue(TEXT("smoke: a translucent one"), SmokeMaterial != nullptr && SmokeMaterial->GetBlendMode() == BLEND_Translucent);
	UTexture* Texture = nullptr;
	TestTrue(TEXT("its texture is set"), FlameMaterial != nullptr &&
	                                         FlameMaterial->GetTextureParameterValue(FHashedMaterialParameterInfo(L2Effects::TextureParam), Texture) &&
	                                         Texture != nullptr && Texture->GetPathName().StartsWith(Fx));
	const UMaterial* Base = FlameMaterial != nullptr ? FlameMaterial->GetMaterial() : nullptr;
	TestTrue(TEXT("usable on Niagara sprites"), Base != nullptr && Base->GetUsageByFlag(MATUSAGE_NiagaraSprites));

	UNiagaraSystem* Again = L2Effects::BuildSystem(Root, EffectRel, Fx, Error);
	TestTrue(TEXT("an unchanged effect is not rebuilt"), Again == S && Again->GetEmitterHandles().Num() == 2);

	// a changed texture is part of the effect: the system is rebuilt (here: the new PNG is unreadable)
	const TArray<uint8> NotAPng = {1, 2, 3};
	FFileHelper::SaveArrayToFile(NotAPng, *(Root / TEXT("10_raw/Box_T/Texture/wall.png")));
	UNiagaraSystem* Changed = L2Effects::BuildSystem(Root, EffectRel, Fx, Error);
	TestNull(TEXT("a changed texture is imported again"), Changed);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FL2EffectsFramesTest, "L2Import.World.Effects.FramesAndWarmup",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FL2EffectsFramesTest::RunTest(const FString& Parameters)
{
	// a map Emitter's sparkle: frames 4..7 (one row) of a 4x4 sheet over a particle's life, warmed up 2 s
	const TCHAR* Rel = TEXT("20_normalized/World/Effects/FX_Test_Row/effect.json");
	// the smoke rises fast against a strong pull: its peak (1 s, 500 cm up) is inside its life
	const FString Json = FString(EffectJson)
	                         .Replace(TEXT("FX_Test_Fire"), TEXT("FX_Test_Row"))
	                         .Replace(TEXT(R"("velocity_max_cm_s": [0.0, 0.0, 20.0])"), TEXT(R"("velocity_max_cm_s": [0.0, 0.0, 1000.0])"))
	                         .Replace(TEXT(R"("acceleration_cm_s2": [0.0, 0.0, -5.0])"), TEXT(R"("acceleration_cm_s2": [0.0, 0.0, -1000.0])"))
	                         .Replace(TEXT(R"("frames": 16, "mode": "loop", "fps": 30.0})"), TEXT(R"("frames": 4, "first_frame": 4, "mode": "life"})"))
	                         .Replace(TEXT(R"("source": "a test",)"), TEXT(R"("source": "a test", "warmup_s": 2.0,)"));
	const FString Root = Workspace(TEXT("L2EffectsFrames"));
	FFileHelper::SaveStringToFile(Json, *(Root / Rel));
	FString Error;
	UNiagaraSystem* S = L2Effects::BuildSystem(Root, Rel, Fx, Error);
	if (!TestNotNull(TEXT("built"), S))
	{
		AddError(Error);
		return false;
	}
	TestTrue(TEXT("warms up 2 s"), FMath::IsNearlyEqual(S->GetWarmupTime(), 2.f, 0.01f) && S->NeedsWarmup());
	const FNiagaraEmitterHandle* Flame = Handle(S, TEXT("Flame"));
	const UNiagaraStatelessEmitter* E = Flame != nullptr ? Flame->GetStatelessEmitter() : nullptr;
	const auto* SubUv =
		E != nullptr ? Cast<UNiagaraStatelessModule_SubUVAnimation>(E->GetModule(UNiagaraStatelessModule_SubUVAnimation::StaticClass())) : nullptr;
	TestTrue(TEXT("frames 4..7 of 16, over a life"),
	         SubUv != nullptr && SubUv->NumFrames == 16 && SubUv->bStartFrameRangeOverride_Enabled && SubUv->StartFrameRangeOverride == 4 &&
	             SubUv->bEndFrameRangeOverride_Enabled && SubUv->EndFrameRangeOverride == 7 &&
	             SubUv->AnimationMode == ENSMSubUVAnimation_Mode::Linear);
	const FNiagaraEmitterHandle* Smoke = Handle(S, TEXT("Smoke"));
	const UNiagaraStatelessEmitter* SmokeE = Smoke != nullptr ? Smoke->GetStatelessEmitter() : nullptr;
	TestTrue(TEXT("bounds hold the peak inside the life"), SmokeE != nullptr && FixedBounds(*SmokeE).IsInside(FVector(0.0, 0.0, 790.0)));
	UNiagaraSystem* Fire = L2Effects::BuildSystem(Root, EffectRel, Fx, Error);
	TestTrue(TEXT("the fire has no warmup"), Fire != nullptr && !Fire->NeedsWarmup());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FL2EffectsRefuseTest, "L2Import.World.Effects.Refuse",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FL2EffectsRefuseTest::RunTest(const FString& Parameters)
{
	FString Json = EffectJson;
	Json.ReplaceInline(TEXT(R"("texture_png": "10_raw/Box_T/Texture/wall.png", "blend": "translucent")"),
	                   TEXT(R"("texture_png": "10_raw/Box_T/Texture/gone.png", "blend": "translucent")"));
	const FString Root = Workspace(TEXT("L2EffectsRefuse"), Json);
	FString Error;
	TestNull(TEXT("a missing texture fails the effect"), L2Effects::BuildSystem(Root, EffectRel, Fx, Error));
	TestTrue(TEXT("naming the file"), Error.Contains(TEXT("gone.png")));
	Error.Reset();
	TestNull(TEXT("a missing effect.json fails"), L2Effects::BuildSystem(Root, TEXT("20_normalized/World/Effects/FX_None/effect.json"), Fx, Error));
	TestTrue(TEXT("naming it"), Error.Contains(TEXT("FX_None")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FL2EffectsPlaceTest, "L2Import.World.Effects.Place",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FL2EffectsPlaceTest::RunTest(const FString& Parameters)
{
	const FString Root = Workspace(TEXT("L2EffectsPlace"));
	FL2TestWorld W(TEXT("L2EffectsPlace"));
	FL2TileManifest T;
	T.Tile = TEXT("17_25");
	T.Map = TEXT("17_25_Classic");
	FL2TileEffect A;
	A.Actor = TEXT("StaticMeshActor12");
	A.EffectJson = EffectRel;
	A.LocationCm = FVector(100.0, 200.0, 300.0);
	A.Rotation = FRotator(0.0, 45.0, 0.0);
	A.Scale = 0.3f;
	FL2TileEffect B = A;
	B.Actor = TEXT("StaticMeshActor13");
	FL2TileEffect Broken = A;
	Broken.Actor = TEXT("Emitter2");
	Broken.EffectJson = TEXT("20_normalized/World/Effects/FX_None/effect.json");
	T.Effects = {A, B, Broken};

	const FL2TileEffectsResult R = L2Effects::PlaceEffects(W.World, T, Root, Fx);
	TestEqual(TEXT("two placed"), R.Placed, 2);
	TestEqual(TEXT("one system built, shared"), R.Systems, 1);
	TestTrue(TEXT("the broken one is reported"), R.Errors.Num() == 1 && R.Errors[0].StartsWith(TEXT("Emitter2: ")));
	const ANiagaraActor* Actor = FindObject<ANiagaraActor>(W.World->PersistentLevel, *L2WorldActors::ActorName(T.Tile, A.Actor));
	if (!TestNotNull(TEXT("named like its placement"), Actor))
	{
		return false;
	}
	TestEqual(TEXT("labelled"), Actor->GetActorLabel(), L2WorldActors::ActorName(T.Tile, A.Actor));
	TestEqual(TEXT("in the tile's Effects folder"), Actor->GetFolderPath(), FName(TEXT("Tiles/17_25/Effects")));
	TestTrue(TEXT("tagged with the tile"), Actor->Tags.Contains(FName(TEXT("L2.Tile:17_25"))));
	TestTrue(TEXT("and its source"), Actor->Tags.Contains(FName(TEXT("L2.Source:17_25_Classic.StaticMeshActor12"))));
	TestTrue(TEXT("where the flame was"), Actor->GetActorLocation().Equals(A.LocationCm, 0.01));
	TestTrue(TEXT("turned like it"), Actor->GetActorRotation().Equals(A.Rotation, 0.01));
	TestTrue(TEXT("its scale"), Actor->GetActorScale3D().Equals(FVector(0.3), 1e-4));
	const UNiagaraComponent* C = Actor->GetNiagaraComponent();
	TestTrue(TEXT("running the effect's system"), C != nullptr && C->GetAsset() != nullptr &&
	                                                  C->GetAsset()->GetName() == TEXT("NS_FX_Test_Fire") && C->bAutoActivate);
	TestEqual(TEXT("found as the tile's actors"), L2WorldActors::TileActors(W.World, T.Tile).Num(), 2);
	return true;
}

#endif
