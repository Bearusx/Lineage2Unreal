// One private texture copy: PNG (from S2) → UTexture2D.
#pragma once

#include "CoreMinimal.h"

struct FL2ObjectTexture;
class UTexture2D;

namespace L2Texture
{
/** Creates `Name` in `Package` or updates the texture already there (same object). The pixels are
 *  replaced only when the PNG's SHA-1 differs from the one stored at the last import. Always sRGB:
 *  S3's linear textures are used for alpha only (opacity, emissive masks), and sRGB never touches
 *  alpha, so every sampler can be a Color sampler. BC1 without alpha, BC3 with; clamp from the manifest.
 *  Returns nullptr with `OutError` set when the PNG can't be read. */
L2IMPORTASSETS_API UTexture2D* Import(UPackage* Package, FName Name, const FString& PngPath, const FL2ObjectTexture& Spec,
                                      FString& OutError);
} // namespace L2Texture
