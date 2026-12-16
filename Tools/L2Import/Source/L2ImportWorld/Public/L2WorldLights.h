// A tile's lights in L2World (docs/WORLD_LAYOUT.md §6): one movable PointLight or SpotLight per
// tile.json light (map lights and the firelights normalize_world adds at flames), tagged with the tile
// like its placements, so re-placing the tile replaces them. Flicker and pulse are light functions.
#pragma once

#include "CoreMinimal.h"

class UMaterial;
class UWorld;
enum class EL2LightEffect : uint8;
struct FL2TileManifest;

struct FL2TileLightsResult
{
	int32 Placed = 0; // lights spawned
	int32 Fires = 0;  // of those, firelights (no map light near a flame)
	TArray<FString> Errors;
};

namespace L2WorldLights
{
/** Bump when a light function's graph changes. */
inline constexpr int32 Version = 1;

/** `Folder`/M_L2_LightFlicker or M_L2_LightPulse, built when missing or of another Version; nullptr
 *  for a steady light, or with `OutError` set when the graph fails. */
L2IMPORTWORLD_API UMaterial* LightFunction(const FString& Folder, EL2LightEffect Effect, FString& OutError);

/** Spawns the tile's lights, named and labelled like placements ("L2_<tile>_<actor>"). Call after
 *  PlaceTile, which removes the tile's earlier actors, lights included. */
L2IMPORTWORLD_API FL2TileLightsResult PlaceLights(UWorld* World, const FL2TileManifest& Tile, const FString& FunctionsFolder);
} // namespace L2WorldLights
