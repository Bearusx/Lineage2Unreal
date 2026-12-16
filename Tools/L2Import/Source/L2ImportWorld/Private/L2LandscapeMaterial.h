// M_L2_Landscape: every layer of the world Landscape blended by its weights, each texture mapped the
// way L2 maps it on its own tile, and holes cut per quad by the hole mask. It also renders the ground's
// colour into RVT_L2_Landscape (holes included), which M_L2_TerrainPatch reads back on the patches.
#pragma once

#include "CoreMinimal.h"
#include "L2LandscapeRegion.h"

class ALandscape;
class UMaterial;
class UTexture2D;
class ULandscapeLayerInfoObject;
class URuntimeVirtualTexture;

namespace L2LandscapeMaterial
{
/** Bump when the graph changes. */
inline constexpr int32 Version = 2;

/** L2 units per map tile: 256 quads of 128 (a layer's UVs restart on every tile). */
inline constexpr double TileUnits = 256.0 * 128.0;

/** UV per L2 unit along x and y (L2MapConv terrain_mapping, from l2mapper UTerrainSector::Init):
 *  2 * layer Scale / (128 * 128 * UScale). */
FVector2D UvPerUnit(const FL2RegionLayer& Layer);

/** Finds or creates `Folder`/Layers/LI_<layer>, and records its texture and UV scale on it. */
ULandscapeLayerInfoObject* LayerInfo(const FString& Folder, const FL2RegionLayer& Layer, UTexture2D* Texture);

/** Rebuilds `Folder`/M_L2_Landscape over every target layer of `Landscape` when they differ from the
 *  ones it was built over, and assigns it. `CmPerUnit` and the Landscape's frame place L2's tiles.
 *  nullptr with `OutError` set when a node can't be connected. */
UMaterial* Update(ALandscape* Landscape, const FString& Folder, UTexture2D* HoleMask, double CmPerUnit, FString& OutError);

/** Finds or creates `Folder`/RVT_L2_Landscape: base colour, roughness and specular of the ground,
 *  adaptive, 2^18 texels across the world (about 9 cm each over L2World). */
URuntimeVirtualTexture* VirtualTexture(const FString& Folder);

/** Finds or (re)builds `Folder`/M_L2_TerrainPatch: the ground's colour read back from `Texture`. */
UMaterial* PatchMaterial(const FString& Folder, URuntimeVirtualTexture* Texture, FString& OutError);
} // namespace L2LandscapeMaterial
