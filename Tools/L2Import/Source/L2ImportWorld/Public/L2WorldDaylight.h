// The map's daylight (docs/WORLD_LAYOUT.md §6): one sun, sky atmosphere, real-time sky light,
// volumetric clouds, height fog from the L2 land zone, and an unbound post-process volume that turns
// Lumen on. L2's own sky is a sky-box zone left out of the BSP (Phase 3C Task 1); this replaces it.
#pragma once

#include "CoreMinimal.h"

class UWorld;
struct FL2TileManifest;

struct FL2Daylight
{
	FRotator SunRotation = FRotator(-50.0, 0.0, 0.0); // the sun shines along its X
	FLinearColor SunColor = FLinearColor::White;
	TOptional<FLinearColor> FogColor; // unset: UE's default inscattering colour
	float FogStartCm = 0.f;
	float FogDensity = 0.02f; // UExponentialHeightFogComponent::FogDensity (extinction per cm × 1000)
};

struct FL2DaylightResult
{
	int32 Made = 0;    // rig actors spawned (6 the first time, then 0)
	int32 Removed = 0; // untagged suns, skies and fogs (the editor's default lighting), removed
};

namespace L2WorldDaylight
{
inline constexpr const TCHAR* Tag = TEXT("L2World.Daylight");
inline constexpr const TCHAR* Folder = TEXT("Lighting");
inline constexpr float SunLux = 10.f; // UE's default sun with auto exposure (L2's brightness is not lux)

/** The rig for a batch: the sun most of the tiles share (ties: the first), and the first land fog
 *  that has a colour (else the first fog). L2 fog is linear from start to end; the height fog gets the
 *  density that makes it 95% opaque at the end (opacity = 1 − exp(−density/1000 × distance)). */
L2IMPORTWORLD_API FL2Daylight FromTiles(const TArray<FL2TileManifest>& Tiles);

/** FromTiles over every `<Dir>/<XX_YY>/tile.json` (20_normalized/World/Tiles: every normalized tile,
 *  so a run that re-imports a few tiles keeps the batch's rig). Unset, with `OutError`, when one
 *  can't be read. */
L2IMPORTWORLD_API TOptional<FL2Daylight> FromTileDir(const FString& Dir, FString& OutError);

/** Finds the rig's actors by `Tag` (or spawns them, never spatially loaded: World Partition loads only
 *  the imported tiles' boxes) and sets them from `Daylight`; removes untagged
 *  directional lights, sky lights, sky atmospheres, clouds and height fogs, which would double it. */
L2IMPORTWORLD_API FL2DaylightResult Update(UWorld* World, const FL2Daylight& Daylight);
} // namespace L2WorldDaylight
