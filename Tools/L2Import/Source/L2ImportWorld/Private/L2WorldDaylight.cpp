#include "L2WorldDaylight.h"

#include "Algo/Count.h"
#include "UObject/UnrealType.h"
#include "LocationVolume.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "L2TileManifest.h"

namespace
{
constexpr float FogHeightFalloff = 0.01f; // nearly even with height, like L2's distance fog
const float OpaqueAtEnd = FMath::Loge(20.f); // −ln(1 − 0.95)

bool IsOurs(const AActor* Actor)
{
	return Actor->Tags.Contains(FName(L2WorldDaylight::Tag));
}

/** World Partition loads only the imported tiles' boxes: a rig actor must not be spatially loaded, or
 *  the next import would not see it. Info actors and lights already aren't; an APostProcessVolume is
 *  unless made so, and refuses the change while unbound (a check()), so it is unbound around it. */
void AlwaysLoaded(AActor* Actor)
{
	if (!Actor->GetIsSpatiallyLoaded())
	{
		return;
	}
	APostProcessVolume* Volume = Cast<APostProcessVolume>(Actor);
	const bool bUnbound = Volume != nullptr && Volume->bUnbound;
	if (Volume != nullptr)
	{
		Volume->bUnbound = false;
	}
	if (Actor->CanChangeIsSpatiallyLoadedFlag())
	{
		Actor->SetIsSpatiallyLoaded(false);
		Actor->MarkPackageDirty();
	}
	if (Volume != nullptr)
	{
		Volume->bUnbound = bUnbound;
	}
}

/** The rig's actor of class T: the tagged one (extra tagged ones are removed), else a new one. */
template <typename T>
T* FindOrSpawn(UWorld* World, const TCHAR* Label, FL2DaylightResult& Result)
{
	T* Found = nullptr;
	for (TActorIterator<T> It(World); It; ++It)
	{
		if (It->GetClass() != T::StaticClass() || !IsOurs(*It))
		{
			continue;
		}
		if (Found == nullptr)
		{
			Found = *It;
		}
		else
		{
			World->EditorDestroyActor(*It, false);
			++Result.Removed;
		}
	}
	if (Found != nullptr)
	{
		AlwaysLoaded(Found);
		return Found;
	}
	FActorSpawnParameters Params;
	Params.ObjectFlags = RF_Transactional;
	T* Made = World->SpawnActor<T>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
	check(Made);
	AlwaysLoaded(Made);
	Made->Tags.Add(FName(L2WorldDaylight::Tag));
	Made->SetActorLabel(Label);
	Made->SetFolderPath(L2WorldDaylight::Folder);
	++Result.Made;
	return Made;
}

/** Untagged actors of class T (the editor's default lighting): they would double the rig. */
template <typename T>
void RemoveStrays(UWorld* World, FL2DaylightResult& Result)
{
	TArray<T*> Strays;
	for (TActorIterator<T> It(World); It; ++It)
	{
		if (!IsOurs(*It))
		{
			Strays.Add(*It);
		}
	}
	for (T* Stray : Strays)
	{
		World->EditorDestroyActor(Stray, false);
		++Result.Removed;
	}
}
} // namespace

namespace L2WorldDaylight
{
FL2Daylight FromTiles(const TArray<FL2TileManifest>& Tiles)
{
	FL2Daylight D;
	const FL2TileSun* Best = nullptr;
	int32 BestCount = 0;
	for (const FL2TileManifest& T : Tiles)
	{
		if (!T.Sun)
		{
			continue;
		}
		const int32 Count = Algo::CountIf(Tiles, [&](const FL2TileManifest& O) { return O.Sun && O.Sun->Rotation.Equals(T.Sun->Rotation, 1e-3); });
		if (Count > BestCount)
		{
			Best = &*T.Sun;
			BestCount = Count;
		}
	}
	if (Best != nullptr)
	{
		D.SunRotation = Best->Rotation;
		D.SunColor = Best->Color;
	}
	const FL2TileFog* Fog = nullptr;
	for (const FL2TileManifest& T : Tiles)
	{
		if (T.Fog && (Fog == nullptr || (!Fog->Color && T.Fog->Color)))
		{
			Fog = &*T.Fog;
		}
	}
	if (Fog != nullptr)
	{
		D.FogColor = Fog->Color;
		D.FogStartCm = Fog->StartCm;
		if (Fog->EndCm > Fog->StartCm)
		{
			D.FogDensity = FMath::Clamp(1000.f * OpaqueAtEnd / (Fog->EndCm - Fog->StartCm), 0.f, 10.f);
		}
	}
	return D;
}

TOptional<FL2Daylight> FromTileDir(const FString& Dir, FString& OutError)
{
	TArray<FString> Names;
	IFileManager::Get().FindFiles(Names, *(Dir / TEXT("*")), false, true);
	Names.Sort();
	TArray<FL2TileManifest> Tiles;
	for (const FString& Name : Names)
	{
		const FString Path = Dir / Name / TEXT("tile.json");
		if (!IFileManager::Get().FileExists(*Path))
		{
			continue;
		}
		auto Tile = LoadTileManifest(Path);
		if (Tile.HasError())
		{
			OutError = Tile.GetError();
			return {};
		}
		Tiles.Add(Tile.StealValue());
	}
	return FromTiles(Tiles);
}

FL2DaylightResult Update(UWorld* World, const FL2Daylight& Daylight)
{
	FL2DaylightResult Result;
	RemoveStrays<ADirectionalLight>(World, Result);
	RemoveStrays<ASkyLight>(World, Result);
	RemoveStrays<ASkyAtmosphere>(World, Result);
	RemoveStrays<AVolumetricCloud>(World, Result);
	RemoveStrays<AExponentialHeightFog>(World, Result);

	ADirectionalLight* Sun = FindOrSpawn<ADirectionalLight>(World, TEXT("L2 Sun"), Result);
	Sun->SetActorRotation(Daylight.SunRotation);
	UDirectionalLightComponent* SunLight = Sun->GetComponent();
	SunLight->SetMobility(EComponentMobility::Movable);
	SunLight->SetIntensity(SunLux);
	SunLight->SetLightColor(Daylight.SunColor);
	SunLight->SetAtmosphereSunLight(true);
	SunLight->SetAtmosphereSunLightIndex(0);

	// The importer can also run in projects without GoodSky or the game module.
	UClass* ClockClass = FindObject<UClass>(nullptr, TEXT("/Script/L2Remastered.L2TimeSky"));
	UClass* DomeClass = ClockClass && World->GetWorldPartition() ?
		LoadClass<AActor>(nullptr, TEXT("/Game/GoodSkyV3/Blueprints/BP_GoodSkyV3.BP_GoodSkyV3_C")) : nullptr;
	if (!DomeClass)
	{
		FindOrSpawn<ASkyAtmosphere>(World, TEXT("L2 Sky Atmosphere"), Result);
		FindOrSpawn<AVolumetricCloud>(World, TEXT("L2 Clouds"), Result);
	}

	ASkyLight* Sky = FindOrSpawn<ASkyLight>(World, TEXT("L2 Sky Light"), Result);
	USkyLightComponent* SkyLight = Sky->GetLightComponent();
	SkyLight->SetMobility(EComponentMobility::Movable);
	SkyLight->SetRealTimeCapture(!DomeClass);
	AActor* BoundClock = nullptr;
	if (DomeClass)
	{
		FVector Center = FVector::ZeroVector;
		for (TActorIterator<ALocationVolume> It(World); It; ++It)
		{
			if (It->Tags.Contains(TEXT("L2.Area:B01 Talking Island")))
				Center = It->GetActorLocation();
		}
		auto EnsureActor = [&](UClass* Type, const TCHAR* Label)
		{
			AActor* Found = nullptr;
			for (TActorIterator<AActor> It(World, Type); It; ++It)
			{
				if (IsOurs(*It)) { Found = *It; break; }
			}
			if (!Found)
			{
				Found = World->SpawnActor<AActor>(Type, Center, FRotator::ZeroRotator);
				if (!Found) return Found;
				Found->Tags.Add(FName(Tag));
				Found->SetActorLabel(Label);
				Found->SetFolderPath(Folder);
				++Result.Made;
			}
			AlwaysLoaded(Found);
			Found->MarkPackageDirty();
			return Found;
		};
		AActor* Dome = EnsureActor(DomeClass, TEXT("L2 GoodSkyV3"));
		AActor* Clock = EnsureActor(ClockClass, TEXT("L2 Time"));
		if (Dome && Clock)
		{
			for (TActorIterator<AActor> It(World); It; ++It)
			{
				if (IsOurs(*It) && (It->IsA<ASkyAtmosphere>() || It->IsA<AVolumetricCloud>()))
				{
					World->EditorDestroyActor(*It, false);
					++Result.Removed;
				}
			}
			for (const TCHAR* Name : {TEXT("bAutoCycleInPlay"), TEXT("bShowSkyDebugIndicator")})
			{
				if (auto* Flag = FindFProperty<FBoolProperty>(DomeClass, Name))
					Flag->SetPropertyValue_InContainer(Dome, false);
			}
			FindFieldChecked<FObjectProperty>(ClockClass, TEXT("Sky"))->SetObjectPropertyValue_InContainer(Clock, Dome);
			FindFieldChecked<FObjectProperty>(ClockClass, TEXT("Sun"))->SetObjectPropertyValue_InContainer(Clock, Sun);
			FindFieldChecked<FObjectProperty>(ClockClass, TEXT("Ambient"))->SetObjectPropertyValue_InContainer(Clock, Sky);
			BoundClock = Clock;
		}
	}

	AExponentialHeightFog* Fog = FindOrSpawn<AExponentialHeightFog>(World, TEXT("L2 Height Fog"), Result);
	UExponentialHeightFogComponent* FogComponent = Fog->GetComponent();
	FogComponent->SetStartDistance(Daylight.FogStartCm);
	FogComponent->SetFogDensity(Daylight.FogDensity);
	FogComponent->SetFogHeightFalloff(FogHeightFalloff);
	FogComponent->SetFogInscatteringColor(Daylight.FogColor.Get(FLinearColor::Black)); // black: UE's default

	APostProcessVolume* Volume = FindOrSpawn<APostProcessVolume>(World, TEXT("L2 Post Process"), Result);
	Volume->bUnbound = true;
	FPostProcessSettings& S = Volume->Settings;
	S.bOverride_DynamicGlobalIlluminationMethod = true;
	S.DynamicGlobalIlluminationMethod = EDynamicGlobalIlluminationMethod::Lumen;
	S.bOverride_ReflectionMethod = true;
	S.ReflectionMethod = EReflectionMethod::Lumen;
	if (BoundClock)
	{
		FindFieldChecked<FObjectProperty>(ClockClass, TEXT("Fog"))->SetObjectPropertyValue_InContainer(BoundClock, Fog);
		FindFieldChecked<FObjectProperty>(ClockClass, TEXT("Exposure"))->SetObjectPropertyValue_InContainer(BoundClock, Volume);
		FEditorScriptExecutionGuard Guard;
		BoundClock->ProcessEvent(BoundClock->FindFunctionChecked(TEXT("PreviewTime")), nullptr);
	}
	for (AActor* Actor : {static_cast<AActor*>(Sun), static_cast<AActor*>(Sky), static_cast<AActor*>(Fog), static_cast<AActor*>(Volume)})
	{
		Actor->MarkPackageDirty();
	}
	return Result;
}
} // namespace L2WorldDaylight
