// A tile's actors in L2World: one StaticMeshActor per placement and one for the tile's BSP
// (docs/WORLD_LAYOUT.md §3). Re-placing a tile replaces its actors under the same names.
#pragma once

#include "CoreMinimal.h"
#include "L2ImportReport.h"

class AActor;
class FL2ObjectImporter;
class UPackage;
class UWorld;
struct FL2Placement;
struct FL2TileManifest;

struct FL2TileActorsResult
{
	int32 Placed = 0; // placements spawned
	int32 Removed = 0; // actors of the tile from an earlier import, BSP included
	int32 Replaced = 0; // placements left to their effect (flame cards), neither spawned nor skipped
	TArray<FString> Skipped; // "<actor>: <reason>", one per placement not spawned
	TOptional<FL2ObjectResult> Bsp; // the BSP object's import; its actor exists only when Ok()
};

namespace L2WorldActors
{
/** Actor tags: the tile ("L2.Tile:17_25") and the L2 actor it came from ("L2.Source:17_25_Classic.StaticMeshActor555"). */
inline constexpr const TCHAR* TileTag = TEXT("L2.Tile:");
inline constexpr const TCHAR* SourceTag = TEXT("L2.Source:");

/** Removes the tile's earlier actors, then spawns its placements (meshes must be imported already,
 *  under `ContentRoot`: "/Game" in production) and imports and places its BSP with `Importer`. A
 *  placement whose mesh is missing, or that cannot be drawn, is skipped and reported; the rest of the
 *  tile still goes in. Packages the BSP import touched go to `OutPackages`. */
L2IMPORTWORLD_API FL2TileActorsResult PlaceTile(UWorld* World, const FL2TileManifest& Tile, FL2ObjectImporter& Importer,
                                                const FString& ContentRoot, TArray<UPackage*>& OutPackages);

/** "L2_<tile>_<actor>": a placement's actor name and label. */
L2IMPORTWORLD_API FString ActorName(const FString& Tile, const FString& Actor);

/** Why PlaceTile would not spawn `P` (empty: it does): its effect replaces it, its mesh is not under
 *  `ContentRoot`, or its scale is 0. */
L2IMPORTWORLD_API FString WhyNotPlaceable(const FL2Placement& P, const FString& ContentRoot);

/** The tile's actors in `World`, found by their tile tag. */
L2IMPORTWORLD_API TArray<AActor*> TileActors(UWorld* World, const FString& Tile);
} // namespace L2WorldActors
