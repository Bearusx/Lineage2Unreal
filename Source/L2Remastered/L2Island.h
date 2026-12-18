#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "L2Island.generated.h"

UCLASS()
class AL2IslandMode : public AGameModeBase
{
    GENERATED_BODY()
  public:
    AL2IslandMode();
    void InitGame(const FString& Map, const FString& Options, FString& Error) override;
    virtual void HandleStartingNewPlayer_Implementation(APlayerController* PC) override;
};

UCLASS()
class AL2IslandPlayer : public ACharacter
{
    GENERATED_BODY()
  public:
    AL2IslandPlayer();
    void BeginPlay() override;
    void Tick(float DeltaSeconds) override;
    UFUNCTION(Exec) void L2Body(int32 Index);
    UFUNCTION(Exec) void L2Weapon(int32 Index);
    UFUNCTION(Exec) void L2Action(const FString& Clip);
    UFUNCTION(Exec) void L2Armor(bool Equipped);
    UFUNCTION(Exec) void L2Names();
    UFUNCTION(Exec) void L2Outfit(int32 Group);
    UFUNCTION(Exec) void L2Item(const FString& Key, int32 Slot);
    void MoveAtScreen(APlayerController* PC, FVector2D Screen);
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Island") FString DisplayName;
    bool bNames = true;
    FString Body;
    TArray<FVector> Route;
    double MarkerStart = 0;

  private:
    UPROPERTY() TArray<TObjectPtr<USkeletalMeshComponent>> Parts;
    UPROPERTY() TObjectPtr<class USpringArmComponent> Arm;
    UPROPERTY() TMap<FString, TObjectPtr<class UAnimSequence>> Sequences;
    TArray<FString> Rows, Weapons, Outfits, Items;
    FString Style, Last;
    float TestYaw = 0;
    FVector TestGoal = FVector::ZeroVector;
    int32 TestFrames = 0;
    int32 Current = 0, Outfit = 0, Weapon = 0, Social = 0;
    float Walk = 320, Run = 460, Remaining = 0;
    bool bArmor = false;
    bool bInputReady = false, bOrbit = false;
    float OrbitTime = 0, OrbitTravel = 0, SavedX = 0, SavedY = 0, HoldTime = 0, StuckTime = 0;
    FVector ProgressPoint = FVector::ZeroVector;
    void SetDestination(const FVector& Goal);
    void HandleMouse(APlayerController* PC, float Dt);
    void ResetView(APlayerController* PC);
    void Dress();
    void PlayClip(const FString& Name, bool Loop);
};

UCLASS()
class AL2IslandHUD : public AHUD
{
    GENERATED_BODY()
  public:
    void DrawHUD() override;

  private:
    struct FPlate
    {
        TWeakObjectPtr<AActor> Actor;
        FString Name, Title;
    };
    TArray<FPlate> Nearby;
    UPROPERTY() TObjectPtr<UTexture2D> Orb;
    UPROPERTY() TObjectPtr<UTexture2D> Glow;
    double NextUpdate = 0;
};
