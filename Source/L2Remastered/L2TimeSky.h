#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "L2TimeSky.generated.h"

class ADirectionalLight;
class ASkyLight;
class UMaterialParameterCollection;
class AExponentialHeightFog;
class APostProcessVolume;
class UParticleSystemComponent;
class UAudioComponent;

UENUM(BlueprintType)
enum class EL2Weather : uint8 { Cycle, Clear, Overcast, Rain, Thunderstorm };

UCLASS(meta=(PrioritizeCategories="L2 Preview"))
class L2REMASTERED_API AL2TimeSky : public AActor
{
	GENERATED_BODY()
public:
	AL2TimeSky();
	virtual void BeginPlay() override;
	virtual bool ShouldTickIfViewportsOnly() const override { return true; }
	UPROPERTY(EditInstanceOnly, Category="L2 Preview")
	EL2Weather Weather = EL2Weather::Cycle;
	/** Multiplier for vegetation motion. Zero gives still air in any weather. */
	UPROPERTY(EditInstanceOnly, Category="L2 Preview", meta=(ClampMin="0", ClampMax="3", Delta="0.05"))
	float WindStrength = 1.f;
	/** Direction the air travels in degrees from world +X towards +Y. */
	UPROPERTY(EditInstanceOnly, Category="L2 Preview", meta=(ClampMin="0", ClampMax="360"))
	float WindDirection = 30.f;
	/** Length of one weather sequence in real minutes during Play. */
	UPROPERTY(EditInstanceOnly, Category="L2 Preview", meta=(ClampMin="1", ClampMax="240"))
	float WeatherMinutes = 30.f;
	UPROPERTY(EditInstanceOnly, Category="L2 Time")
	TObjectPtr<AExponentialHeightFog> Fog;
	UPROPERTY(EditInstanceOnly, Category="L2 Time")
	TObjectPtr<APostProcessVolume> Exposure;
	UPROPERTY(VisibleAnywhere, Category="L2 Weather")
	TObjectPtr<UParticleSystemComponent> Rain;
	UPROPERTY(VisibleAnywhere, Category="L2 Weather")
	TObjectPtr<UAudioComponent> RainSound;
	UPROPERTY(VisibleAnywhere, Category="L2 Weather")
	TObjectPtr<UAudioComponent> Thunder;
	virtual void Tick(float DeltaSeconds) override;

#if WITH_EDITORONLY_DATA
	/** Drag to preview the sky. 6 = sunrise, 12 = noon, 18 = sunset, 24 = midnight. Play uses the L2 clock. */
	UPROPERTY(EditInstanceOnly, Category="L2 Preview", meta=(DisplayName="Time of Day", UIMin="0", UIMax="24", ClampMin="0", ClampMax="24", Delta="0.05"))
	double PreviewHour = 14.0;
#endif
#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& Event) override;
	virtual void PostEditUndo() override;
#endif

	// Classic 166 Env.int [EnvSetup]. Offline starts at the configured Classic hour.
	UPROPERTY(EditAnywhere, Category="L2 Time")
	bool bUseLocalWallClock = false;
	UPROPERTY(EditAnywhere, Category="L2 Time", meta=(ClampMin="0"))
	double ClockRate = 6.0;
	UPROPERTY(EditAnywhere, Category="L2 Time")
	double StartHour = 14.0;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="L2 Time")
	double Hour = 12.0;
	UPROPERTY(EditInstanceOnly, Category="L2 Time")
	TObjectPtr<AActor> Sky;
	UPROPERTY(EditInstanceOnly, Category="L2 Time")
	TObjectPtr<ADirectionalLight> Sun;
	UPROPERTY(EditInstanceOnly, Category="L2 Time")
	TObjectPtr<ASkyLight> Ambient;

	UFUNCTION(CallInEditor, Category="L2 Time")
	void PreviewTime();
	UFUNCTION(BlueprintCallable, Category="L2 Time")
	void SetL2Hour(double NewHour);
private:
	void Sync();
	void UpdateStorm(float DeltaSeconds);
	void UpdateWind();
	UPROPERTY(Transient)
	TObjectPtr<UMaterialParameterCollection> WindCollection;
	bool bWindInitialized = false;
	void RollThunder();
	float Cloud = 0, Wet = 0, Storm = 0, Flash = 0;
	float StrikeIn = 4, RumbleIn = -1, StopRumbleIn = -1;
	bool bRaining = false;
	int32 LastCoverage = -1;
	void ApplyHour(double NewHour);
	double EpochSeconds = 0;
	double EpochHour = 0;
	bool bSynchronized = false;
	double LastCapture = -100;
};
