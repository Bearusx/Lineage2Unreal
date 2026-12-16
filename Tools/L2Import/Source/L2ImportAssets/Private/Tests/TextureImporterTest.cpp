// PNG → UTexture2D: flags from the manifest, alpha detection, re-import in place.
#include "Engine/Texture2D.h"
#include "TestGltf.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "L2Metadata.h"
#include "L2ObjectManifest.h"
#include "L2TextureImporter.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "UObject/Package.h"

#if WITH_DEV_AUTOMATION_TESTS

using L2TestGltf::WritePng;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FL2TextureImportTest, "L2Import.Assets.Texture",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FL2TextureImportTest::RunTest(const FString& Parameters)
{
	const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::AutomationTransientDir() / TEXT("L2Texture"));
	const FString Png = Dir / TEXT("wall.png");
	TestTrue(TEXT("png written"), WritePng(Png, FColor(10, 20, 30, 128)));
	FL2ObjectTexture Spec;
	Spec.UeName = TEXT("T_wall");
	Spec.Source = TEXT("SI_V_T.wall");
	Spec.bSrgb = false; // alpha-only use: imported sRGB anyway (alpha is never converted)
	Spec.bClampU = true;
	UPackage* Package = CreatePackage(TEXT("/Temp/L2ImportTests/T_wall"));

	FString Error;
	UTexture2D* First = L2Texture::Import(Package, TEXT("T_wall"), Png, Spec, Error);
	if (!TestNotNull(TEXT("imported"), First))
	{
		AddError(Error);
		return false;
	}
	TestEqual(TEXT("size"), static_cast<int32>(First->Source.GetSizeX()), 4);
	TestTrue(TEXT("srgb"), First->SRGB);
	TestTrue(TEXT("has alpha"), !First->CompressionNoAlpha);
	TestTrue(TEXT("clamp u"), First->AddressX == TA_Clamp);
	TestTrue(TEXT("wrap v"), First->AddressY == TA_Wrap);
	TestEqual(TEXT("source metadata"), L2Metadata::Get(First, L2Metadata::Source), FString(TEXT("SI_V_T.wall")));
	TestEqual(TEXT("linear noted"), L2Metadata::Get(First, L2Metadata::Linear), FString(TEXT("true")));
	const FString Hash = L2Metadata::Get(First, L2Metadata::SourceHash);
	TestFalse(TEXT("hash stored"), Hash.IsEmpty());
	const FGuid FirstSource = First->Source.GetId();

	// Same PNG: no new source. Other pixels (opaque): same asset, new source, no alpha.
	UTexture2D* Same = L2Texture::Import(Package, TEXT("T_wall"), Png, Spec, Error);
	TestTrue(TEXT("same asset"), Same == First);
	TestEqual(TEXT("source untouched"), Same->Source.GetId(), FirstSource);
	TestTrue(TEXT("png rewritten"), WritePng(Png, FColor(200, 100, 50, 255)));
	UTexture2D* Changed = L2Texture::Import(Package, TEXT("T_wall"), Png, Spec, Error);
	TestTrue(TEXT("same asset after change"), Changed == First);
	TestNotEqual(TEXT("hash changed"), L2Metadata::Get(Changed, L2Metadata::SourceHash), Hash);
	TestTrue(TEXT("no alpha now"), Changed->CompressionNoAlpha);

	TestNull(TEXT("missing png"), L2Texture::Import(Package, TEXT("T_gone"), Dir / TEXT("gone.png"), Spec, Error));
	TestTrue(TEXT("error names the file"), Error.Contains(TEXT("gone.png")));
	TestTrue(TEXT("not a png"), FFileHelper::SaveStringToFile(TEXT("text"), *(Dir / TEXT("bad.png"))));
	TestNull(TEXT("bad png"), L2Texture::Import(Package, TEXT("T_bad"), Dir / TEXT("bad.png"), Spec, Error));
	TestTrue(TEXT("bad png error"), Error.Contains(TEXT("not a readable PNG")));
	First->ClearFlags(RF_Standalone);
	return true;
}

#endif
