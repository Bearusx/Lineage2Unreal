#include "L2TimeSky.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "Components/AudioComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PostProcessVolume.h"
#include "Particles/ParticleSystem.h"
#include "Particles/ParticleSystemComponent.h"
#include "Sound/SoundCue.h"
#include "Sound/SoundWaveProcedural.h"
#include "UObject/ConstructorHelpers.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"
#include "Engine/World.h"
#include "UObject/StructOnScope.h"
#include "UObject/UnrealType.h"

namespace
{
double Wrap(double H) { return FMath::Fmod(FMath::Fmod(H, 24.) + 24., 24.); }

// GoodSkyV3 supplies Blueprint functions only. Use reflected parameters so both
// float and double pins work without depending on the Blueprint layout.
bool CallSky(AActor* Sky, FName Name, TOptional<double> Value = {})
{
	UFunction* Fn = Sky->FindFunction(Name);
	if (!Fn) return false;
	FStructOnScope Args(Fn);
	int32 Inputs = 0;
	for (TFieldIterator<FProperty> It(Fn); It && It->HasAnyPropertyFlags(CPF_Parm); ++It)
	{
		if (It->HasAnyPropertyFlags(CPF_ReturnParm | CPF_OutParm)) continue;
		auto* Number = CastField<FNumericProperty>(*It);
		if (!Value || !Number || !Number->IsFloatingPoint() || ++Inputs > 1) return false;
		Number->SetFloatingPointPropertyValue(Number->ContainerPtrToValuePtr<void>(Args.GetStructMemory()), *Value);
	}
	if (Inputs != int32(Value.IsSet())) return false;
	Sky->ProcessEvent(Fn, Args.GetStructMemory());
	return true;
}

// TimeEnv0.int [SunColor] keys, interpolated in linear space.
FLinearColor SunColor(double H)
{
	struct FKey { double Time; FColor RGB; };
	const FKey Keys[] = {{0,{162,65,0}}, {6,{255,122,23}}, {8,{255,219,151}},
		{15,{255,219,151}}, {20,{255,174,125}}, {24,{162,65,0}}};
	for (int i=1; i<UE_ARRAY_COUNT(Keys); ++i)
	{
		const auto& A = Keys[i-1];
		const auto& B = Keys[i];
		if (H <= B.Time)
			return FMath::Lerp(FLinearColor::FromSRGBColor(A.RGB), FLinearColor::FromSRGBColor(B.RGB),
				float((H-A.Time)/(B.Time-A.Time)));
	}
	return FLinearColor::White;
}
}

AL2TimeSky::AL2TimeSky()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.25f;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Clock"));
	static ConstructorHelpers::FObjectFinder<UParticleSystem> Drops(TEXT("/Game/StylizedWeather/EpicContents/P_RainStorm.P_RainStorm"));
	static ConstructorHelpers::FObjectFinder<USoundCue> Loop(TEXT("/Game/StylizedWeather/EpicContents/Rain_Heavy_Ext01_Cue.Rain_Heavy_Ext01_Cue"));
	Rain = CreateDefaultSubobject<UParticleSystemComponent>(TEXT("Rain"));
	Rain->SetupAttachment(RootComponent);
	Rain->bAutoActivate = false;
	Rain->SetTemplate(Drops.Object);
	RainSound = CreateDefaultSubobject<UAudioComponent>(TEXT("RainBed"));
	Thunder = CreateDefaultSubobject<UAudioComponent>(TEXT("DistantThunder"));
	for (auto* Audio : {RainSound.Get(), Thunder.Get()})
	{
		Audio->SetupAttachment(RootComponent);
		Audio->bAutoActivate = false;
		Audio->bAllowSpatialization = false;
	}
	RainSound->SetSound(Loop.Object);
}

#if WITH_EDITOR
void AL2TimeSky::PostEditChangeProperty(FPropertyChangedEvent& Event)
{
	const bool bWind = Event.GetPropertyName() == GET_MEMBER_NAME_CHECKED(AL2TimeSky, WindStrength)
		|| Event.GetPropertyName() == GET_MEMBER_NAME_CHECKED(AL2TimeSky, WindDirection);
	const bool bPreview = Event.GetPropertyName() == GET_MEMBER_NAME_CHECKED(AL2TimeSky, PreviewHour)
		|| Event.GetPropertyName() == GET_MEMBER_NAME_CHECKED(AL2TimeSky, Weather);
	const bool bDragging = (Event.ChangeType & EPropertyChangeType::Interactive) != 0;
	Super::PostEditChangeProperty(Event);
	if (bWind && GetWorld()) UpdateWind();
	if (bPreview && GetWorld() && !GetWorld()->IsGameWorld() && IsValid(Sky))
	{
		FEditorScriptExecutionGuard Guard;
		// Defer expensive skylight captures until the mouse is released.
		LastCapture = bDragging ? Wrap(PreviewHour) : -100.;
		ApplyHour(PreviewHour);
	}
}

void AL2TimeSky::PostEditUndo()
{
	Super::PostEditUndo();
	if (GetWorld() && !GetWorld()->IsGameWorld() && IsValid(Sky))
	{
		FEditorScriptExecutionGuard Guard;
		LastCapture = -100.;
		ApplyHour(PreviewHour);
	}
}
#endif

void AL2TimeSky::BeginPlay()
{
	Super::BeginPlay();
	PreviewTime();
}

void AL2TimeSky::PreviewTime()
{
	bSynchronized = false;
	if (!IsValid(Sky) || !CallSky(Sky, TEXT("Use Manual Time")))
	{
		UE_LOG(LogTemp, Error, TEXT("L2Time: missing GoodSkyV3 or UseManualTime"));
		return;
	}
	Sync();
#if WITH_EDITOR
	if (GetWorld() && !GetWorld()->IsGameWorld()) PreviewHour = Hour;
#endif
	UE_LOG(LogTemp, Display, TEXT("L2Time: GoodSkyV3 hour %.4f, rate %.2f"), Hour, ClockRate);
}

void AL2TimeSky::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (GetWorld()->IsGameWorld()) Sync();
#if WITH_EDITOR
	else if (!bWindInitialized && IsValid(Sky))
	{
		FEditorScriptExecutionGuard Guard;
		ApplyHour(PreviewHour);
	}
#endif
	UpdateStorm(DeltaSeconds);
}

void AL2TimeSky::Sync()
{
	if (bUseLocalWallClock)
	{
		ApplyHour(FDateTime::Now().GetTimeOfDay().GetTotalHours());
		return;
	}
	if (!bSynchronized)
	{
		SetL2Hour(StartHour);
		return;
	}
	ApplyHour(EpochHour + (FPlatformTime::Seconds() - EpochSeconds) * ClockRate / 3600.);

}

// An authoritative game-hour update resets the epoch, so the following tick
// continues from that hour. No assumption about a server packet format is needed.
void AL2TimeSky::SetL2Hour(double NewHour)
{
	bUseLocalWallClock = false;
	EpochSeconds = FPlatformTime::Seconds();
	EpochHour = Wrap(NewHour);
	bSynchronized = true;
	ApplyHour(EpochHour);
}

void AL2TimeSky::ApplyHour(double NewHour)
{
	if (!IsValid(Sky) || !IsValid(Sun) || !IsValid(Ambient)) return;
	Hour = Wrap(NewHour);
	// Cycle ramps are intentionally independent of the four-hour daylight clock.
	const float Phase01 = FMath::Fmod(GetWorld()->GetTimeSeconds() / FMath::Max(60.f, WeatherMinutes*60.f), 1.f);
	auto Band = [Phase01](float A, float B, float C, float D)
	{
		return FMath::SmoothStep(A,B,Phase01)*(1.f-FMath::SmoothStep(C,D,Phase01));
	};
	const bool Auto = Weather == EL2Weather::Cycle && GetWorld()->IsGameWorld();
	Cloud = Auto ? Band(.29f,.49f,.82f,.98f) : float(Weather >= EL2Weather::Overcast);
	Wet = Auto ? Band(.45f,.56f,.71f,.86f) : float(Weather >= EL2Weather::Rain);
	Storm = Auto ? Band(.59f,.63f,.66f,.71f) : float(Weather == EL2Weather::Thunderstorm);
	UpdateWind();
	const int32 Coverage = FMath::RoundToInt(2.f+2.f*Cloud+Wet);
	if (auto* P = FindFProperty<FIntProperty>(Sky->GetClass(), TEXT("CloudCoverage")))
		P->SetPropertyValue_InContainer(Sky, Coverage);
	const double Phase = (Hour - 6.) * 15.;
	const double Elevation = FMath::Sin(FMath::DegreesToRadians(Phase));
	const float Day = FMath::SmoothStep(-0.12, 0.16, Elevation);
	const float Transmission = 1.f-.34f*Cloud-.30f*Wet-.15f*Storm;
	if (auto* Tint = FindFProperty<FStructProperty>(Sky->GetClass(), TEXT("SkyTint"));
		Tint && Tint->Struct == TBaseStructure<FLinearColor>::Get())
	{
		FLinearColor C = FMath::Lerp(FLinearColor(.38f,.51f,.79f),FLinearColor::White,Day) * Transmission;
		C.A = 1;
		*Tint->ContainerPtrToValuePtr<FLinearColor>(Sky) = C;
	}
	if (Coverage != LastCoverage)
	{
		CallSky(Sky, TEXT("RefreshSky"));
		LastCoverage = Coverage;
	}
	if (!CallSky(Sky, TEXT("SetTimeOfDay"), Hour))
	{
		UE_LOG(LogTemp, Error, TEXT("L2Time: incompatible GoodSkyV3 SetTimeOfDay"));
		SetActorTickEnabled(false);
		return;
	}
	if (IsValid(Fog))
	{
		auto* F = Fog->GetComponent();
		F->SetFogDensity(.0015f + .003f*Cloud + .009f*Wet + .003f*Storm);
		F->SetStartDistance(16000.f - 13500.f*Wet);
		F->SetFogMaxOpacity(.22f + .42f*Wet);
		F->SetFogInscatteringColor(FMath::Lerp(FLinearColor(.006f,.012f,.026f), FLinearColor(.31f,.40f,.51f),Day));
	}
	if (IsValid(Exposure))
	{
		auto& P = Exposure->Settings;
		P.bOverride_AutoExposureMinBrightness = P.bOverride_AutoExposureMaxBrightness = true;
		P.bOverride_AutoExposureBias = P.bOverride_BloomIntensity = true;
		P.AutoExposureMinBrightness = -2.25f + 1.15f*Day;
		P.AutoExposureMaxBrightness = .4f + 2.75f*Day;
		P.AutoExposureBias = -.15f + .15f*Day;
		P.BloomIntensity = .18f;
	}
	const float Strength = FMath::Sqrt(FMath::Abs(Elevation));
	// Light travels opposite the sun, or the opposite moon below the horizon.
	Sun->SetActorRotation(FRotator(-Phase + (Elevation < 0 ? 180. : 0.), 180., 0.));
	Sun->GetComponent()->SetIntensity(FMath::Lerp(0.32f, 10.f, Day) * Strength * Transmission + Flash);
	Sun->GetComponent()->SetLightColor(FMath::Lerp(FLinearColor(.32f,.46f,1.f), SunColor(Hour), Day));
	auto* Light = Ambient->GetLightComponent();
	Light->SetIntensity(FMath::Lerp(.33f, .95f, Day) * Transmission);
	if (FMath::Abs(Hour - LastCapture) >= 0.1)
	{
		Light->RecaptureSky();
		LastCapture = Hour;
	}
}

// A short crack followed by staggered low-frequency echoes. Rebuild only on a strike.
void AL2TimeSky::RollThunder()
{
	constexpr int Rate = 24000;
	constexpr int Count = 5 * Rate;
	TArray<int16> Samples;
	Samples.SetNumUninitialized(Count);
	float Low = 0, Mid = 0;
	for (int i=0; i<Count; ++i)
	{
		const float T = float(i)/Rate;
		const float Noise = FMath::FRandRange(-1.f,1.f);
		Low += .023f*(Noise-Low);
		Mid += .105f*(Noise-Mid);
		const float Body = FMath::Exp(-.86f*T)*(.72f+.22f*FMath::Sin(T*11)+.16f*FMath::Sin(T*4));
		const float Sound = (3.f*Low+.8f*Mid)*Body + Noise*.18f*FMath::Exp(-16.f*T);
		Samples[i] = int16(23000.f*FMath::Clamp(Sound,-1.f,1.f)*FMath::Min(1.f,T*90.f)*FMath::Min(1.f,5.f-T));
	}
	auto* Wave = NewObject<USoundWaveProcedural>(this);
	Wave->SetSampleRate(Rate);
	Wave->NumChannels = 1;
	Wave->Duration = 5.f;
	Wave->QueueAudio(reinterpret_cast<const uint8*>(Samples.GetData()), Count*sizeof(int16));
	Thunder->SetSound(Wave);
	Thunder->Play();
	StopRumbleIn = 5.1f;
}

void AL2TimeSky::UpdateStorm(float Dt)
{
	UWorld* World = GetWorld();
	const bool Game = World->IsGameWorld();
	if (Game && StopRumbleIn > 0 && (StopRumbleIn -= Dt) <= 0) Thunder->Stop();
	if (Game && RumbleIn > 0 && (RumbleIn -= Dt) <= 0) RollThunder();
	bool Outside = false;
	if (Wet > .08f && !World->ViewLocationsRenderedLastFrame.IsEmpty())
	{
		const FVector Eye = World->ViewLocationsRenderedLastFrame[0];
		FCollisionQueryParams Query(SCENE_QUERY_STAT(L2RainRoof),true,this);
		if (Sky) Query.AddIgnoredActor(Sky);
		Outside = !World->LineTraceTestByChannel(Eye, Eye+FVector(0,0,5000), ECC_Visibility, Query);
		if (Outside) Rain->SetWorldLocation(Eye);
	}
	if (Outside != bRaining)
	{
		bRaining = Outside;
		if (Outside) Rain->ActivateSystem(true);
		else Rain->DeactivateSystem();
	}
	if (!Game) return;
	if (Wet > .08f)
	{
		RainSound->SetVolumeMultiplier(Wet*(Outside ? .35f : .07f));
		if (!RainSound->IsPlaying()) RainSound->Play();
	}
	else if (RainSound->IsPlaying()) RainSound->Stop();
	Flash = 0.f;
	if (Storm > .5f && (StrikeIn -= Dt) <= 0)
	{
		Flash = FMath::FRandRange(4.f, 8.f);
		StrikeIn = FMath::FRandRange(12.f, 32.f);
		RumbleIn = FMath::FRandRange(1.25f, 3.75f);
	}
}

// One update per weather change for all vegetation. Gust motion is GPU driven.
void AL2TimeSky::UpdateWind()
{
	if (!WindCollection && !bWindInitialized)
	{
		WindCollection = LoadObject<UMaterialParameterCollection>(nullptr,
			TEXT("/Game/L2/Materials/Masters/MPC_L2_Wind.MPC_L2_Wind"));
	}
	bWindInitialized = true;
	if (auto* Instance = GetWorld()->GetParameterCollectionInstance(WindCollection))
	{
		const float Angle = FMath::DegreesToRadians(WindDirection);
		const float Strength = FMath::Clamp(WindStrength*(1.f + .35f*Cloud + .55f*Wet + .85f*Storm),0.f,3.f);
		Instance->SetVectorParameterValue(TEXT("Wind"), FLinearColor(FMath::Cos(Angle), FMath::Sin(Angle), Strength, 0.f));
	}
}
