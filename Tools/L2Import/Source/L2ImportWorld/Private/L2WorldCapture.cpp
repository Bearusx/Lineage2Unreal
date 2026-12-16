#include "L2WorldCapture.h"

#include "Components/SceneCaptureComponent2D.h"
#include "Engine/SceneCapture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "AssetCompilingManager.h"
#include "ContentStreaming.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInterface.h"
#include "ShaderCompiler.h"
#include "ComponentRecreateRenderStateContext.h"
#include "Components/StaticMeshComponent.h"
#include "UObject/UnrealType.h"
#include "FileHelpers.h"
#include "HAL/IConsoleManager.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "WorldPartition/WorldPartition.h"
#include "WorldPartition/WorldPartitionEditorLoaderAdapter.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RenderingThread.h"
#include "TextureResource.h"
#include "UObject/Package.h"

namespace L2WorldCapture
{
TValueOrError<FL2CaptureResult, FString> Capture(UWorld* World, const FL2Camera& Camera, const FString& PngPath)
{
	const double Start = FPlatformTime::Seconds();
	if (Camera.Size.X <= 0 || Camera.Size.Y <= 0)
	{
		return MakeError(TEXT("the image size must be positive"));
	}
	if (World->Scene == nullptr)
	{
		return MakeError(TEXT("the world has no render scene (run with -AllowCommandletRendering -RenderOffscreen)"));
	}
	UTextureRenderTarget2D* Target = NewObject<UTextureRenderTarget2D>(GetTransientPackage());
	Target->RenderTargetFormat = RTF_RGBA8_SRGB;
	Target->ClearColor = FLinearColor::Black;
	Target->InitAutoFormat(Camera.Size.X, Camera.Size.Y);
	Target->UpdateResourceImmediate(true);

	FActorSpawnParameters Params;
	Params.ObjectFlags = RF_Transient;
	ASceneCapture2D* Actor = World->SpawnActor<ASceneCapture2D>(Camera.LocationCm, Camera.Rotation, Params);
	if (Actor == nullptr)
	{
		return MakeError(TEXT("cannot spawn the scene capture"));
	}
	USceneCaptureComponent2D* C = Actor->GetCaptureComponent2D();
	C->TextureTarget = Target;
	C->CaptureSource = SCS_FinalColorLDR;
	C->FOVAngle = Camera.FovDeg;
	C->bCaptureEveryFrame = false;
	C->bCaptureOnMovement = false;
	C->bAlwaysPersistRenderingState = true; // Lumen and eye adaptation keep their history between frames
	if (!C->IsRegistered() || !C->IsVisible())
	{
		World->EditorDestroyActor(Actor, false);
		return MakeError(TEXT("the scene capture is not registered or not visible"));
	}
	for (int32 Frame = 0; Frame <= FMath::Max(0, Camera.Warmup); ++Frame)
	{
		C->CaptureScene();
		FlushRenderingCommands();
	}
	TArray<FColor> Pixels;
	const bool bRead = Target->GameThread_GetRenderTargetResource()->ReadPixels(Pixels);
	World->EditorDestroyActor(Actor, false);
	if (!bRead || Pixels.Num() != Camera.Size.X * Camera.Size.Y)
	{
		return MakeError(TEXT("cannot read the rendered image back"));
	}
	double Luma = 0.0;
	for (FColor& P : Pixels)
	{
		P.A = 255;
		Luma += 0.2126 * P.R + 0.7152 * P.G + 0.0722 * P.B;
	}
	TArray64<uint8> Png;
	FImageUtils::PNGCompressImageArray(Camera.Size.X, Camera.Size.Y, TArrayView64<const FColor>(Pixels.GetData(), Pixels.Num()), Png);
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(PngPath), true);
	if (!FFileHelper::SaveArrayToFile(Png, *PngPath))
	{
		return MakeError(FString::Printf(TEXT("cannot write %s"), *PngPath));
	}
	FL2CaptureResult Result;
	Result.MeanLuma = Luma / Pixels.Num();
	Result.Seconds = FPlatformTime::Seconds() - Start;
	return MakeValue(Result);
}

int32 RunShots(const FString& Params)
{
	FString Map, Out, Shots, SizeText = TEXT("1920x1080");
	int32 Warmup = 64;
	double Radius = 150000.0;
	FParse::Value(*Params, TEXT("-map="), Map);
	FParse::Value(*Params, TEXT("-out="), Out);
	FParse::Value(*Params, TEXT("-shots="), Shots, false);
	FParse::Value(*Params, TEXT("-size="), SizeText);
	FParse::Value(*Params, TEXT("-warmup="), Warmup);
	FParse::Value(*Params, TEXT("-radius="), Radius);
	FString W, H;
	if (Map.IsEmpty() || Out.IsEmpty() || Shots.IsEmpty() || !SizeText.Split(TEXT("x"), &W, &H) || Radius <= 0.0)
	{
		UE_LOG(LogTemp, Error, TEXT("L2.CaptureWorld: needs -map=, -out=, -shots=<name>:<x,y,z,pitch,yaw[,fov]>[;...]"));
		return 2;
	}
	TArray<TPair<FString, FL2Camera>> Cameras;
	TArray<FString> Items;
	Shots.ParseIntoArray(Items, TEXT(";"));
	for (const FString& Item : Items)
	{
		FString Name, Pose;
		const auto Camera = Item.Split(TEXT(":"), &Name, &Pose) ? L2WorldCapture::ParseCamera(Pose)
		                                                         : MakeError(FString::Printf(TEXT("shot \"%s\": expected name:camera"), *Item));
		if (Camera.HasError() || !FPaths::ValidatePath(Name))
		{
			UE_LOG(LogTemp, Error, TEXT("L2.CaptureWorld: %s"), Camera.HasError() ? *Camera.GetError() : *(TEXT("bad shot name ") + Name));
			return 2;
		}
		FL2Camera C = Camera.GetValue();
		C.Size = FIntPoint(FCString::Atoi(*W), FCString::Atoi(*H));
		C.Warmup = Warmup;
		Cameras.Emplace(Name, C);
	}
	// As in L2ImportWorld: a commandlet view never sets volumetric fog up.
	if (auto* Delay = IConsoleManager::Get().FindConsoleVariable(TEXT("r.PSOPrecache.ProxyCreationWhenPSOReady")))
		Delay->Set(0, ECVF_SetByCode);
	if (IConsoleVariable* Fog = IConsoleManager::Get().FindConsoleVariable(TEXT("r.VolumetricFog")))
	{
		Fog->Set(0, ECVF_SetByCode);
	}
	UWorld* World = FPackageName::DoesPackageExist(Map) ? UEditorLoadingAndSavingUtils::LoadMap(Map) : nullptr;
	if (World == nullptr)
	{
		UE_LOG(LogTemp, Error, TEXT("L2.CaptureWorld: %s: cannot load the map"), *Map);
		return 2;
	}
	TArray<UWorldPartitionEditorLoaderAdapter*> Loaded;
	if (UWorldPartition* Partition = World->GetWorldPartition())
	{
		for (const auto& [Name, C] : Cameras)
		{
			const FVector Reach(Radius, Radius, HALF_WORLD_MAX);
			Loaded.Add(Partition->CreateLoadedEditorRegion(FBox(C.LocationCm - Reach, C.LocationCm + Reach), false));
		}
	}
	float Hour;
	if (FParse::Value(*Params, TEXT("-hour="), Hour))
	{
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			if (It->GetClass()->GetPathName() != TEXT("/Script/L2Remastered.L2TimeSky")) continue;
			auto* Prop = FindFieldChecked<FDoubleProperty>(It->GetClass(), TEXT("PreviewHour"));
			Prop->SetPropertyValue_InContainer(*It, Hour);
			FPropertyChangedEvent Changed(Prop);
			It->PostEditChangeProperty(Changed);
			float Strength;
			if (FParse::Value(*Params, TEXT("-wind="), Strength))
			{
				auto* Wind = FindFieldChecked<FFloatProperty>(It->GetClass(), TEXT("WindStrength"));
				Wind->SetPropertyValue_InContainer(*It, Strength);
				FPropertyChangedEvent WindChanged(Wind);
				It->PostEditChangeProperty(WindChanged);
			}
			break;
		}
	}
	// Give async material and render proxy setup real editor frames before capture.
	auto Render = [World, Cameras, Out, Loaded]() -> int32
	{
		FAssetCompilingManager::Get().FinishAllCompilation();
		GShaderCompilingManager->FinishAllCompilation();
		{ FGlobalComponentRecreateRenderStateContext Refresh; }
		World->SendAllEndOfFrameUpdates();
		FlushRenderingCommands();
		IStreamingManager::Get().StreamAllResources(30.0f);
		int32 Failed = 0;
		for (const auto& [Name, C] : Cameras)
		{
			const FString Png = Out / Name + TEXT(".png");
			const auto Result = L2WorldCapture::Capture(World, C, Png);
			if (Result.HasError())
			{
				UE_LOG(LogTemp, Error, TEXT("L2.CaptureWorld: %s: %s"), *Name, *Result.GetError());
				++Failed;
				continue;
			}
			UE_LOG(LogTemp, Display, TEXT("L2.CaptureWorld: %s: %s, mean luma %.1f, %.1f s"), *Name, *Png, Result.GetValue().MeanLuma,
			       Result.GetValue().Seconds);
		}
		if (UWorldPartition* Partition = World->GetWorldPartition())
		{
			for (UWorldPartitionEditorLoaderAdapter* Area : Loaded)
			{
				Partition->ReleaseEditorLoaderAdapter(Area);
			}
		}
		return Failed == 0 ? 0 : 1;
	};
	if (FParse::Param(FCommandLine::Get(), TEXT("L2ExitAfterShots")))
	{
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Render](float)
		{
			const int32 Code = Render();
			UE_LOG(LogTemp, Display, TEXT("L2.CaptureWorld: done, code %d"), Code);
			FPlatformMisc::RequestExit(false);
			return false;
		}), 8.f);
		return -1;
	}
	return Render();
}

TValueOrError<FL2Camera, FString> ParseCamera(const FString& Text)
{
	TArray<FString> Parts;
	Text.ParseIntoArray(Parts, TEXT(","));
	if (Parts.Num() != 5 && Parts.Num() != 6)
	{
		return MakeError(FString::Printf(TEXT("camera \"%s\": expected x,y,z,pitch,yaw[,fov]"), *Text));
	}
	TArray<double> V;
	for (const FString& Part : Parts)
	{
		const FString Trimmed = Part.TrimStartAndEnd();
		if (!Trimmed.IsNumeric())
		{
			return MakeError(FString::Printf(TEXT("camera \"%s\": %s is not a number"), *Text, *Trimmed));
		}
		V.Add(FCString::Atod(*Trimmed));
	}
	FL2Camera Camera;
	Camera.LocationCm = FVector(V[0], V[1], V[2]);
	Camera.Rotation = FRotator(V[3], V[4], 0.0);
	if (V.Num() == 6)
	{
		Camera.FovDeg = static_cast<float>(V[5]);
	}
	return MakeValue(Camera);
}
} // namespace L2WorldCapture

namespace
{
/** `L2.CaptureWorld`: runs RunShots with the parameters in the file named by L2UE_SHOTS_ARGS (a file:
 *  -ExecCmds splits on commas, which cameras need). Run from the editor offscreen, not a commandlet: a
 *  commandlet's scene capture draws nothing (no engine frames). */
FAutoConsoleCommand CaptureWorldCommand(TEXT("L2.CaptureWorld"), TEXT("L2.CaptureWorld: RunShots with the file $L2UE_SHOTS_ARGS"),
                                        FConsoleCommandDelegate::CreateLambda([] {
	                                        const FString Path = FPlatformMisc::GetEnvironmentVariable(TEXT("L2UE_SHOTS_ARGS"));
	                                        FString Params;
	                                        if (Path.IsEmpty() || !FFileHelper::LoadFileToString(Params, *Path))
	                                        {
		                                        UE_LOG(LogTemp, Error, TEXT("L2.CaptureWorld: cannot read L2UE_SHOTS_ARGS (%s)"), *Path);
		                                        return;
	                                        }
	                                        const int32 Code = L2WorldCapture::RunShots(Params.TrimStartAndEnd());
                                            if (Code == -1) return;
	                                        UE_LOG(LogTemp, Display, TEXT("L2.CaptureWorld: done, code %d"), Code);
                                        }));
} // namespace
