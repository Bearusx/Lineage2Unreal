#include "L2WorldLights.h"

#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/PointLight.h"
#include "Engine/SpotLight.h"
#include "Engine/World.h"
#include "L2MaterialGraph.h"
#include "L2Metadata.h"
#include "L2TileManifest.h"
#include "L2WorldActors.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionSine.h"
#include "Materials/MaterialExpressionTime.h"
#include "Materials/MaterialInstanceConstant.h"

namespace
{
const TCHAR* VersionKey = TEXT("L2.LightFunctionVersion");
const TCHAR* PhaseParam = TEXT("Phase");
constexpr int32 Phases = 4; // lights pick one by name, so a village's fires don't flicker in step
constexpr float PhaseStep = 0.37f; // seconds between the phases

/** One wave: Amplitude * sin(2π * Hz * (time + Phase)). */
struct FWave
{
	float Hz;
	float Amplitude;
};

/** Base + Σ waves, the light's brightness factor (UE2 LT_Flicker / LE_FireWaver and LT_Pulse look). */
struct FShape
{
	const TCHAR* Name;
	float Base;
	TArray<FWave> Waves;
};

FShape ShapeOf(EL2LightEffect Effect)
{
	if (Effect == EL2LightEffect::Pulse)
	{
		return {TEXT("M_L2_LightPulse"), 0.7f, {{0.5f, 0.3f}}};
	}
	return {TEXT("M_L2_LightFlicker"), 0.75f, {{2.1f, 0.15f}, {4.7f, 0.1f}}};
}

UMaterialExpression* Constant(FL2MaterialGraph& G, float Value)
{
	UMaterialExpressionConstant* C = G.Make<UMaterialExpressionConstant>();
	C->R = Value;
	return C;
}

bool Build(UMaterial* M, const FShape& Shape)
{
	UMaterialEditingLibrary::DeleteAllMaterialExpressions(M);
	FL2MaterialGraph G(M);
	M->MaterialDomain = MD_LightFunction;
	UMaterialExpression* Time =
		G.Add(G.Make<UMaterialExpressionTime>(), TEXT(""), G.Scalar(PhaseParam, 0.f), TEXT(""));
	UMaterialExpression* Sum = Constant(G, Shape.Base);
	for (const FWave& Wave : Shape.Waves)
	{
		UMaterialExpressionSine* Sine = G.Make<UMaterialExpressionSine>();
		Sine->Period = 1.f; // sin(2π x)
		G.Link(G.Mul(Time, TEXT(""), Constant(G, Wave.Hz), TEXT("")), TEXT(""), Sine, TEXT(""));
		Sum = G.Add(Sum, TEXT(""), G.Mul(Sine, TEXT(""), Constant(G, Wave.Amplitude), TEXT("")), TEXT(""));
	}
	G.Output(Sum, TEXT(""), MP_EmissiveColor);
	return G.Ok();
}

/** `Folder`/<name>_P<i>: the light function at phase i. */
UMaterialInstanceConstant* Phase(const FString& Folder, UMaterial* Parent, int32 Index)
{
	const FString Name = FString::Printf(TEXT("%s_P%d"), *Parent->GetName().Replace(TEXT("M_"), TEXT("MI_")), Index);
	UPackage* Package = CreatePackage(*(Folder / Name));
	Package->FullyLoad();
	UMaterialInstanceConstant* Mi = FindObject<UMaterialInstanceConstant>(Package, *Name);
	if (Mi == nullptr)
	{
		Mi = NewObject<UMaterialInstanceConstant>(Package, *Name, RF_Public | RF_Standalone);
		Mi->SetParentEditorOnly(Parent);
		UMaterialEditingLibrary::SetMaterialInstanceScalarParameterValue(Mi, PhaseParam, PhaseStep * Index);
		Mi->PostEditChange();
		Mi->MarkPackageDirty();
	}
	return Mi;
}

template <typename T>
T* Spawn(UWorld* World, const FL2TileManifest& Tile, const FL2TileLight& L)
{
	const FString Name = L2WorldActors::ActorName(Tile.Tile, L.Actor);
	FActorSpawnParameters Params;
	Params.Name = FName(Name);
	Params.NameMode = FActorSpawnParameters::ESpawnActorNameMode::Required_ReturnNull;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Params.ObjectFlags = RF_Transactional;
	T* Actor = World->SpawnActor<T>(L.LocationCm, L.Rotation, Params);
	if (Actor == nullptr)
	{
		return nullptr;
	}
	// ASpotLight's component starts pitched −90°, which SpawnActor composes with ours: set it outright.
	Actor->SetActorRotation(L.Rotation);
	Actor->Tags = {FName(FString(L2WorldActors::TileTag) + Tile.Tile),
	               FName(FString(L2WorldActors::SourceTag) + Tile.Map + TEXT(".") + L.Actor)};
	Actor->SetActorLabel(Name, false);
	Actor->SetFolderPath(FName(FString::Printf(TEXT("Tiles/%s/Lights"), *Tile.Tile)));
	return Actor;
}
} // namespace

namespace L2WorldLights
{
UMaterial* LightFunction(const FString& Folder, EL2LightEffect Effect, FString& OutError)
{
	if (Effect == EL2LightEffect::Steady)
	{
		return nullptr;
	}
	const FShape Shape = ShapeOf(Effect);
	UPackage* Package = CreatePackage(*(Folder / Shape.Name));
	Package->FullyLoad();
	UMaterial* M = FindObject<UMaterial>(Package, Shape.Name);
	const FString Key = FString::FromInt(Version);
	if (M != nullptr && L2Metadata::Get(M, VersionKey) == Key)
	{
		return M;
	}
	if (M == nullptr)
	{
		M = NewObject<UMaterial>(Package, Shape.Name, RF_Public | RF_Standalone);
	}
	M->PreEditChange(nullptr);
	if (!Build(M, Shape))
	{
		OutError = FString::Printf(TEXT("%s: a node connection failed while building the graph"), *Package->GetName());
		return nullptr;
	}
	UMaterialEditingLibrary::LayoutMaterialExpressions(M);
	L2Metadata::Set(M, VersionKey, Key);
	M->PostEditChange();
	M->MarkPackageDirty();
	return M;
}

FL2TileLightsResult PlaceLights(UWorld* World, const FL2TileManifest& Tile, const FString& FunctionsFolder)
{
	FL2TileLightsResult Result;
	for (const FL2TileLight& L : Tile.Lights)
	{
		ALight* Actor = L.bSpot ? static_cast<ALight*>(Spawn<ASpotLight>(World, Tile, L)) : Spawn<APointLight>(World, Tile, L);
		if (Actor == nullptr)
		{
			Result.Errors.Add(FString::Printf(TEXT("%s: the light cannot be spawned (its name is taken)"), *L.Actor));
			continue;
		}
		UPointLightComponent* C = CastChecked<UPointLightComponent>(Actor->GetLightComponent());
		C->SetMobility(EComponentMobility::Movable);
		C->SetIntensityUnits(ELightUnits::Candelas);
		const bool bAltar = Tile.Tile == TEXT("17_25") && L.Actor == TEXT("StaticMeshActor628_Fire");
		const bool bHallFill = Tile.Tile == TEXT("17_25") && (L.Actor == TEXT("Light23") || L.Actor == TEXT("Light29"));
		C->SetIntensity(bAltar ? 38.f : bHallFill ? 23.f : L.bFire ? L.IntensityCd*2.f : L.IntensityCd);
		C->SetAttenuationRadius(L.RadiusCm);
		C->SetLightColor(bAltar ? FLinearColor(0.16f,0.43f,1.f) : L.Color);
		if (USpotLightComponent* Spot = Cast<USpotLightComponent>(C))
		{
			Spot->SetInnerConeAngle(0.f);
			Spot->SetOuterConeAngle(L.ConeDeg);
		}
		FString Error;
		if (UMaterial* Function = LightFunction(FunctionsFolder, L.Effect, Error))
		{
			C->SetLightFunctionMaterial(Phase(FunctionsFolder, Function, FCrc::StrCrc32(*L.Actor) % Phases));
		}
		else if (!Error.IsEmpty())
		{
			Result.Errors.Add(FString::Printf(TEXT("%s: %s"), *L.Actor, *Error));
		}
		++Result.Placed;
		Result.Fires += L.bFire ? 1 : 0;
	}
	return Result;
}
} // namespace L2WorldLights
