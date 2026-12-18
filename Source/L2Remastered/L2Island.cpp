#include "L2Island.h"
#include "L2IslandRoute.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Texture2D.h"
#include "Animation/AnimSequence.h"
#include "Kismet/KismetSystemLibrary.h"

#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Canvas.h"
#include "Animation/SkeletalMeshActor.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/PlayerInput.h"
#include "GameFramework/DefaultPawn.h"
#include "Engine/SkeletalMesh.h"

AL2IslandMode::AL2IslandMode()
{
    DefaultPawnClass = AL2IslandPlayer::StaticClass();
    HUDClass = AL2IslandHUD::StaticClass();
}
void AL2IslandMode::InitGame(const FString& Map, const FString& Options, FString& Error)
{
    Super::InitGame(Map, Options, Error);
    const FString Root = FPaths::ProjectContentDir() / TEXT("L2/PlayerData");
    if (!FPaths::FileExists(Root / TEXT("Bodies.tsv")) || !FPaths::FileExists(Root / TEXT("Weapons.txt")))
    {
        DefaultPawnClass = ADefaultPawn::StaticClass();
        HUDClass = AHUD::StaticClass();
    }
}
void AL2IslandMode::HandleStartingNewPlayer_Implementation(APlayerController* PC)
{
    if (DefaultPawnClass == AL2IslandPlayer::StaticClass() && !PC->GetPawn() && !MustSpectate(PC))
    {
        RestartPlayerAtTransform(PC, FTransform(FRotator(0, 45, 0), FVector(-336710, 978140, -14870)));
        if (PC->GetPawn())
            return;
    }
    Super::HandleStartingNewPlayer_Implementation(PC);
}
AL2IslandPlayer::AL2IslandPlayer()
{
    PrimaryActorTick.bCanEverTick = true;
    bUseControllerRotationYaw = false;
    GetCharacterMovement()->bOrientRotationToMovement = true;
    GetCharacterMovement()->RotationRate = FRotator(0, 540, 0);
    GetCapsuleComponent()->InitCapsuleSize(36, 92);
    GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    GetMesh()->SetVisibility(false);
    GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    for (int32 I = 0; I < 9; ++I)
    {
        auto* Part = CreateDefaultSubobject<USkeletalMeshComponent>(*FString::Printf(TEXT("Part%d"), I));
        Part->SetupAttachment(GetMesh());
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Parts.Add(Part);
    }
    Arm = CreateDefaultSubobject<USpringArmComponent>(TEXT("Orbit"));
    Arm->SetupAttachment(RootComponent);
    Arm->bUsePawnControlRotation = true;
    Arm->TargetArmLength = 920;
    Arm->SetRelativeLocation(FVector(0, 0, 60));
    auto* Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("View"));
    Camera->SetupAttachment(Arm, USpringArmComponent::SocketName);
    Camera->SetFieldOfView(50);
    Camera->PostProcessSettings.bOverride_MotionBlurAmount = true;
    Camera->PostProcessSettings.MotionBlurAmount = 0;
}
void AL2IslandPlayer::BeginPlay()
{
    Super::BeginPlay();
    const FString Root = FPaths::ProjectContentDir() / TEXT("L2/PlayerData");
    FFileHelper::LoadFileToStringArray(Rows, *(Root / TEXT("Bodies.tsv")));
    FFileHelper::LoadFileToStringArray(Weapons, *(Root / TEXT("Weapons.txt")));
    FFileHelper::LoadFileToStringArray(Outfits, *(Root / TEXT("Outfits.tsv")));
    FFileHelper::LoadFileToStringArray(Items, *(Root / TEXT("Items.tsv")));
    if (!ensure(Rows.Num() == 14 && Weapons.Num() == 6))
        return;
    L2Body(0);
    GetCharacterMovement()->SetMovementMode(MOVE_None);
}
void AL2IslandPlayer::L2Body(int32 Index)
{
    if (!Rows.IsValidIndex(Index))
        return;
    TArray<FString> V;
    Rows[Index].ParseIntoArray(V, TEXT("\t"), false);
    if (V.Num() != 16)
        return;
    const float Radius = FCString::Atof(*V[1]), Half = FCString::Atof(*V[2]);
    auto* Leader = LoadObject<USkeletalMesh>(nullptr, *V[5]);
    if (!Leader)
        return;
    Current = Index;
    Body = V[0];
    Walk = FCString::Atof(*V[3]);
    Run = FCString::Atof(*V[4]);
    const float Diff = Half - GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
    GetCapsuleComponent()->SetCapsuleSize(Radius, Half);
    AddActorWorldOffset(FVector(0, 0, Diff));
    GetMesh()->SetRelativeTransform(FTransform(FRotator(0, -90, 0), FVector(0, 0, -Half), FVector(4)));
    GetMesh()->SetSkeletalMesh(Leader);
    Sequences.Reset();
    Dress();
    L2Weapon(Weapon);
    UE_LOG(LogTemp, Display, TEXT("L2PLAYER body %s"), *Body);
}
void AL2IslandPlayer::L2Outfit(int32 Group)
{
    if (Group == 0)
    {
        L2Armor(false);
        return;
    }
    for (const FString& Row : Outfits)
    {
        TArray<FString> V;
        Row.ParseIntoArray(V, TEXT("\t"), false);
        if (V.Num() == 6 && Body == V[0] && FCString::Atoi(*V[1]) == Group)
        {
            bArmor = true;
            Outfit = Group;
            for (int32 I = 0; I < 4; ++I)
            {
                Parts[I]->SetSkeletalMesh(LoadObject<USkeletalMesh>(nullptr, *V[I + 2]));
                Parts[I]->SetLeaderPoseComponent(GetMesh(), true);
            }
            return;
        }
    }
}
void AL2IslandPlayer::L2Item(const FString& Key, int32 Slot)
{
    // Slot 0 right weapon, 1 left weapon, 2 left shield.
    if (Slot < 0 || Slot > 2)
        return;
    for (const FString& Row : Items)
    {
        FString Name, Path;
        if (!Row.Split(TEXT("\t"), &Name, &Path) || !Name.Equals(Key, ESearchCase::IgnoreCase))
            continue;
        FName Socket = Slot == 0 ? TEXT("Weapon_R_Bone") : Slot == 1 ? TEXT("Weapon_L_Bone") : TEXT("Shield_L_Bone");
        auto* Part = Parts[Slot == 0 ? 7 : 8].Get();
        if (GetMesh()->DoesSocketExist(Socket))
        {
            Part->SetSkeletalMesh(LoadObject<USkeletalMesh>(nullptr, *Path));
            Part->AttachToComponent(GetMesh(), FAttachmentTransformRules::SnapToTargetIncludingScale, Socket);
        }
        return;
    }
}
void AL2IslandPlayer::L2Armor(bool Equipped)
{
    bArmor = Equipped;
    Dress();
}
void AL2IslandPlayer::Dress()
{
    Outfit = bArmor ? 1 : 0;
    if (!Rows.IsValidIndex(Current))
        return;
    TArray<FString> V;
    Rows[Current].ParseIntoArray(V, TEXT("\t"), false);
    if (V.Num() != 16)
        return;
    for (int32 I = 0; I < 7; ++I)
    {
        const auto& Path = V[(bArmor && I < 4 ? 12 : 5) + I];
        Parts[I]->SetSkeletalMesh(Path == TEXT("-") ? nullptr : LoadObject<USkeletalMesh>(nullptr, *Path));
        Parts[I]->SetLeaderPoseComponent(GetMesh(), true);
    }
}
void AL2IslandPlayer::L2Weapon(int32 Index)
{
    static const TCHAR* Styles[] = {TEXT("hand"), TEXT("1hs"),  TEXT("2hs"), TEXT("bow"),
                                    TEXT("pole"), TEXT("dual"), TEXT("1hs")};
    const int32 Pairs[][2] = {{-1, -1}, {0, 1}, {2, -1}, {-1, 3}, {4, -1}, {0, 0}, {5, -1}};
    if (Index < 0 || Index >= UE_ARRAY_COUNT(Styles) || Weapons.Num() != 6)
        return;
    Weapon = Index;
    Style = Styles[Index];
    for (int32 I = 0; I < 2; ++I)
    {
        auto* Item = Parts[I + 7].Get();
        int32 Id = Pairs[Index][I];
        FName Socket = I == 0 ? TEXT("Weapon_R_Bone") : Id == 1 ? TEXT("Shield_L_Bone") : TEXT("Weapon_L_Bone");
        Item->SetSkeletalMesh(Id < 0 ? nullptr : LoadObject<USkeletalMesh>(nullptr, *Weapons[Id]));
        if (Id >= 0 && ensure(GetMesh()->DoesSocketExist(Socket)))
            Item->AttachToComponent(GetMesh(), FAttachmentTransformRules::SnapToTargetIncludingScale, Socket);
    }
    Remaining = 0;
    Last.Reset();
    PlayClip(TEXT("wait_") + Style, true);
}
void AL2IslandPlayer::PlayClip(const FString& Name, bool Loop)
{
    if (Name == Last && Loop)
        return;
    if (!Sequences.Contains(Name))
    {
        const FString Path = TEXT("/Game/L2/Characters/Players/Animations/") + Body + TEXT("/") + Name;
        Sequences.Add(Name, FPackageName::DoesPackageExist(Path)
                                ? LoadObject<UAnimSequence>(nullptr, *(Path + TEXT(".") + Name))
                                : nullptr);
    }
    if (auto* Seq = Sequences[Name].Get())
    {
        Last = Name;
        GetMesh()->PlayAnimation(Seq, Loop);
        auto* Bow = Parts[8].Get();
        auto* Mesh = Bow->GetSkeletalMeshAsset();
        if (Mesh && Mesh->GetName().Equals(TEXT("draconic_bow_m00_wp"), ESearchCase::IgnoreCase))
        {
            if (Loop)
                Bow->SetAnimation(nullptr);
            else if (Name.EndsWith(TEXT("_bow")))
            {
                const FString Clip = Name + TEXT("_") + Body.ToLower();
                const FString Path = TEXT("/Game/L2/Characters/Players/Animations/Bow/") + Clip;
                if (FPackageName::DoesPackageExist(Path))
                {
                    auto* Motion = LoadObject<UAnimSequence>(nullptr, *(Path + TEXT(".") + Clip));
                    if (Motion && Motion->GetSkeleton() == Mesh->GetSkeleton())
                    {
                        Bow->PlayAnimation(Motion, false);
                        Bow->SetPlayRate(Motion->GetPlayLength() / FMath::Max(.001f, Seq->GetPlayLength()));
                        UE_LOG(LogTemp, Verbose, TEXT("L2PLAYER bow %s"), *Clip);
                    }
                }
            }
        }
        Remaining = Loop ? 0 : Seq->GetPlayLength();
    }
    else if (Loop && !Name.EndsWith(TEXT("_hand")))
        PlayClip(Name.Left(Name.Find(TEXT("_"))) + TEXT("_hand"), true);
}
void AL2IslandPlayer::L2Action(const FString& Clip)
{
    if (Clip.IsEmpty())
        return;
    for (auto Ch : Clip)
        if (!FChar::IsAlnum(Ch) && Ch != '_')
            return;
    PlayClip(Clip.ToLower(), false);
}
void AL2IslandPlayer::L2Names()
{
    bNames = !bNames;
}
void AL2IslandPlayer::ResetView(APlayerController* PC)
{
    Arm->TargetArmLength = 920;
    PC->SetControlRotation(FRotator(-2700. * 360. / 65536., GetActorRotation().Yaw, 0));
}

void AL2IslandPlayer::SetDestination(const FVector& Goal)
{
    TArray<FVector> NewPath;
    FVector Feet = GetActorLocation() - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
    if (!L2IslandRoute::Find(Feet, Goal, NewPath))
        return;
    const bool bNewGoal = Route.IsEmpty() || FVector::DistSquared2D(Route[0], Goal) > 16;
    Route = MoveTemp(NewPath);
    if (!bNewGoal)
        return;
    Remaining = 0;
    ProgressPoint = Feet;
    StuckTime = 0;
    MarkerStart = GetWorld()->GetTimeSeconds();
}

void AL2IslandPlayer::MoveAtScreen(APlayerController* PC, FVector2D Screen)
{
    FHitResult Hit;
    if (PC->GetHitResultAtScreenPosition(Screen, ECC_Visibility, FCollisionQueryParams(NAME_None, true, this), Hit) &&
        GetCharacterMovement()->IsWalkable(Hit) &&
        FVector::DistSquared2D(Hit.ImpactPoint, GetActorLocation()) < FMath::Square(16000.))
        SetDestination(Hit.ImpactPoint);
}
void AL2IslandPlayer::HandleMouse(APlayerController* PC, float Dt)
{
    if (!bInputReady)
    {
        bInputReady = true;
        PC->bShowMouseCursor = true;
        PC->SetInputMode(FInputModeGameAndUI().SetHideCursorDuringCapture(false).SetLockMouseToViewportBehavior(
            EMouseLockMode::DoNotLock));
        if (auto* Viewport = PC->GetWorld()->GetGameViewport())
            Viewport->SetHardwareCursor(EMouseCursor::Default, TEXT("Slate/L2/Pointer"), FVector2D::ZeroVector);
        ResetView(PC);
    }
    const bool Left = PC->IsInputKeyDown(EKeys::LeftMouseButton);
    const bool Right = PC->IsInputKeyDown(EKeys::RightMouseButton);
    const bool Both = Left && Right;
    if (PC->WasInputKeyJustPressed(EKeys::RightMouseButton))
    {
        OrbitTime = 0;
        OrbitTravel = 0;
        PC->GetMousePosition(SavedX, SavedY);
        PC->bShowMouseCursor = false;
        bOrbit = true;
    }
    if (bOrbit)
    {
        // Avoid applying the project's unrelated Enhanced Input sensitivity a second time.
        const float X = PC->PlayerInput ? PC->PlayerInput->GetRawKeyValue(EKeys::MouseX) : 0;
        const float Y = PC->PlayerInput ? PC->PlayerInput->GetRawKeyValue(EKeys::MouseY) : 0;
        OrbitTime += Dt;
        OrbitTravel += FMath::Abs(X) + FMath::Abs(Y);
        FRotator View = PC->GetControlRotation().GetNormalized();
        constexpr float Sensitivity = 3600.f * 360.f / 65536.f;
        View.Pitch = FMath::Clamp(View.Pitch + Y * Sensitivity * .01f, -79., 32.);
        View.Yaw += X * Sensitivity * .01f;
        PC->SetControlRotation(View);
        if (!Right)
        {
            bOrbit = false;
            PC->bShowMouseCursor = true;
            PC->SetMouseLocation(FMath::RoundToInt(SavedX), FMath::RoundToInt(SavedY));
            if (!Left && OrbitTime <= .2f && OrbitTravel < 4.f)
                ResetView(PC);
        }
    }
    float Wheel = PC->GetInputAnalogKeyState(EKeys::MouseWheelAxis);
    if (FMath::IsNearlyZero(Wheel))
        Wheel = PC->WasInputKeyJustPressed(EKeys::MouseScrollUp) - PC->WasInputKeyJustPressed(EKeys::MouseScrollDown);
    Arm->TargetArmLength = FMath::Clamp(Arm->TargetArmLength - Wheel * 80.f, 120.f, 1920.f);
    bool Manual = PC->IsInputKeyDown(EKeys::W) || PC->IsInputKeyDown(EKeys::A) || PC->IsInputKeyDown(EKeys::S) ||
                  PC->IsInputKeyDown(EKeys::D);
    if (Manual || Both)
        Route.Reset();
    if (Both)
    {
        OrbitTravel = 5;
        AddMovementInput(FRotator(0, PC->GetControlRotation().Yaw, 0).Vector());
    }
    const bool Click = PC->WasInputKeyJustPressed(EKeys::LeftMouseButton);
    HoldTime = Left ? HoldTime + Dt : 0;
    if (!Manual && !Right && (Click || HoldTime >= .08f))
    {
        HoldTime = 0;
        float X, Y;
        if (PC->GetMousePosition(X, Y))
            MoveAtScreen(PC, FVector2D(X, Y));
    }
    const FVector P = GetActorLocation();
    if (!Route.IsEmpty())
    {
        const double Tolerance = FMath::Max(14., GetVelocity().Size2D() * Dt * .8);
        while (!Route.IsEmpty() && FVector::DistSquared2D(P, Route.Last()) <= Tolerance * Tolerance)
            Route.Pop(EAllowShrinking::No);
        if (Route.IsEmpty())
            GetCharacterMovement()->StopMovementImmediately();
        else
        {
            if (FVector::DistSquared2D(P, ProgressPoint) > 64)
            {
                ProgressPoint = P;
                StuckTime = 0;
            }
            StuckTime += Dt;
            if (StuckTime > .65f)
                Route.Reset();
            else
                AddMovementInput((Route.Last() - P).GetSafeNormal2D());
        }
    }

}

void AL2IslandPlayer::Tick(float Dt)
{
    Super::Tick(Dt);

    auto* PC = Cast<APlayerController>(Controller);
    if (!PC || !PC->IsLocalController() || Body.IsEmpty())
        return;
    if (GetCharacterMovement()->MovementMode == MOVE_None)
    {
        FVector P = GetActorLocation();
        FHitResult Hit;
        if (!GetWorld()->LineTraceSingleByChannel(Hit, P, P - FVector(0, 0, 600), ECC_Visibility,
                                                  FCollisionQueryParams(NAME_None, true, this)))
            return;
        GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    }
#if !UE_BUILD_SHIPPING
    static const bool Test = FParse::Param(FCommandLine::Get(), TEXT("IslandSmokeTest"));
    if (Test)
    {
        const int32 Frame = ++TestFrames;
        if (Frame == 32)
        {
            int32 W, H;
            PC->GetViewportSize(W, H);
            TestYaw = PC->GetControlRotation().Yaw;
            MoveAtScreen(PC, FVector2D(W * .73, H * .47));
            UE_LOG(LogTemp, Display, TEXT("L2PLAYER route %d"), Route.Num());
            if (!Route.IsEmpty())
                TestGoal = Route[0];
        }
        if (Frame == 119)
        {
            UE_LOG(LogTemp, Display, TEXT("L2PLAYER yaw drift %.3f"), FRotator::NormalizeAxis(PC->GetControlRotation().Yaw - TestYaw));
            UE_LOG(LogTemp, Display, TEXT("L2PLAYER destination residual %.2f cm remaining %d"),
                   FVector::Dist2D(TestGoal, GetActorLocation()), Route.Num());
        }
        if (Frame == 34 || Frame == 45 || Frame == 120 || Frame == 195)
            FScreenshotRequest::RequestScreenshot(
                FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() /
                                                  FString::Printf(TEXT("Players/Preview%d.png"), Frame)),
                true, false);
        if (Frame == 60)
        {
            L2Body(3);
            L2Armor(true);
            L2Weapon(1);
        }
        if (Frame == 124)
        {
            L2Outfit(3);
            L2Item(TEXT("lineageweapons/broad_sword_m00_wp"), 0);
        }
        if (Frame == 135)
        {
            L2Body(8);
            L2Weapon(4);
            L2Action(TEXT("social_dance"));
        }
        if (Frame == 170)
        {
            L2Weapon(3);
            L2Action(TEXT("atk01_bow"));
            UE_LOG(LogTemp, Display, TEXT("L2PLAYER bow playback %d"), int32(Parts[8]->IsPlaying()));
        }
        if (Frame >= 210 && Frame < 350 && Frame % 10 == 0)
        {
            L2Body((Frame - 210) / 10);
            L2Weapon(Current % 7);
            PlayClip(TEXT("run_") + Style, true);
            UE_LOG(LogTemp, Display, TEXT("L2PLAYER test %s %s pos %s"), *Body, *Last, *GetActorLocation().ToString());
        }
        if (Frame >= 210 && Frame < 350)
            AddMovementInput(FVector(-1, 0, 0));
        if (Frame == 350)
            UKismetSystemLibrary::QuitGame(this, PC, EQuitPreference::Quit, false);
    }
#endif
    auto Press = [PC](FKey K) { return PC->WasInputKeyJustPressed(K); };
    auto Down = [PC](FKey K) { return PC->IsInputKeyDown(K); };
    if (Press(EKeys::R))
        L2Body((Current + 1) % Rows.Num());
    if (Press(EKeys::T))
        L2Weapon((Weapon + 1) % 7);
    if (Press(EKeys::B))
        L2Armor(!bArmor);
    if (Press(EKeys::V))
    {
        int32 Next = MAX_int32;
        for (const FString& Row : Outfits)
        {
            if (!Row.StartsWith(Body + TEXT("\t")))
                continue;
            int32 Id = FCString::Atoi(*Row + Body.Len() + 1);
            if (Id > Outfit)
                Next = FMath::Min(Next, Id);
        }
        L2Outfit(Next == MAX_int32 ? 0 : Next);
    }
    if (Press(EKeys::N))
        L2Names();
    if (Press(EKeys::SpaceBar))
    {
        Route.Reset();
        L2Action(TEXT("atk01_") + Style);
    }
    if (Press(EKeys::G))
    {
        Route.Reset();
        static const TCHAR* Clips[] = {TEXT("social_dance"), TEXT("social_bow"), TEXT("social_clap"),
                                       TEXT("social_laugh"), TEXT("social_yes"), TEXT("social_no")};
        L2Action(Clips[Social++ % UE_ARRAY_COUNT(Clips)]);
    }
    HandleMouse(PC, Dt);
    FRotator View = PC->GetControlRotation();
    bool Slow = Down(EKeys::LeftShift);
    GetCharacterMovement()->MaxWalkSpeed = Slow ? Walk : Run;
    FRotationMatrix Axes(FRotator(0, View.Yaw, 0));
    AddMovementInput(Axes.GetUnitAxis(EAxis::X), Down(EKeys::W) - Down(EKeys::S));
    AddMovementInput(Axes.GetUnitAxis(EAxis::Y), Down(EKeys::D) - Down(EKeys::A));
    Remaining -= Dt;
    if (Remaining <= 0)
        PlayClip(FString(GetVelocity().SizeSquared2D() < 16 ? TEXT("wait_")
                         : Slow                             ? TEXT("walk_")
                                                            : TEXT("run_")) +
                     Style,
                 true);
}

void AL2IslandHUD::DrawHUD()
{
    Super::DrawHUD();
    auto* Player = Cast<AL2IslandPlayer>(GetOwningPawn());
    if (!Canvas || !Player)
        return;
    const FVector Origin = Player->GetActorLocation();
    const double Now = GetWorld()->GetTimeSeconds();
    if (!Player->Route.IsEmpty())
    {
        if (!Orb)
            Orb = LoadObject<UTexture2D>(nullptr, TEXT("/Game/L2/Characters/Players/Marker/ballstyle.ballstyle"));
        if (!Glow)
            Glow = LoadObject<UTexture2D>(nullptr, TEXT("/Game/L2/Characters/Players/Marker/point_shine.point_shine"));
        const double Age = Now - Player->MarkerStart;
        FVector Goal = Player->Route[0] + FVector(0, 0, 3);
        FVector Eye = PlayerOwner->PlayerCameraManager->GetCameraLocation();
        FVector Center = Goal + FVector(0, 0, 42 + 6 * FMath::Cos(6 * Age));
        FVector2D P, Side, Foot;
        if (PlayerOwner->ProjectWorldLocationToScreen(Center, P, true) &&
            PlayerOwner->ProjectWorldLocationToScreen(
                Center + PlayerOwner->PlayerCameraManager->GetActorRightVector() * 16, Side, true) &&
            PlayerOwner->ProjectWorldLocationToScreen(Goal, Foot, true) &&
            !GetWorld()->LineTraceTestByChannel(Eye, Center, ECC_Visibility,
                                                FCollisionQueryParams(NAME_None, true, Player)))
        {
            const float Radius = FMath::Clamp(float((Side - P).Size()), 5.f, 48.f);
            FLinearColor Blue(.38f, .84f, 1.f, .85f);
            DrawLine(P.X, P.Y, Foot.X, Foot.Y, Blue, 1);
            FVector2D Previous;
            for (int I = 0; I <= 48; ++I)
            {
                const double Angle = I * PI / 24;
                FVector2D Here;
                FVector Edge = Goal + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0) * (28 + 3 * FMath::Cos(6 * Age));
                if (!PlayerOwner->ProjectWorldLocationToScreen(Edge, Here, true))
                    break;
                if (I > 0)
                {
                    DrawLine(Previous.X, Previous.Y, Here.X, Here.Y, FLinearColor(.07f, .47f, 1.f, .26f), 3.5);
                    DrawLine(Previous.X, Previous.Y, Here.X, Here.Y, Blue, 1);
                }
                Previous = Here;
            }
            auto Sprite = [&](UTexture2D* T, float R, FLinearColor Color) {
                if (T)
                    DrawTexture(T, P.X - R, P.Y - R, 2 * R, 2 * R, 0, 0, 1, 1, Color, BLEND_Additive);
            };
            Sprite(Glow, Radius * 2.6f, FLinearColor(.18f, .85f, 1.8f));
            Sprite(Orb, Radius * 1.3f, FLinearColor(.55f, 1.6f, 2.4f));
            Sprite(Glow, Radius, FLinearColor(1.7f, 2.f, 2.f));
            Sprite(Glow, Radius * .62f, FLinearColor(2.f, 3.f, 4.f));
        }
    }
    if (!Player->bNames)
        return;
    if (Now >= NextUpdate)
    {
        NextUpdate = Now + .35;
        Nearby.Reset();
        for (TActorIterator<ASkeletalMeshActor> It(GetWorld()); It; ++It)
        {
            if (!It->ActorHasTag(TEXT("B01NPC")) ||
                FVector::DistSquared(It->GetActorLocation(), Origin) > FMath::Square(2400.))
                continue;
            FPlate Entry;
            Entry.Actor = *It;
            for (FName Tag : It->Tags)
            {
                FString S = Tag.ToString();
                if (S.StartsWith(TEXT("Display_")))
                    Entry.Name = S.Mid(8);
                if (S.StartsWith(TEXT("Title_")))
                    Entry.Title = S.Mid(6);
            }
            if (!Entry.Name.IsEmpty())
                Nearby.Add(Entry);
        }
    }
    const float Scale = FMath::Clamp(Canvas->SizeY / 800.f, 1.f, 2.f);
    auto Draw = [&](const FVector& Top, const FString& Name, const FString& Title, bool Self) {
        FVector2D Screen;
        if (!PlayerOwner->ProjectWorldLocationToScreen(Top, Screen, true))
            return;
        if (Screen.X < 0 || Screen.X > Canvas->SizeX || Screen.Y < 0 || Screen.Y > Canvas->SizeY)
            return;
        const FVector Eye = PlayerOwner->PlayerCameraManager->GetCameraLocation();
        const float Fade = Self ? 1.f : FMath::Clamp((2100.f - float(FVector::Dist(Eye, Top))) / 500.f, 0.f, 1.f);
        if (Fade <= 0 || GetWorld()->LineTraceTestByChannel(Eye, Top, ECC_Visibility,
                                                            FCollisionQueryParams(NAME_None, false, Player)))
            return;
        auto Line = [&](const FString& Text, FLinearColor Color) {
            float W, H;
            GetTextSize(Text, W, H, nullptr, Scale);
            Screen.Y -= H;
            Color.A = Fade;
            DrawText(Text, FLinearColor(0, 0, 0, Fade), Screen.X - W / 2 + 1, Screen.Y + 1, nullptr, Scale);
            DrawText(Text, Color, Screen.X - W / 2, Screen.Y, nullptr, Scale);
        };
        Line(Name, Self ? FLinearColor::White : FLinearColor(.62f, .96f, 1.f));
        if (!Title.IsEmpty())
            Line(Title, FLinearColor(1.f, .78f, .36f));
    };
    for (const FPlate& Entry : Nearby)
    {
        if (auto* A = Entry.Actor.Get())
        {
            FVector Center, Extent;
            A->GetActorBounds(false, Center, Extent);
            auto P = A->GetActorLocation();
            P.Z = Center.Z + Extent.Z + 12;
            Draw(P, Entry.Name, Entry.Title, false);
        }
    }
    Draw(Origin + FVector(0, 0, Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 12),
         Player->DisplayName.IsEmpty() ? FString(TEXT("Adventurer")) : Player->DisplayName, TEXT(""), true);
}
