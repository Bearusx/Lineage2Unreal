// The one Landscape of L2World and how a tile's region gets into it (docs/WORLD_LAYOUT.md §5).
// A region (S4w landscape_build) carries heights, holes and layer weights for one map tile; writing it
// touches only that tile's vertices, so tiles can be imported in any order and again.
#pragma once

#include "CoreMinimal.h"
#include "L2LandscapeRegion.h"
#include "Templates/ValueOrError.h"

class ALandscape;
class UTexture2D;
class UWorld;

namespace L2WorldLandscape
{
/** Actor tag of the world Landscape. */
inline constexpr const TCHAR* Tag = TEXT("L2World.Landscape");
/** Tag of the volume the Landscape renders its runtime virtual texture in (read by the terrain patches). */
inline constexpr const TCHAR* VirtualTextureTag = TEXT("L2World.LandscapeRVT");

struct FRegionResult
{
	int32 ComponentsAdded = 0;
	int32 Holes = 0;
	int32 Patched = 0; // turned quads over the tolerance: holes, drawn by the tile's patch mesh
	TArray<FString> LayersAdded; // new on the Landscape
	TArray<FString> Warnings;
};

/** The Landscape tagged `Tag` in `World`, or a new one at `Layout`: one component (the world corner),
 *  all holes, the hole mask `Folder`/T_L2_LandscapeHoles and M_L2_Landscape (`CmPerUnit` places L2's
 *  tiles in it). Components are added as regions need them. nullptr with `OutError` set when the
 *  Landscape there has another frame. */
L2IMPORTWORLD_API ALandscape* FindOrCreate(UWorld* World, const FL2LandscapeLayout& Layout, double CmPerUnit,
                                           const FString& Folder, FString& OutError);

/** Writes `Region` (its grids in `RegionDir`, its textures under `Workspace`) into `Landscape`:
 *  heights and layer weights over its vertices, holes over its quads (collision through the visibility
 *  layer, drawing through the hole mask), new components all holes beyond it. Layer infos go to
 *  `Folder`/Layers/LI_<layer>, textures to `Folder`/Textures, and M_L2_Landscape (`Folder`) is rebuilt
 *  when the Landscape's layers change. Nothing is saved. */
L2IMPORTWORLD_API TValueOrError<FRegionResult, FString> WriteRegion(ALandscape* Landscape, const FL2LandscapeRegion& Region,
                                                                    const FString& RegionDir, const FString& Workspace,
                                                                    const FString& Folder);

/** One G8 texel per local quad, 255 = hole; nullptr before FindOrCreate made it. */
L2IMPORTWORLD_API /** The region's turned quads the Landscape draws more than L2Landscape::PatchToleranceCm off, leaving
 *  out holes (`IsHole` takes a region-relative quad): the quads a tile's patch draws. */
L2IMPORTWORLD_API TValueOrError<TArray<FIntPoint>, FString> PatchQuads(const FL2LandscapeRegion& Region, const FString& RegionDir,
                                                                       TFunctionRef<bool(FIntPoint)> IsHole);

UTexture2D* HoleMask(const FString& Folder);
} // namespace L2WorldLandscape
