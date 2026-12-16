#include "L2Effects.h"
#include "L2FlameVolume.h"

#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "L2EffectManifest.h"
#include "L2MaterialGraph.h"
#include "L2Metadata.h"
#include "L2ObjectManifest.h"
#include "L2TextureImporter.h"
#include "L2TileManifest.h"
#include "L2WorldActors.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionParticleColor.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Misc/FileHelper.h"
#include "Misc/SecureHash.h"
#include "NiagaraActor.h"
#include "NiagaraComponent.h"
#include "NiagaraEmitter.h"
#include "NiagaraEmitterFactoryNew.h"
#include "NiagaraSpriteRendererProperties.h"
#include "NiagaraSystem.h"
#include "NiagaraSystemFactoryNew.h"
#include "Stateless/Modules/NiagaraStatelessModule_AccelerationForce.h"
#include "Stateless/Modules/NiagaraStatelessModule_AddVelocity.h"
#include "Stateless/Modules/NiagaraStatelessModule_ApplyOwnerScaleToAttributes.h"
#include "Stateless/Modules/NiagaraStatelessModule_InitializeParticle.h"
#include "Stateless/Modules/NiagaraStatelessModule_ScaleColor.h"
#include "Stateless/Modules/NiagaraStatelessModule_ScaleSpriteSize.h"
#include "Stateless/Modules/NiagaraStatelessModule_ShapeLocation.h"
#include "Stateless/Modules/NiagaraStatelessModule_SpriteRotationRate.h"
#include "Stateless/Modules/NiagaraStatelessModule_SubUVAnimation.h"
#include "Stateless/NiagaraStatelessEmitter.h"
#include "Stateless/NiagaraStatelessEmitterTemplate.h"

namespace
{
const TCHAR* EffectKey = TEXT("L2.Effect"); // "<Version>:<SHA-1 of the effect.json and its textures' PNGs>"
const TCHAR* MaterialKey = TEXT("L2.ParticleMaterialVersion"); // L2Effects::Version
const TCHAR* DefaultTexture = TEXT("/Engine/EngineResources/DefaultTexture.DefaultTexture");

template <typename T>
T* Find(const FString& PackagePath, const FString& Name, UPackage*& OutPackage)
{
	OutPackage = CreatePackage(*PackagePath);
	OutPackage->FullyLoad();
	return FindObject<T>(OutPackage, *Name);
}

/** Unlit, two-sided particle material: the texture times the particle's colour. Additive (UE2
 *  STY_Translucent: alpha ignored, the colour's alpha fades it) or translucent (STY_Alpha: the
 *  texture's alpha times the colour's is the opacity). */
UMaterial* ParticleMaterial(const FString& FxFolder, EL2SpriteBlend Blend, FString& OutError)
{
	const bool bAdditive = Blend == EL2SpriteBlend::Additive;
	const FString Name = bAdditive ? TEXT("M_L2_Particle_Additive") : TEXT("M_L2_Particle_Translucent");
	UPackage* Package = nullptr;
	UMaterial* M = Find<UMaterial>(FxFolder / Name, Name, Package);
	const FString Key = FString::FromInt(L2Effects::Version);
	if (M != nullptr && L2Metadata::Get(M, MaterialKey) == Key)
	{
		return M;
	}
	if (M == nullptr)
	{
		M = NewObject<UMaterial>(Package, *Name, RF_Public | RF_Standalone);
	}
	M->PreEditChange(nullptr);
	UMaterialEditingLibrary::DeleteAllMaterialExpressions(M);
	M->MaterialDomain = MD_Surface;
	M->BlendMode = bAdditive ? BLEND_Additive : BLEND_Translucent;
	M->SetShadingModel(MSM_Unlit);
	M->TwoSided = true;
	M->SetMaterialUsage(MATUSAGE_NiagaraSprites);

	FL2MaterialGraph G(M);
	UMaterialExpressionTextureSampleParameter2D* Tex = G.Make<UMaterialExpressionTextureSampleParameter2D>();
	Tex->ParameterName = L2Effects::TextureParam;
	Tex->Texture = LoadObject<UTexture>(nullptr, DefaultTexture);
	Tex->SamplerType = SAMPLERTYPE_Color;
	UMaterialExpressionParticleColor* Color = G.Make<UMaterialExpressionParticleColor>();
	UMaterialExpression* Rgb = G.Mul(Tex, TEXT("RGB"), Color, TEXT("RGB"));
	if (bAdditive)
	{
		G.Output(G.Mul(Rgb, TEXT(""), Color, TEXT("A")), TEXT(""), MP_EmissiveColor);
	}
	else
	{
		G.Output(Rgb, TEXT(""), MP_EmissiveColor);
		G.Output(G.Mul(Tex, TEXT("A"), Color, TEXT("A")), TEXT(""), MP_Opacity);
	}
	if (!G.Ok())
	{
		OutError = FString::Printf(TEXT("%s: a node connection failed while building the graph"), *Package->GetName());
		return nullptr;
	}
	UMaterialEditingLibrary::LayoutMaterialExpressions(M);
	L2Metadata::Set(M, MaterialKey, Key);
	M->PostEditChange();
	M->MarkPackageDirty();
	return M;
}

/** T_<effect>_<emitter> and MI_<effect>_<emitter> beside the system. */
UMaterialInstanceConstant* EmitterMaterial(const FString& Workspace, const FString& FxFolder, const FL2Effect& Effect,
                                           const FL2SpriteEmitter& E, FString& OutError)
{
	UMaterial* Parent = ParticleMaterial(FxFolder, E.Blend, OutError);
	if (Parent == nullptr)
	{
		return nullptr;
	}
	const FString Dir = FxFolder / Effect.Name;
	const FString TextureName = FString::Printf(TEXT("T_%s_%s"), *Effect.Name, *E.Name);
	FL2ObjectTexture Spec;
	Spec.UeName = TextureName;
	Spec.Source = E.TexturePng;
	Spec.Png = E.TexturePng;
	UPackage* TexturePackage = CreatePackage(*(Dir / TextureName));
	TexturePackage->FullyLoad();
	UTexture2D* Texture = L2Texture::Import(TexturePackage, *TextureName, Workspace / E.TexturePng, Spec, OutError);
	if (Texture == nullptr)
	{
		return nullptr;
	}
	// The volume samples this small atlas with custom UVs that the texture
	// streamer cannot estimate. Coarse resident mips smear adjacent frames.
	if (TextureName == TEXT("T_FX_Fire_Default_Flame01_Flame") && !Texture->NeverStream)
	{
		Texture->PreEditChange(nullptr);
		Texture->NeverStream = true;
		Texture->PostEditChange();
		Texture->MarkPackageDirty();
	}
	const FString MiName = FString::Printf(TEXT("MI_%s_%s"), *Effect.Name, *E.Name);
	UPackage* MiPackage = nullptr;
	UMaterialInstanceConstant* Mi = Find<UMaterialInstanceConstant>(Dir / MiName, MiName, MiPackage);
	if (Mi == nullptr)
	{
		Mi = NewObject<UMaterialInstanceConstant>(MiPackage, *MiName, RF_Public | RF_Standalone);
	}
	Mi->SetParentEditorOnly(Parent);
	Mi->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(L2Effects::TextureParam), Texture);
	Mi->PostEditChange();
	Mi->MarkPackageDirty();
	return Mi;
}

/** A linear curve through (t, value) keys. */
FRichCurve Curve(const TArray<TPair<float, float>>& Keys)
{
	FRichCurve C;
	for (const TPair<float, float>& K : Keys)
	{
		C.SetKeyInterpMode(C.AddKey(K.Key, K.Value), RCIM_Linear);
	}
	return C;
}

void Velocity(FNiagaraDistributionRangeVector3& D, const FVector& Min, const FVector& Max)
{
	D.Mode = ENiagaraDistributionMode::NonUniformRange;
	D.ChannelConstantsAndRanges = {float(Min.X), float(Min.Y), float(Min.Z), float(Max.X), float(Max.Y), float(Max.Z)};
	D.UpdateValuesFromDistribution();
}

void SquareSize(FNiagaraDistributionRangeVector2& D, const FVector2f& Range)
{
	D.Mode = ENiagaraDistributionMode::UniformRange;
	D.ChannelConstantsAndRanges = {Range.X, Range.Y};
	D.UpdateValuesFromDistribution();
}

void SizeCurve(FNiagaraDistributionVector2& D, const TArray<FVector2f>& Keys)
{
	TArray<TPair<float, float>> K;
	for (const FVector2f& Key : Keys)
	{
		K.Emplace(Key.X, Key.Y);
	}
	D.Mode = ENiagaraDistributionMode::UniformCurve;
	D.ChannelCurves = {Curve(K)};
	D.UpdateValuesFromDistribution();
}

void ColorCurve(FNiagaraDistributionColor& D, const TArray<TPair<float, FLinearColor>>& Keys)
{
	D.Mode = ENiagaraDistributionMode::NonUniformCurve;
	D.ChannelCurves.Reset();
	for (int32 Channel = 0; Channel < 4; ++Channel)
	{
		TArray<TPair<float, float>> K;
		for (const TPair<float, FLinearColor>& Key : Keys)
		{
			K.Emplace(Key.Key, Key.Value.Component(Channel));
		}
		D.ChannelCurves.Add(Curve(K));
	}
	D.UpdateValuesFromDistribution();
}

template <typename T>
T* Enable(UNiagaraStatelessEmitter* E)
{
	T* M = Cast<T>(E->GetModule(T::StaticClass()));
	if (M != nullptr)
	{
		M->SetIsModuleEnabled(true);
	}
	return M;
}

/** Where the emitter's particles can be, in its space: the spawn box, carried by the fastest and
 *  slowest velocity under the acceleration over a whole life (its end, and per axis the turning point
 *  when it falls inside the life), grown by the largest sprite's half diagonal. Lightweight emitters
 *  cull by these bounds and never compute their own. */
FBox Bounds(const FL2SpriteEmitter& E)
{
	FBox Box(E.LocationCm - E.BoxCm, E.LocationCm + E.BoxCm);
	const double Life = E.LifetimeS.Y;
	const FVector& A = E.AccelerationCmS2;
	FBox Reach(FVector::ZeroVector, FVector::ZeroVector);
	for (const FVector& V : {E.VelocityMinCmS, E.VelocityMaxCmS})
	{
		Reach += V * Life + 0.5 * A * Life * Life;
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			if (A[Axis] != 0.0)
			{
				const double T = -V[Axis] / A[Axis]; // where the velocity on this axis turns
				if (T > 0.0 && T < Life)
				{
					FVector Turn = FVector::ZeroVector;
					Turn[Axis] = V[Axis] * T + 0.5 * A[Axis] * T * T;
					Reach += Turn;
				}
			}
		}
	}
	float Grow = 0.f;
	for (const FVector2f& K : E.SizeOverLife)
	{
		Grow = FMath::Max(Grow, K.Y);
	}
	const double Half = E.SizeCm.Y * Grow * UE_SQRT_2 / 2.0;
	return FBox(Box.Min + Reach.Min, Box.Max + Reach.Max).ExpandBy(Half);
}

void SetFixedBounds(UNiagaraStatelessEmitter* E, const FBox& Box)
{
	// Protected, edited in the editor through its property: do the same.
	const FStructProperty* P = FindFProperty<FStructProperty>(UNiagaraStatelessEmitter::StaticClass(), TEXT("FixedBounds"));
	check(P != nullptr);
	*P->ContainerPtrToValuePtr<FBox>(E) = Box;
}

UNiagaraStatelessEmitter* MakeEmitter(UNiagaraSystem* System, const FL2SpriteEmitter& S, UMaterialInterface* Material)
{
	UNiagaraStatelessEmitter* E = NewObject<UNiagaraStatelessEmitter>(System, NAME_None, RF_Transactional);
	E->SetUniqueEmitterName(S.Name);
	FNiagaraStatelessSpawnInfo& Spawn = E->AddSpawnInfo();
	Spawn.Type = ENiagaraStatelessSpawnInfoType::Rate;
	Spawn.Rate = FNiagaraDistributionRangeFloat(S.RatePerS);
	UClass* TemplateClass = FindObject<UClass>(nullptr, TEXT("/Script/Niagara.NiagaraStatelessEmitterDefault"));
	E->SetEmitterTemplate(CastChecked<UNiagaraStatelessEmitterTemplate>(TemplateClass->GetDefaultObject()));

	if (auto* Init = Enable<UNiagaraStatelessModule_InitializeParticle>(E))
	{
		Init->LifetimeDistribution.InitRange(S.LifetimeS.X, S.LifetimeS.Y);
		Init->ColorDistribution.InitConstant(FLinearColor::White);
		SquareSize(Init->SpriteSizeDistribution, S.SizeCm);
		Init->SpriteRotationDistribution.InitRange(S.RotationDeg.X, S.RotationDeg.Y);
	}
	if (auto* Shape = Enable<UNiagaraStatelessModule_ShapeLocation>(E))
	{
		Shape->ShapePrimitive = ENSM_ShapePrimitive::Box;
		Shape->BoxSize.InitConstant(FVector3f(2.0 * S.BoxCm));
		Shape->TransformOffset.InitConstant(FVector3f(S.LocationCm));
	}
	if (auto* Add = Enable<UNiagaraStatelessModule_AddVelocity>(E))
	{
		Add->VelocityType = ENSM_VelocityType::Linear;
		Velocity(Add->LinearVelocityDistribution, S.VelocityMinCmS, S.VelocityMaxCmS);
	}
	if (!S.AccelerationCmS2.IsZero())
	{
		if (auto* Accel = Enable<UNiagaraStatelessModule_AccelerationForce>(E))
		{
			Accel->AccelerationDistribution.InitConstant(FVector3f(S.AccelerationCmS2));
		}
	}
	if (auto* Size = Enable<UNiagaraStatelessModule_ScaleSpriteSize>(E))
	{
		SizeCurve(Size->ScaleDistribution, S.SizeOverLife);
	}
	if (auto* Color = Enable<UNiagaraStatelessModule_ScaleColor>(E))
	{
		ColorCurve(Color->ScaleDistribution, S.ColorOverLife);
	}
	if (S.SpinDegS != FVector2f::ZeroVector)
	{
		if (auto* Spin = Enable<UNiagaraStatelessModule_SpriteRotationRate>(E))
		{
			Spin->RotationRateDistribution.InitRange(S.SpinDegS.X, S.SpinDegS.Y);
		}
	}
	if (auto* Owner = Enable<UNiagaraStatelessModule_ApplyOwnerScaleToAttributes>(E))
	{
		// Positions, velocities and forces are local, so the actor's scale already carries them.
		Owner->SystemScaleData.bScaleInitialSpriteSize = true;
	}
	UNiagaraSpriteRendererProperties* R = NewObject<UNiagaraSpriteRendererProperties>(E, NAME_None, RF_Transactional);
	R->Material = Material;
	if (S.SubUv)
	{
		R->SubImageSize = FVector2D(S.SubUv->Columns, S.SubUv->Rows);
		if (auto* SubUv = Enable<UNiagaraStatelessModule_SubUVAnimation>(E))
		{
			SubUv->NumFrames = S.SubUv->Columns * S.SubUv->Rows; // the sheet; the range below picks the frames played
			SubUv->bStartFrameRangeOverride_Enabled = S.SubUv->FirstFrame > 0;
			SubUv->StartFrameRangeOverride = S.SubUv->FirstFrame;
			SubUv->bEndFrameRangeOverride_Enabled = S.SubUv->FirstFrame + S.SubUv->Frames < SubUv->NumFrames;
			SubUv->EndFrameRangeOverride = S.SubUv->FirstFrame + S.SubUv->Frames - 1; // inclusive
			switch (S.SubUv->Mode)
			{
			case EL2SubUvMode::Loop:
				SubUv->AnimationMode = ENSMSubUVAnimation_Mode::InfiniteLoop;
				// Niagara moves (frames - 1) frames per loop, wrapping over the sheet (a loop plays all of it)
				SubUv->LoopsPerSecond = S.SubUv->Fps / FMath::Max(S.SubUv->Frames - 1, 1);
				break;
			case EL2SubUvMode::Life:
				SubUv->AnimationMode = ENSMSubUVAnimation_Mode::Linear;
				break;
			case EL2SubUvMode::Random:
				SubUv->AnimationMode = ENSMSubUVAnimation_Mode::Random;
				SubUv->RandomChangeInterval = S.LifetimeS.Y + 1.f; // one frame for a particle's whole life
				break;
			}
		}
	}
	E->AddRenderer(R, FGuid());
	SetFixedBounds(E, Bounds(S));
	return E;
}

/** Replaces `System`'s emitters with the effect's. */
bool Fill(UNiagaraSystem* System, const FL2Effect& Effect, const TArray<UMaterialInterface*>& Materials, FString& OutError)
{
	TSet<FGuid> Old;
	for (const FNiagaraEmitterHandle& H : System->GetEmitterHandles())
	{
		Old.Add(H.GetId());
	}
	System->RemoveEmitterHandlesById(Old);
	for (int32 I = 0; I < Effect.Emitters.Num(); ++I)
	{
		FL2SpriteEmitter S = Effect.Emitters[I];
		if (Effect.Name == TEXT("FX_Fire_Default_Flame01"))
		{
			// The plume volume replaces the two flat flipbook layers and the halo.
			if (S.Name == TEXT("Flame") || S.Name == TEXT("Wisps") || S.Name == TEXT("Glow")) continue;
			if (S.Name == TEXT("Smoke"))
			{
				S.LocationCm.Z = 108;
				S.SizeCm = FVector2f(38, 65);
				S.VelocityMinCmS = FVector(-23,-23,76);
				S.VelocityMaxCmS = FVector(23,23,109);
				S.AccelerationCmS2 = FVector(9,0,-13);
			}
			else if (S.Name == TEXT("Embers"))
			{
				S.LocationCm.Z = 35;
				S.RatePerS = 7.f;
				S.SizeCm = FVector2f(2,5);
				S.VelocityMinCmS = FVector(-40,-40,91);
				S.VelocityMaxCmS = FVector(40,40,162);
				S.AccelerationCmS2 = FVector(0,0,-48);
			}
		}
		UNiagaraEmitter* Empty = NewObject<UNiagaraEmitter>(GetTransientPackage());
		UNiagaraEmitterFactoryNew::InitializeEmitter(Empty, false);
		Empty->SetUniqueEmitterName(S.Name);
		Empty->bIsInheritable = false;
		const FGuid Id = System->AddEmitterHandle(*Empty, FName(S.Name), FGuid()).GetId();
		FNiagaraEmitterHandle* Handle =
			System->GetEmitterHandles().FindByPredicate([&](const FNiagaraEmitterHandle& H) { return H.GetId() == Id; });
		check(Handle != nullptr);
		Handle->SetStatelessEmitter(MakeEmitter(System, S, Materials[I]));
		Handle->SetEmitterMode(*System, ENiagaraEmitterMode::Stateless);
	}
	// UE2's warmup: steady-state particles from the first frame. Stateless particles follow their age, so
	// coarse ticks (at most 30, about 15 a second) warm up as well as fine ones. Niagara floors the time to
	// whole ticks: the delta divides it, and half a tick more keeps float error from losing one.
	const int32 Ticks = FMath::Clamp(FMath::CeilToInt(Effect.WarmupS * 15.f), 1, 30);
	const float Delta = Effect.WarmupS > 0.f ? Effect.WarmupS / Ticks : 1.f / 15.f;
	System->SetWarmupTickDelta(Delta);
	System->SetWarmupTime(Effect.WarmupS > 0.f ? Effect.WarmupS + 0.5f * Delta : 0.f);
	System->RequestCompile(false);
	System->WaitForCompilationComplete();
	if (!System->IsValid() || !System->IsReadyToRun())
	{
		OutError = FString::Printf(TEXT("%s: the system does not compile"), *System->GetPathName());
		return false;
	}
	return true;
}
} // namespace

namespace L2Effects
{
UNiagaraSystem* BuildSystem(const FString& Workspace, const FString& EffectJsonRel, const FString& FxFolder, FString& OutError)
{
	const FString Path = Workspace / EffectJsonRel;
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *Path))
	{
		OutError = FString::Printf(TEXT("%s: cannot read"), *EffectJsonRel);
		return nullptr;
	}
	FString Json;
	FFileHelper::BufferToString(Json, Bytes.GetData(), Bytes.Num());
	TValueOrError<FL2Effect, FString> Parsed = ParseEffect(Json);
	if (Parsed.HasError())
	{
		OutError = FString::Printf(TEXT("%s: %s"), *EffectJsonRel, *Parsed.GetError());
		return nullptr;
	}
	const FL2Effect& Effect = Parsed.GetValue();
	// the effect is its effect.json and the PNGs it names: either changing rebuilds the system
	FSHA1 Sha;
	Sha.Update(Bytes.GetData(), Bytes.Num());
	for (const FL2SpriteEmitter& E : Effect.Emitters)
	{
		TArray<uint8> Png;
		FFileHelper::LoadFileToArray(Png, *(Workspace / E.TexturePng)); // unreadable: hashed empty, the import says why
		Sha.Update(Png.GetData(), Png.Num());
	}
	Sha.Final();
	const FString Key = FString::Printf(TEXT("%d:%s"), Version, *Sha.Finalize().ToString());
	const FString Name = TEXT("NS_") + Effect.Name;
	UPackage* Package = nullptr;
	UNiagaraSystem* System = Find<UNiagaraSystem>(FxFolder / Effect.Name / Name, Name, Package);
	if (System != nullptr && L2Metadata::Get(System, EffectKey) == Key)
	{
		return System;
	}
	TArray<UMaterialInterface*> Materials;
	for (const FL2SpriteEmitter& E : Effect.Emitters)
	{
		UMaterialInstanceConstant* Mi = EmitterMaterial(Workspace, FxFolder, Effect, E, OutError);
		if (Mi == nullptr)
		{
			OutError = FString::Printf(TEXT("%s: %s: %s"), *EffectJsonRel, *E.Name, *OutError);
			return nullptr;
		}
		Materials.Add(Mi);
	}
	if (System == nullptr)
	{
		System = NewObject<UNiagaraSystem>(Package, *Name, RF_Public | RF_Standalone | RF_Transactional);
		UNiagaraSystemFactoryNew::InitializeSystem(System, true);
	}
	if (!Fill(System, Effect, Materials, OutError))
	{
		return nullptr;
	}
	L2Metadata::Set(System, EffectKey, Key);
	System->MarkPackageDirty();
	return System;
}

FL2TileEffectsResult PlaceEffects(UWorld* World, const FL2TileManifest& Tile, const FString& Workspace, const FString& FxFolder)
{
	FL2TileEffectsResult Result;
	TMap<FString, UNiagaraSystem*> Systems; // by effect.json; nullptr: failed
	TMap<FString, FString> Failures;
	for (const FL2TileEffect& T : Tile.Effects)
	{
		if (!Systems.Contains(T.EffectJson))
		{
			FString Error;
			Systems.Add(T.EffectJson, BuildSystem(Workspace, T.EffectJson, FxFolder, Error));
			Failures.Add(T.EffectJson, Error);
		}
		UNiagaraSystem* System = Systems[T.EffectJson];
		if (System == nullptr)
		{
			Result.Errors.Add(FString::Printf(TEXT("%s: %s"), *T.Actor, *Failures[T.EffectJson]));
			continue;
		}
		const FString Name = L2WorldActors::ActorName(Tile.Tile, T.Actor);
		FActorSpawnParameters Params;
		Params.Name = FName(Name);
		Params.NameMode = FActorSpawnParameters::ESpawnActorNameMode::Required_ReturnNull;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Params.ObjectFlags = RF_Transactional;
		ANiagaraActor* Actor = World->SpawnActor<ANiagaraActor>(T.LocationCm, T.Rotation, Params);
		if (Actor == nullptr)
		{
			Result.Errors.Add(FString::Printf(TEXT("%s: the effect cannot be spawned (its name is taken)"), *T.Actor));
			continue;
		}
		// ANiagaraActor skips attaching its editor helpers in commandlets. Leaving them
		// at (0,0,0) stretches every World Partition descriptor back to the origin.
		for (USceneComponent* Child : TInlineComponentArray<USceneComponent*>(Actor))
		{
			if (Child != Actor->GetRootComponent() && Child->IsEditorOnly() && !Child->GetAttachParent())
			{
				Child->AttachToComponent(Actor->GetRootComponent(), FAttachmentTransformRules::KeepRelativeTransform);
			}
		}
		Actor->SetActorScale3D(FVector(T.Scale));
		if (System->GetName() == TEXT("NS_FX_Fire_Default_Flame01"))
		{
			const bool bBrazier = Tile.Tile == TEXT("17_25") && T.Actor == TEXT("StaticMeshActor628");
			if (UMaterial* M = L2FlameVolume::Build(FxFolder, bBrazier))
				L2FlameVolume::Attach(Actor, M, bBrazier);
			else Result.Errors.Add(TEXT("Failed to build flame volume material"));
		}
		else Actor->GetNiagaraComponent()->SetAsset(System);
		Actor->Tags = {FName(FString(L2WorldActors::TileTag) + Tile.Tile),
		               FName(FString(L2WorldActors::SourceTag) + Tile.Map + TEXT(".") + T.Actor)};
		Actor->SetActorLabel(Name, false);
		Actor->SetFolderPath(FName(FString::Printf(TEXT("Tiles/%s/Effects"), *Tile.Tile)));
		++Result.Placed;
	}
	for (const TPair<FString, UNiagaraSystem*>& S : Systems)
	{
		Result.Systems += S.Value != nullptr ? 1 : 0;
	}
	return Result;
}
} // namespace L2Effects
