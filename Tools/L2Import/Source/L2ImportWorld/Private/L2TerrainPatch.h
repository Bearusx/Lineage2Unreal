// A tile's turned-quad patch: the quads L2 splits along the other diagonal than the Landscape, drawn
// more than L2Landscape::PatchToleranceCm off by it, become Landscape holes filled by one static mesh of
// L2's own triangles (docs/WORLD_LAYOUT.md §5). It takes the Landscape's colour from its runtime
// virtual texture (M_L2_TerrainPatch), so it matches the ground around it.
#pragma once

#include "CoreMinimal.h"

class ALandscape;
class UMaterialInterface;
struct FL2LandscapeRegion;

namespace L2TerrainPatch
{
/** Tag of a tile's patch actor ("L2.TerrainPatch:17_25"). */
inline constexpr const TCHAR* Tag = TEXT("L2.TerrainPatch:");

/** Builds `Folder`/Patches/SM_TerrainPatch_<tile> over `Quads` (local quads inside the region) from the
 *  region's `Heights`, and places it as L2_<tile>_TerrainPatch (collision on, Outliner folder
 *  Tiles/<tile>/Terrain); replaces both on a rewrite. With no quads the tile's patch actor is removed.
 *  False with `OutError` set when the mesh does not build. */
bool Update(ALandscape* Landscape, const FL2LandscapeRegion& Region, const TArray<uint16>& Heights,
            const TArray<FIntPoint>& Quads, const FString& Folder, UMaterialInterface* Material, FString& OutError);
} // namespace L2TerrainPatch
