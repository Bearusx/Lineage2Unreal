// The few master materials every L2 material instance derives from, built in code (one per kind).
#pragma once

#include "CoreMinimal.h"
#include "L2ObjectManifest.h"
#include "UObject/StrongObjectPtr.h"

class UMaterial;

/** Parameter names shared by the masters and the material instance builder. */
namespace L2MasterParams
{
inline constexpr const TCHAR* BaseColor = TEXT("BaseColor");         // texture, rgb
inline constexpr const TCHAR* BaseColorTint = TEXT("BaseColorTint"); // vector; grey for a neutral stand-in
inline constexpr const TCHAR* Opacity = TEXT("Opacity");             // texture, alpha (Masked, Translucent)
inline constexpr const TCHAR* Emissive = TEXT("Emissive");           // texture, rgb
inline constexpr const TCHAR* EmissiveMask = TEXT("EmissiveMask");   // texture, alpha; white = unmasked
inline constexpr const TCHAR* HasEmissive = TEXT("HasEmissive");     // static switch
inline constexpr const TCHAR* UVScaleOffset = TEXT("UVScaleOffset"); // (su, sv, ou, ov)
inline constexpr const TCHAR* UVPan = TEXT("UVPan");                 // (pan u, pan v) per second
inline constexpr const TCHAR* Flipbook = TEXT("Flipbook");           // (columns, rows, frames, fps); frames 1: still
inline constexpr const TCHAR* Roughness = TEXT("Roughness");
inline constexpr const TCHAR* Specular = TEXT("Specular");
} // namespace L2MasterParams

/** Finds, creates or rebuilds M_L2_<Kind> in `Folder`. A master whose stored L2.MasterVersion differs
 *  from `Version` gets its graph rebuilt in place (same asset, so instances keep their parent). */
class L2IMPORTASSETS_API FL2MasterMaterials
{
public:
	/** Bump when a graph changes. */
	static constexpr int32 Version = 3; // 2: UV masks read the RGBA pin (offset and pan were lost); 3: flipbook

	explicit FL2MasterMaterials(FString InFolder);

	/** nullptr with `OutError` set when the master can't be made. */
	UMaterial* Get(EL2MaterialKind Kind, FString& OutError, bool bWind = false);

	/** The packages of the masters made or rebuilt since the last call: the caller saves them before
	 *  anything that uses them, so a crash never leaves instances pointing at an unsaved master. */
	TArray<UPackage*> TakeChanged();

private:
	FString Folder;
	TMap<FString, TStrongObjectPtr<UMaterial>> Cache;
	TArray<UPackage*> Changed;
};
