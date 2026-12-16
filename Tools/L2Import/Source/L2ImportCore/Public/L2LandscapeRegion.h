// One tile's region of the world Landscape: 20_normalized/World/Landscape/<XX_YY>/region.json
// (schemas/landscape-region.schema.json v1, written by S4w landscape_build). The grids beside it are
// row-major with rows along the Landscape's local j: vertex (i, j) is sample
// (j - FirstVertex.Y) * Vertices.X + (i - FirstVertex.X); holes.u8 is one byte per region quad, same order.
#pragma once

#include "CoreMinimal.h"
#include "Templates/ValueOrError.h"

/** The one world Landscape every region belongs to (docs/WORLD_LAYOUT.md §5). */
struct FL2LandscapeLayout
{
	FVector LocationCm = FVector::ZeroVector;
	FRotator Rotation = FRotator::ZeroRotator;
	FVector Scale = FVector::OneVector;
	FIntPoint Quads = FIntPoint::ZeroValue; // local quads along i (world +Y) and j (world -X)
	int32 ComponentQuads = 0;               // one section per component

	bool operator==(const FL2LandscapeLayout& Other) const = default;
	L2IMPORTCORE_API FString Describe() const;
};

/** A world-wide layer: one texture drawn with one mapping (UE2 TerrainLayer values). */
struct FL2RegionLayer
{
	FString Name;       // A-Z a-z 0-9 _: names the layer info and the material's layer
	FString Texture;    // UE2 package.name
	FString TexturePng; // workspace-relative
	double UScale = 1.0, VScale = 1.0, UPan = 0.0, VPan = 0.0, TextureRotation = 0.0;
	int32 TextureMapAxis = 0; // 0 XY, 1 XZ, 2 YZ
	FVector LayerScale = FVector::OneVector;
	FString Weights; // relative to the region's folder: one byte per region vertex
};

struct FL2LandscapeRegion
{
	FString Tile;
	double ScaleCmPerUnit = 0.0;
	FL2LandscapeLayout Landscape;
	FIntPoint FirstVertex = FIntPoint::ZeroValue; // local (i, j) of the first sample
	FIntPoint Vertices = FIntPoint::ZeroValue;
	FString Heights; // relative to the region's folder: uint16 little-endian Landscape values
	FString Holes;   // one byte per region quad, 1 = hole
	FString Turned; // relative to the region's folder: turned.json (LoadTurnedQuads)
	double HeightRoundingCm = 0.0;
	double WeightLossMean = 0.0, WeightLossMax = 0.0;
	TArray<FL2RegionLayer> Layers;
	TArray<FString> SkippedLayers;
	int32 TurnedQuads = 0, TurnedOverTolerance = 0;

	FIntPoint RegionQuads() const { return Vertices - FIntPoint(1, 1); }
};

/** Parses and checks a region: every field, its types, and that the region fits in its Landscape.
 *  The error names the JSON path ("vertices: must be >= 2"). */
L2IMPORTCORE_API TValueOrError<FL2LandscapeRegion, FString> ParseLandscapeRegion(const FString& Json);

/** Reads `Path` and parses it; the error starts with the path. */
L2IMPORTCORE_API TValueOrError<FL2LandscapeRegion, FString> LoadLandscapeRegion(const FString& Path);

/** A quad L2 splits along the other diagonal than the Landscape (turned.json, written by S4w). */
struct FL2TurnedQuad
{
	FIntPoint Quad = FIntPoint::ZeroValue; // the Landscape's local quad (its lowest i, j corner)
	double DifferenceCm = 0.0; // centre height of L2's split minus the Landscape's, absolute
};

namespace L2Landscape
{
/** Turned quads further off than this get an exact patch (pipeline: landscape_grid.TOLERANCE_CM, half
 *  of aCis geodata's 8-unit height step at 4 cm per unit). */
inline constexpr double PatchToleranceCm = 16.0;
} // namespace L2Landscape

/** Reads a turned.json and checks it belongs to `Tile` and its quads lie inside `Region`. */
L2IMPORTCORE_API TValueOrError<TArray<FL2TurnedQuad>, FString> ParseTurnedQuads(const FString& Json,
                                                                                const FL2LandscapeRegion& Region);

/** Reads `Path` and parses it; the error starts with the path. */
L2IMPORTCORE_API TValueOrError<TArray<FL2TurnedQuad>, FString> LoadTurnedQuads(const FString& Path,
                                                                               const FL2LandscapeRegion& Region);
