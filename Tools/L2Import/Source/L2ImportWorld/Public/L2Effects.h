// A tile's particle effects in L2World (docs/WORLD_LAYOUT.md §7): each effect.json becomes one
// lightweight (stateless) Niagara system, NS_<name>, with its textures and material instances beside
// it under <FX folder>/<name>; each tile effect is an ANiagaraActor running it, named, labelled and
// tagged like a placement, so re-placing the tile replaces it.
#pragma once

#include "CoreMinimal.h"

class UNiagaraSystem;
class UWorld;
struct FL2TileManifest;

struct FL2TileEffectsResult
{
	int32 Placed = 0;  // Niagara actors spawned
	int32 Systems = 0; // distinct systems they run
	TArray<FString> Errors; // "<actor>: <why>", one per effect not placed
};

namespace L2Effects
{
L2IMPORTWORLD_API bool RefreshFlames(const FString& Folder);
/** Bump when what BuildSystem makes of an effect.json changes: every system is rebuilt. */
inline constexpr int32 Version = 4; // 2: frame ranges and warmup; 3: textures in the key, loop speed, bounds peaks

/** The particle materials' texture parameter. */
inline constexpr const TCHAR* TextureParam = TEXT("Tex");

/** NS_<name> under `FxFolder`/<name>, built from `Workspace`/`EffectJsonRel`, or the one there when it
 *  was built from the same file by the same Version. nullptr with `OutError` set when the effect.json
 *  or a texture can't be read, or the system doesn't compile. */
L2IMPORTWORLD_API UNiagaraSystem* BuildSystem(const FString& Workspace, const FString& EffectJsonRel, const FString& FxFolder,
                                              FString& OutError);

/** Spawns the tile's effects. Call after PlaceTile, which removes the tile's earlier actors, these included. */
L2IMPORTWORLD_API FL2TileEffectsResult PlaceEffects(UWorld* World, const FL2TileManifest& Tile, const FString& Workspace,
                                                    const FString& FxFolder);
} // namespace L2Effects
