// The capture: a lit box in front of the camera comes out as a PNG of the asked size, not black.
#include "Components/StaticMeshComponent.h"
#include "Engine/PointLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "HAL/FileManager.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "L2TestWorld.h"
#include "L2WorldCapture.h"
#include "L2WorldDaylight.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FL2WorldCaptureTest, "L2Import.World.Capture",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FL2WorldCaptureTest::RunTest(const FString& Parameters)
{
	FL2TestWorld W(TEXT("L2CaptureTest"));
	L2WorldDaylight::Update(W.World, FL2Daylight());
	AStaticMeshActor* Box = W.World->SpawnActor<AStaticMeshActor>(FVector(500.0, 0.0, 0.0), FRotator::ZeroRotator);
	Box->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	W.World->SpawnActor<APointLight>(FVector(300.0, 0.0, 100.0), FRotator::ZeroRotator);

	FL2Camera Camera;
	Camera.Size = FIntPoint(64, 32);
	Camera.Warmup = 4;
	const FString Png = FPaths::AutomationTransientDir() / TEXT("L2Capture/still.png");
	IFileManager::Get().Delete(*Png);
	const auto Result = L2WorldCapture::Capture(W.World, Camera, Png);
	if (!TestTrue(TEXT("captured"), Result.HasValue()))
	{
		AddError(Result.GetError());
		return false;
	}
	TestTrue(TEXT("not black"), Result.GetValue().MeanLuma > 1.0);
	TArray<uint8> Bytes;
	TestTrue(TEXT("the PNG is written"), FFileHelper::LoadFileToArray(Bytes, *Png));
	IImageWrapperModule& Wrappers = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
	const TSharedPtr<IImageWrapper> Image = Wrappers.CreateImageWrapper(EImageFormat::PNG);
	TestTrue(TEXT("a PNG of the asked size"),
	         Image->SetCompressed(Bytes.GetData(), Bytes.Num()) && Image->GetWidth() == 64 && Image->GetHeight() == 32);

	TestTrue(TEXT("a camera parses"), L2WorldCapture::ParseCamera(TEXT("1,2,3,-10,90")).HasValue());
	const auto Wide = L2WorldCapture::ParseCamera(TEXT("1,2,3,-10,90,100"));
	TestTrue(TEXT("with its field of view"), Wide.HasValue() && Wide.GetValue().FovDeg == 100.f &&
	                                             Wide.GetValue().Rotation == FRotator(-10.0, 90.0, 0.0));
	TestTrue(TEXT("too few numbers"), L2WorldCapture::ParseCamera(TEXT("1,2,3")).HasError());
	TestTrue(TEXT("not a number"), L2WorldCapture::ParseCamera(TEXT("1,2,x,0,0")).HasError());
	return true;
}

#endif
