// One world run (the L2ImportWorld commandlet): tiles imported into the L2World map, or only checked,
// with a report (L2WorldReport.h).
#pragma once

#include "CoreMinimal.h"
#include "L2WorldReport.h"
#include "Templates/ValueOrError.h"

class FL2ObjectImporter;
class UPackage;
class UWorld;

struct FL2WorldOptions
{
	FString Workspace; // absolute
	FString Map = TEXT("/Game/L2/Maps/L2World");
	TArray<FString> Tiles; // XX_YY, in order
	bool bCheckOnly = false; // -check: measure the map as it is, import nothing, save nothing
	FString Area; // -area=<name, underscores for spaces>: the batch's load area (a location volume) to make or update; empty: none
	TArray<FString> AreaTiles; // -area-tiles: every tile of that batch, imported in this run or before
	FString ContentRoot = TEXT("/Game");
	FString LandscapeFolder = TEXT("/Game/L2/World/Landscape"); // M_L2_Landscape, layers, hole mask, RVT, patches
	FString MastersFolder = TEXT("/Game/L2/Materials/Masters");
	FString FxFolder = TEXT("/Game/L2/FX"); // particle materials, and per effect its system, textures and MIs
};

struct FL2WorldArgs
{
	FL2WorldOptions Options;
	FString ReportPath; // absolute
};

namespace L2WorldRun
{
/** Ground samples fall on every SampleStep-th region vertex and quad centre. */
inline constexpr int32 SampleStep = 8;

/** `-workspace=<abs> -map=<package> -tile=<XX_YY>[,<XX_YY>...] -report=<abs> [-check]
 *  [-area=<name> -area-tiles=<XX_YY>[,...]]`. */
L2IMPORTWORLD_API TValueOrError<FL2WorldArgs, FString> ParseArgs(const FString& Params);

/** Imports one tile into `World`: its Landscape region (with its patch), then its actors. */
L2IMPORTWORLD_API FL2TileResult ImportTile(UWorld* World, const FL2WorldOptions& Options, const FString& Tile,
                                           FL2ObjectImporter& Importer, TArray<UPackage*>& OutPackages);

/** Measures one tile in `World` against its normalized data; errors (unreadable data, no Landscape)
 *  go to `Result.Errors`, the measurements to `Result.Check`. */
L2IMPORTWORLD_API void CheckTile(UWorld* World, const FL2WorldOptions& Options, FL2TileResult& Result);

/** Makes or remakes the location volume labelled `Name` (tagged L2.Area:<Name>) to cover `Tiles`:
 *  each one's region, a quarter tile beyond, and its placements. Right-click it, Load, to see the
 *  batch in the editor. False with `OutError` when a tile's files are unreadable. */
L2IMPORTWORLD_API bool UpdateArea(UWorld* World, const FL2WorldOptions& Options, const FString& Name,
                                  const TArray<FString>& Tiles, FString& OutError);

/** The commandlet's run: opens the map (creating it, World Partition, when absent), loads each tile's
 *  area, imports and checks the tiles, and saves what changed when every tile imported. Errors only
 *  for the run as a whole (the map can't be opened or created). */
L2IMPORTWORLD_API TValueOrError<FL2WorldReport, FString> Run(const FL2WorldOptions& Options);
} // namespace L2WorldRun
