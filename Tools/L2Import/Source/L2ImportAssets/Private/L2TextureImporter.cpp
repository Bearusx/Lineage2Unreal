#include "L2TextureImporter.h"

#include "Engine/Texture2D.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "L2Metadata.h"
#include "L2ObjectManifest.h"
#include "Misc/FileHelper.h"
#include "Misc/SecureHash.h"
#include "Modules/ModuleManager.h"

namespace L2Texture
{
UTexture2D* Import(UPackage* Package, FName Name, const FString& PngPath, const FL2ObjectTexture& Spec, FString& OutError)
{
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *PngPath))
	{
		OutError = FString::Printf(TEXT("%s: cannot read %s"), *Name.ToString(), *PngPath);
		return nullptr;
	}
	const FString Hash = FSHA1::HashBuffer(Bytes.GetData(), Bytes.Num()).ToString();

	UTexture2D* Texture = FindObject<UTexture2D>(Package, *Name.ToString());
	const bool bNewPixels = Texture == nullptr || L2Metadata::Get(Texture, L2Metadata::SourceHash) != Hash;
	TArray<uint8> Raw;
	int32 Width = 0, Height = 0;
	bool bHasAlpha = false;
	if (bNewPixels)
	{
		IImageWrapperModule& Module = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
		const TSharedPtr<IImageWrapper> Png = Module.CreateImageWrapper(EImageFormat::PNG);
		if (!Png.IsValid() || !Png->SetCompressed(Bytes.GetData(), Bytes.Num()) || !Png->GetRaw(ERGBFormat::BGRA, 8, Raw))
		{
			OutError = FString::Printf(TEXT("%s: %s is not a readable PNG"), *Name.ToString(), *PngPath);
			return nullptr;
		}
		Width = static_cast<int32>(Png->GetWidth());
		Height = static_cast<int32>(Png->GetHeight());
		for (int32 I = 3; I < Raw.Num(); I += 4)
		{
			if (Raw[I] != 255)
			{
				bHasAlpha = true;
				break;
			}
		}
	}
	if (Texture == nullptr)
	{
		Texture = NewObject<UTexture2D>(Package, Name, RF_Public | RF_Standalone);
	}
	Texture->PreEditChange(nullptr);
	if (bNewPixels)
	{
		Texture->Source.Init(Width, Height, 1, 1, TSF_BGRA8, Raw.GetData());
		Texture->CompressionNoAlpha = !bHasAlpha;
		L2Metadata::Set(Texture, L2Metadata::SourceHash, Hash);
	}
	Texture->SRGB = true;
	Texture->CompressionSettings = TC_Default;
	Texture->LODGroup = TEXTUREGROUP_World;
	// The client flipbook has no gutters. Coarse mips mix the neighbouring
	// frames along the UV seam and draw bright vertical lines.
	const bool bFireAtlas = Spec.Source == TEXT("FX_E_T.Flameset.de_fire_0000");
	Texture->MipGenSettings = bFireAtlas ? TMGS_NoMipmaps : TMGS_FromTextureGroup;
	if (bFireAtlas || Spec.Source == TEXT("FX_E_T.Flameset.de_fire_glow"))
	{
		Texture->NeverStream = true;
	}
	Texture->AddressX = Spec.bClampU ? TA_Clamp : TA_Wrap;
	Texture->AddressY = Spec.bClampV ? TA_Clamp : TA_Wrap;
	L2Metadata::Set(Texture, L2Metadata::Source, Spec.Source);
	L2Metadata::Set(Texture, L2Metadata::Linear, Spec.bSrgb ? TEXT("false") : TEXT("true"));
	Texture->PostEditChange();
	Texture->MarkPackageDirty();
	return Texture;
}
} // namespace L2Texture
