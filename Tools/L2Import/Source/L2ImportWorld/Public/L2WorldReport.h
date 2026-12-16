// What a world run did and measured, per tile (schema: pipeline/schemas/ue-world-report.schema.json).
// UE measures; the pipeline's verify_world stage judges the measurements against its tolerances.
#pragma once

#include "CoreMinimal.h"

/** What importing a tile did. */
struct FL2TileImport
{
	int32 Placed = 0;
	int32 Removed = 0;
	TArray<FString> Skipped; // "<actor>: <reason>"
	bool bBsp = false; // the BSP is imported and placed (false also when the tile has none)
	int32 ComponentsAdded = 0;
	int32 Holes = 0;
	int32 Patched = 0;
	TArray<FString> LayersAdded;
	int32 Lights = 0; // lights spawned, firelights included
	int32 Fires = 0;  // firelights spawned
	int32 Replaced = 0; // placements left to their effect
	int32 Effects = 0;  // Niagara actors spawned
};

/** What the tile looks like in UE, against its normalized data. */
struct FL2TileCheck
{
	int32 Placeable = 0; // placements PlaceTile would spawn: mesh imported, scale not 0
	int32 ActorsFound = 0; // of those, actors found under their names
	TArray<FString> MissingActors; // the first few not found
	double TransformMaxCm = 0.0; // worst location difference
	double TransformMaxDeg = 0.0; // worst rotation difference
	double ScaleMax = 0.0; // worst scale difference
	int32 GroundSamples = 0; // every 8th vertex and quad centre on drawn quads
	int32 GroundMisses = 0; // samples that hit no ground
	double GroundMaxCm = 0.0; // worst |UE - L2| height
	int32 PatchSamples = 0; // every patched quad's centre
	double PatchMaxCm = 0.0;
	int32 HoleSamples = 0; // every L2 hole quad's centre
	int32 HolesClosed = 0; // of those, where the Landscape still collides
	int32 Lights = 0;      // lights in the tile.json
	int32 LightsFound = 0; // of those, lights found under their names
	int32 Effects = 0;      // effects in the tile.json
	int32 EffectsFound = 0; // of those, Niagara actors found under their names, where they belong
};

struct FL2TileResult
{
	FString Tile;
	TArray<FString> Errors; // non-empty = the tile failed
	TArray<FString> Warnings;
	TOptional<FL2TileImport> Import;
	TOptional<FL2TileCheck> Check;

	bool Ok() const { return Errors.IsEmpty(); }
};

struct L2IMPORTWORLD_API FL2WorldReport
{
	FString Map;
	FString Mode; // "import" or "check"
	TArray<FL2TileResult> Tiles;
	TArray<FString> Saved; // packages written by this run
	double Seconds = 0.0;
	int64 PeakMemoryMiB = 0;
	TOptional<FIntPoint> Daylight; // (rig actors made, stray lighting actors removed); unset: not updated

	int32 FailedCount() const;
	FString ToJson() const;
	/** Writes `<Path>.part`, then moves it over `Path`. */
	bool WriteAtomic(const FString& Path, FString& Error) const;
};
