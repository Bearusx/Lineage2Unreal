#include "L2WorldRun.h"

#include "Algo/AnyOf.h"
#include "ActorFactories/ActorFactory.h"
#include "AssetCompilingManager.h"
#include "Builders/CubeBuilder.h"
#include "LocationVolume.h"
#include "WorldPartition/WorldPartitionMiniMapVolume.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Editor.h"
#include "FileHelpers.h"
#include "L2Effects.h"
#include "L2LandscapeRegion.h"
#include "L2MasterMaterials.h"
#include "L2ObjectImporter.h"
#include "L2TerrainPatch.h"
#include "L2TileManifest.h"
#include "L2WorldActors.h"
#include "L2WorldDaylight.h"
#include "L2WorldLights.h"
#include "Engine/Light.h"
#include "L2WorldLandscape.h"
#include "Landscape.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "NiagaraActor.h"
#include "UObject/Package.h"
#include "WorldPartition/WorldPartition.h"
#include "WorldPartition/WorldPartitionEditorLoaderAdapter.h"

namespace
{
constexpr int32 MaxListed = 10; // missing actors named in the report
constexpr const TCHAR* AreaTag = TEXT("L2.Area:");

FString TileJson(const FL2WorldOptions& O, const FString& Tile)
{
	return O.Workspace / TEXT("20_normalized/World/Tiles") / Tile / TEXT("tile.json");
}

FString RegionDir(const FL2WorldOptions& O, const FString& Tile)
{
	return O.Workspace / TEXT("20_normalized/World/Landscape") / Tile;
}

/** The tile's manifest and region, both for `Tile`; errors go to `Result`. */
bool LoadTile(const FL2WorldOptions& O, FL2TileResult& Result, FL2TileManifest& OutTile, FL2LandscapeRegion& OutRegion)
{
	auto Tile = LoadTileManifest(TileJson(O, Result.Tile));
	auto Region = LoadLandscapeRegion(RegionDir(O, Result.Tile) / TEXT("region.json"));
	if (Tile.HasError() || Region.HasError())
	{
		Result.Errors.Add(Tile.HasError() ? Tile.GetError() : Region.GetError());
		return false;
	}
	if (Tile.GetValue().Tile != Result.Tile || Region.GetValue().Tile != Result.Tile)
	{
		Result.Errors.Add(FString::Printf(TEXT("the tile's files name %s and %s"), *Tile.GetValue().Tile, *Region.GetValue().Tile));
		return false;
	}
	OutTile = Tile.StealValue();
	OutRegion = Region.StealValue();
	return true;
}

ALandscape* FindLandscape(UWorld* World)
{
	for (TActorIterator<ALandscape> It(World); It; ++It)
	{
		if (It->Tags.Contains(L2WorldLandscape::Tag))
		{
			return *It;
		}
	}
	return nullptr;
}

/** World Z of Landscape height `H` at local (i, j). */
FVector Ground(const ALandscape* Landscape, double I, double J, double H)
{
	return Landscape->GetActorTransform().TransformPosition(FVector(I, J, (H - 32768.0) / 128.0));
}

/** Traces down through `At` against the ground only: tile actors (meshes, BSP) are left out. */
class FGroundTrace
{
public:
	FGroundTrace(UWorld* InWorld) : World(InWorld), Params(SCENE_QUERY_STAT(L2Check), true)
	{
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			if (Algo::AnyOf(It->Tags, [](FName Tag) { return Tag.ToString().StartsWith(L2WorldActors::TileTag); }))
			{
				Params.AddIgnoredActor(*It);
			}
		}
	}

	/** The hit, if the ground (Landscape or a terrain patch) is under `At`. */
	TOptional<FHitResult> Down(const FVector& At) const
	{
		FHitResult Hit;
		if (!World->LineTraceSingleByObjectType(Hit, FVector(At.X, At.Y, At.Z + 1.0e6), FVector(At.X, At.Y, At.Z - 1.0e6),
		                                        FCollisionObjectQueryParams(ECC_WorldStatic), Params))
		{
			return {};
		}
		return Hit;
	}

private:
	UWorld* World;
	FCollisionQueryParams Params;
};

/** The region's grids for checking: heights per vertex, holes per quad (1 = hole). */
bool ReadGrids(const FL2LandscapeRegion& Region, const FString& Dir, TArray<uint16>& OutHeights, TArray<uint8>& OutHoles,
               FString& OutError)
{
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *(Dir / Region.Heights)) || !FFileHelper::LoadFileToArray(OutHoles, *(Dir / Region.Holes)) ||
	    Bytes.Num() != 2 * Region.Vertices.X * Region.Vertices.Y ||
	    OutHoles.Num() != Region.RegionQuads().X * Region.RegionQuads().Y)
	{
		OutError = FString::Printf(TEXT("%s: heights or holes unreadable or the wrong size"), *Dir);
		return false;
	}
	OutHeights.SetNumUninitialized(Bytes.Num() / 2);
	for (int32 K = 0; K < OutHeights.Num(); ++K)
	{
		OutHeights[K] = static_cast<uint16>(Bytes[2 * K] | (Bytes[2 * K + 1] << 8));
	}
	return true;
}

void CheckActors(UWorld* World, const FL2WorldOptions& O, const FL2TileManifest& Tile, FL2TileCheck& C)
{
	for (const FL2Placement& P : Tile.Placements)
	{
		if (!L2WorldActors::WhyNotPlaceable(P, O.ContentRoot).IsEmpty())
		{
			continue;
		}
		++C.Placeable;
		const FString Name = L2WorldActors::ActorName(Tile.Tile, P.Actor);
		const AActor* Actor = FindObject<AActor>(World->PersistentLevel, *Name);
		if (!IsValid(Actor))
		{
			if (C.MissingActors.Num() < MaxListed)
			{
				C.MissingActors.Add(Name);
			}
			continue;
		}
		++C.ActorsFound;
		const FTransform T = Actor->GetActorTransform();
		C.TransformMaxCm = FMath::Max(C.TransformMaxCm, FVector::Dist(T.GetLocation(), P.LocationCm));
		C.TransformMaxDeg = FMath::Max(C.TransformMaxDeg, FMath::RadiansToDegrees(T.GetRotation().AngularDistance(P.Rotation.Quaternion())));
		C.ScaleMax = FMath::Max(C.ScaleMax, (T.GetScale3D() - P.Scale).GetAbsMax());
	}
	for (const FL2TileLight& L : Tile.Lights)
	{
		++C.Lights;
		const ALight* Light = FindObject<ALight>(World->PersistentLevel, *L2WorldActors::ActorName(Tile.Tile, L.Actor));
		C.LightsFound += IsValid(Light) && Light->GetActorLocation().Equals(L.LocationCm, 1.0) ? 1 : 0;
	}
	for (const FL2TileEffect& E : Tile.Effects)
	{
		++C.Effects;
		const ANiagaraActor* Actor = FindObject<ANiagaraActor>(World->PersistentLevel, *L2WorldActors::ActorName(Tile.Tile, E.Actor));
		C.EffectsFound += IsValid(Actor) && Actor->GetActorLocation().Equals(E.LocationCm, 1.0) ? 1 : 0;
	}
}

/** Ground heights against L2's at every SampleStep-th interior vertex and drawn quad centre, every
 *  patched quad's centre, and every L2 hole. A quad's L2 centre lies on L2's diagonal for it: local
 *  (i + 1, j)-(i, j + 1) for a turned quad, (i, j)-(i + 1, j + 1) for the rest. */
bool CheckGround(UWorld* World, const FL2WorldOptions& O, const FL2LandscapeRegion& Region, const ALandscape* Landscape,
                 FL2TileCheck& C, FString& OutError)
{
	const FString Dir = RegionDir(O, Region.Tile);
	TArray<uint16> Heights;
	TArray<uint8> Holes;
	if (!ReadGrids(Region, Dir, Heights, Holes, OutError))
	{
		return false;
	}
	const FIntPoint Q = Region.RegionQuads();
	const auto IsHole = [&](FIntPoint In) { return Holes[In.Y * Q.X + In.X] != 0; };
	auto Turned = LoadTurnedQuads(Dir / Region.Turned, Region);
	auto Patched = L2WorldLandscape::PatchQuads(Region, Dir, IsHole);
	if (Turned.HasError() || Patched.HasError())
	{
		OutError = Turned.HasError() ? Turned.GetError() : Patched.GetError();
		return false;
	}
	TSet<FIntPoint> TurnedSet, PatchedSet(Patched.GetValue());
	for (const FL2TurnedQuad& T : Turned.GetValue())
	{
		TurnedSet.Add(T.Quad - Region.FirstVertex);
	}
	const auto H = [&](int32 X, int32 Y) { return static_cast<double>(Heights[Y * Region.Vertices.X + X]); };
	const auto Centre = [&](FIntPoint In)
	{
		const double Mid = TurnedSet.Contains(In) ? (H(In.X + 1, In.Y) + H(In.X, In.Y + 1)) / 2.0
		                                          : (H(In.X, In.Y) + H(In.X + 1, In.Y + 1)) / 2.0;
		const FIntPoint V = Region.FirstVertex + In;
		return Ground(Landscape, V.X + 0.5, V.Y + 0.5, Mid);
	};
	const FGroundTrace Trace(World);
	const auto Sample = [&](const FVector& Expected, int32& Samples, double& Max)
	{
		++Samples;
		const TOptional<FHitResult> Hit = Trace.Down(Expected);
		if (!Hit)
		{
			++C.GroundMisses;
			return;
		}
		Max = FMath::Max(Max, FMath::Abs(Hit->ImpactPoint.Z - Expected.Z));
	};
	for (int32 Y = L2WorldRun::SampleStep; Y < Region.Vertices.Y - 1; Y += L2WorldRun::SampleStep)
	{
		for (int32 X = L2WorldRun::SampleStep; X < Region.Vertices.X - 1; X += L2WorldRun::SampleStep)
		{
			const bool bNextToHole = IsHole({X - 1, Y - 1}) || IsHole({X, Y - 1}) || IsHole({X - 1, Y}) || IsHole({X, Y});
			if (!bNextToHole)
			{
				const FIntPoint V = Region.FirstVertex + FIntPoint(X, Y);
				Sample(Ground(Landscape, V.X, V.Y, H(X, Y)), C.GroundSamples, C.GroundMaxCm);
			}
		}
	}
	for (int32 Y = 0; Y < Q.Y; ++Y)
	{
		for (int32 X = 0; X < Q.X; ++X)
		{
			const FIntPoint In(X, Y);
			if (IsHole(In))
			{
				++C.HoleSamples;
				const TOptional<FHitResult> Hit = Trace.Down(Centre(In));
				C.HolesClosed += Hit && Cast<ALandscapeProxy>(Hit->GetActor()) ? 1 : 0;
			}
			else if (PatchedSet.Contains(Region.FirstVertex + In))
			{
				Sample(Centre(In), C.PatchSamples, C.PatchMaxCm);
			}
			else if (X % L2WorldRun::SampleStep == 0 && Y % L2WorldRun::SampleStep == 0)
			{
				Sample(Centre(In), C.GroundSamples, C.GroundMaxCm);
			}
		}
	}
	return true;
}

/** The map, loaded as the editor world; created first (World Partition) when `bCreate` and absent. */
UWorld* OpenMap(const FString& Map, bool bCreate, FString& OutError)
{
	if (!FPackageName::DoesPackageExist(Map))
	{
		if (!bCreate)
		{
			OutError = FString::Printf(TEXT("%s: no such map"), *Map);
			return nullptr;
		}
		// The editor's own new map: it becomes the editor world (initialized once, World Partition on),
		// so it is used as it is; a separately created world reloaded under the same name is not.
		UWorld* Created = GEditor->NewMap(/*bIsPartitionedWorld=*/true);
		if (Created == nullptr || !UEditorLoadingAndSavingUtils::SaveMap(Created, Map))
		{
			OutError = FString::Printf(TEXT("%s: cannot create the new map"), *Map);
			return nullptr;
		}
		return Created;
	}
	UWorld* World = UEditorLoadingAndSavingUtils::LoadMap(Map);
	if (World == nullptr)
	{
		OutError = FString::Printf(TEXT("%s: cannot load the map"), *Map);
	}
	return World;
}

/** The area a tile's actors are in: its region and a quarter tile beyond, and wherever its placements
 *  are (a map may place an actor kilometres outside its own tile); all heights. */
TValueOrError<FBox, FString> TileBox(const FL2WorldOptions& O, const FString& Tile, bool bTerrainOnly = false)
{
	const auto Region = LoadLandscapeRegion(RegionDir(O, Tile) / TEXT("region.json"));
	const auto Manifest = LoadTileManifest(TileJson(O, Tile));
	if (Region.HasError() || Manifest.HasError())
	{
		return MakeError(Region.HasError() ? Region.GetError() : Manifest.GetError());
	}
	{
		const FL2LandscapeRegion& R = Region.GetValue();
		const FTransform Frame(R.Landscape.Rotation, R.Landscape.LocationCm, R.Landscape.Scale);
		const FIntPoint Margin = bTerrainOnly ? FIntPoint::ZeroValue : R.RegionQuads() / 4;
		FBox Box(ForceInit);
		Box += Frame.TransformPosition(FVector(FIntPoint(R.FirstVertex - Margin)));
		Box += Frame.TransformPosition(FVector(FIntPoint(R.FirstVertex + R.RegionQuads() + Margin)));
		if (bTerrainOnly)
		{
			return MakeValue(Box);
		}
		for (const FL2Placement& P : Manifest.GetValue().Placements)
		{
			Box += P.LocationCm;
		}
		Box = Box.ExpandBy(FVector(1000.0, 1000.0, 0.0)); // a placement's actor bounds reach past its origin
		Box.Min.Z = -HALF_WORLD_MAX;
		Box.Max.Z = HALF_WORLD_MAX;
		return MakeValue(Box);
	}
}

/** In a World Partition map, loads the actors around each tile (TileBox) and at the origin (the rig). */
TArray<UWorldPartitionEditorLoaderAdapter*> LoadTileAreas(UWorld* World, const FL2WorldOptions& O)
{
	TArray<UWorldPartitionEditorLoaderAdapter*> Adapters;
	UWorldPartition* Partition = World->GetWorldPartition();
	if (Partition == nullptr)
	{
		return Adapters;
	}
	for (const FString& Tile : O.Tiles)
	{
		const auto Box = TileBox(O, Tile);
		if (Box.HasValue()) // else the tile reports it
		{
			Adapters.Add(Partition->CreateLoadedEditorRegion(Box.GetValue(), false));
		}
	}
	// The daylight rig stands at the origin. Its actors are not spatially loaded, but a rig an older
	// import made could be (an APostProcessVolume was): load its place so it is found, not doubled.
	const FBox Origin(FVector(-100.0, -100.0, -HALF_WORLD_MAX), FVector(100.0, 100.0, HALF_WORLD_MAX));
	Adapters.Add(Partition->CreateLoadedEditorRegion(Origin, false));
	return Adapters;
}
} // namespace

namespace L2WorldRun
{
TValueOrError<FL2WorldArgs, FString> ParseArgs(const FString& Params)
{
	FL2WorldArgs Args;
	FString Tiles;
	const TCHAR* Cmd = *Params;
	if (!FParse::Value(Cmd, TEXT("-workspace="), Args.Options.Workspace, false) ||
	    !FParse::Value(Cmd, TEXT("-map="), Args.Options.Map, false) || !FParse::Value(Cmd, TEXT("-tile="), Tiles, false) ||
	    !FParse::Value(Cmd, TEXT("-report="), Args.ReportPath, false))
	{
		return MakeError(FString(TEXT("usage: -run=L2ImportWorld -workspace=<abs> -map=<package> -tile=<XX_YY>[,...] "
		                              "-report=<abs> [-check]")));
	}
	Args.Options.bCheckOnly = FParse::Param(Cmd, TEXT("check"));
	// A command-line value ends at a space: the area's spaces travel as underscores.
	FParse::Value(Cmd, TEXT("-area="), Args.Options.Area, false);
	Args.Options.Area.ReplaceCharInline(TEXT('_'), TEXT(' '));
	FString AreaTiles;
	FParse::Value(Cmd, TEXT("-area-tiles="), AreaTiles, false);
	AreaTiles.ParseIntoArray(Args.Options.AreaTiles, TEXT(","));
	if (Args.Options.Area.IsEmpty() != Args.Options.AreaTiles.IsEmpty())
	{
		return MakeError(FString(TEXT("-area and -area-tiles go together")));
	}
	Tiles.ParseIntoArray(Args.Options.Tiles, TEXT(","));
	if (Args.Options.Tiles.IsEmpty())
	{
		return MakeError(FString(TEXT("-tile: no tile given")));
	}
	for (const FString& Path : {Args.Options.Workspace, Args.ReportPath})
	{
		if (FPaths::IsRelative(Path))
		{
			return MakeError(FString::Printf(TEXT("%s: paths must be absolute"), *Path));
		}
	}
	if (!FPackageName::IsValidLongPackageName(Args.Options.Map))
	{
		return MakeError(FString::Printf(TEXT("-map=%s: not a package path (/Game/...)"), *Args.Options.Map));
	}
	return MakeValue(MoveTemp(Args));
}

FL2TileResult ImportTile(UWorld* World, const FL2WorldOptions& Options, const FString& Tile, FL2ObjectImporter& Importer,
                         TArray<UPackage*>& OutPackages)
{
	FL2TileResult Result;
	Result.Tile = Tile;
	FL2TileManifest Manifest;
	FL2LandscapeRegion Region;
	if (!LoadTile(Options, Result, Manifest, Region))
	{
		return Result;
	}
	FString Error;
	ALandscape* Landscape = L2WorldLandscape::FindOrCreate(World, Region.Landscape, Region.ScaleCmPerUnit, Options.LandscapeFolder, Error);
	if (Landscape == nullptr)
	{
		Result.Errors.Add(Error);
		return Result;
	}
	auto Written = L2WorldLandscape::WriteRegion(Landscape, Region, RegionDir(Options, Tile), Options.Workspace, Options.LandscapeFolder);
	if (Written.HasError())
	{
		Result.Errors.Add(Written.GetError());
		return Result;
	}
	FL2TileImport& I = Result.Import.Emplace();
	I.ComponentsAdded = Written.GetValue().ComponentsAdded;
	I.Holes = Written.GetValue().Holes;
	I.Patched = Written.GetValue().Patched;
	I.LayersAdded = Written.GetValue().LayersAdded;
	Result.Warnings.Append(Written.GetValue().Warnings);

	const FL2TileActorsResult Actors = L2WorldActors::PlaceTile(World, Manifest, Importer, Options.ContentRoot, OutPackages);
	const FL2TileLightsResult Lights = L2WorldLights::PlaceLights(World, Manifest, Options.MastersFolder);
	I.Lights = Lights.Placed;
	I.Fires = Lights.Fires;
	Result.Errors.Append(Lights.Errors);
	const FL2TileEffectsResult Effects = L2Effects::PlaceEffects(World, Manifest, Options.Workspace, Options.FxFolder);
	I.Effects = Effects.Placed;
	I.Replaced = Actors.Replaced;
	Result.Errors.Append(Effects.Errors);
	I.Placed = Actors.Placed;
	I.Removed = Actors.Removed;
	I.Skipped = Actors.Skipped;
	if (Actors.Bsp)
	{
		I.bBsp = Actors.Bsp->Ok();
		for (const FString& E : Actors.Bsp->Errors)
		{
			Result.Errors.Add(TEXT("BSP: ") + E);
		}
		for (const FString& W : Actors.Bsp->Warnings)
		{
			Result.Warnings.Add(TEXT("BSP: ") + W);
		}
	}
	return Result;
}

void CheckTile(UWorld* World, const FL2WorldOptions& Options, FL2TileResult& Result)
{
	FL2TileManifest Manifest;
	FL2LandscapeRegion Region;
	if (!LoadTile(Options, Result, Manifest, Region))
	{
		return;
	}
	FAssetCompilingManager::Get().FinishAllCompilation(); // collision of everything the import touched
	const ALandscape* Landscape = FindLandscape(World);
	if (Landscape == nullptr)
	{
		Result.Errors.Add(FString::Printf(TEXT("%s has no L2World Landscape"), *World->GetName()));
		return;
	}
	FL2TileCheck& C = Result.Check.Emplace();
	CheckActors(World, Options, Manifest, C);
	FString Error;
	if (!CheckGround(World, Options, Region, Landscape, C, Error))
	{
		Result.Errors.Add(Error);
	}
}

bool UpdateArea(UWorld* World, const FL2WorldOptions& Options, const FString& Name, const TArray<FString>& Tiles,
                FString& OutError)
{
	FBox Area(ForceInit);
	for (const FString& Tile : Tiles)
	{
		const auto Box = TileBox(Options, Tile, true);
		if (Box.HasError())
		{
			OutError = Box.GetError();
			return false;
		}
		Area += Box.GetValue();
	}
	const FName Tag(*(FString(AreaTag) + Name));
	for (TActorIterator<ALocationVolume> It(World); It; ++It)
	{
		if (It->Tags.Contains(Tag))
		{
			World->EditorDestroyActor(*It, false);
		}
	}
	// Heights: the world's (a volume of HALF_WORLD_MAX height draws nothing useful), as the editor's
	// "Convert to location volume" does with its runtime bounds.
	const double Low = -100000.0, High = 100000.0;
	Area.Min.Z = Low;
	Area.Max.Z = High;
	FActorSpawnParameters Params;
	Params.ObjectFlags = RF_Transactional;
	ALocationVolume* Volume = World->SpawnActor<ALocationVolume>(Area.GetCenter(), FRotator::ZeroRotator, Params);
	if (Volume == nullptr)
	{
		OutError = FString::Printf(TEXT("cannot spawn the location volume %s"), *Name);
		return false;
	}
	Volume->SetActorLabel(Name);
	Volume->Tags.Add(Tag);
	Volume->SetFolderPath(TEXT("Areas"));
	UCubeBuilder* Builder = NewObject<UCubeBuilder>();
	const FVector Size = Area.GetSize();
	Builder->X = Size.X;
	Builder->Y = Size.Y;
	Builder->Z = Size.Z;
	UActorFactory::CreateBrushForVolumeActor(Volume, Builder);
	Volume->SetActorLocation(Area.GetCenter());
	// Keep the editor capture independent of outlying placements and the global lighting rig.
	for (TActorIterator<AWorldPartitionMiniMapVolume> It(World); It; ++It)
	{
		if (It->Tags.Contains(Tag))
		{
			World->EditorDestroyActor(*It, false);
		}
	}
	auto* Capture = World->SpawnActor<AWorldPartitionMiniMapVolume>(Area.GetCenter(), FRotator::ZeroRotator, Params);
	if (!Capture)
	{
		OutError = TEXT("Cannot spawn minimap volume");
		return false;
	}
	Capture->Tags.Add(Tag);
	Capture->SetActorLabel(Name + TEXT(" Minimap"));
	Capture->SetFolderPath(TEXT("Areas"));
	UActorFactory::CreateBrushForVolumeActor(Capture, DuplicateObject<UCubeBuilder>(Builder, Capture));
	Capture->SetActorLocation(Area.GetCenter());
	UE_LOG(LogTemp, Display, TEXT("L2 minimap bounds %s"), *Capture->GetBounds().GetBox().ToString());
	return true;
}

TValueOrError<FL2WorldReport, FString> Run(const FL2WorldOptions& Options)
{
	const double Start = FPlatformTime::Seconds();
	FL2WorldReport Report;
	Report.Map = Options.Map;
	Report.Mode = Options.bCheckOnly ? TEXT("check") : TEXT("import");
	FString Error;
	UWorld* World = OpenMap(Options.Map, !Options.bCheckOnly, Error);
	if (World == nullptr)
	{
		return MakeError(Error);
	}
	const TArray<UWorldPartitionEditorLoaderAdapter*> Areas = LoadTileAreas(World, Options);
	// Loaded meshes and textures build in the background; a mesh still building has no collision yet.
	FAssetCompilingManager::Get().FinishAllCompilation();
	FL2MasterMaterials Masters(Options.MastersFolder);
	FL2ObjectImporter Importer(Options.Workspace, Options.ContentRoot, Masters);
	TArray<UPackage*> Packages;
	for (const FString& Tile : Options.Tiles)
	{
		FL2TileResult& Result = Report.Tiles.AddDefaulted_GetRef();
		Result.Tile = Tile;
		if (!Options.bCheckOnly)
		{
			Result = ImportTile(World, Options, Tile, Importer, Packages);
		}
		if (Result.Ok())
		{
			CheckTile(World, Options, Result);
		}
	}
	// A failed tile may have left the map half-written: nothing is saved then, and the next run redoes it.
	if (!Options.bCheckOnly && Report.FailedCount() == 0)
	{
		if (!Options.Area.IsEmpty() && !UpdateArea(World, Options, Options.Area, Options.AreaTiles, Error))
		{
			return MakeError(FString::Printf(TEXT("area %s: %s"), *Options.Area, *Error));
		}
		const TOptional<FL2Daylight> Wanted =
			L2WorldDaylight::FromTileDir(Options.Workspace / TEXT("20_normalized/World/Tiles"), Error);
		if (!Wanted)
		{
			return MakeError(FString::Printf(TEXT("daylight: %s"), *Error));
		}
		const FL2DaylightResult Daylight = L2WorldDaylight::Update(World, *Wanted);
		Report.Daylight = FIntPoint(Daylight.Made, Daylight.Removed);
		TArray<UPackage*> Dirty;
		FEditorFileUtils::GetDirtyWorldPackages(Dirty);
		FEditorFileUtils::GetDirtyContentPackages(Dirty);
		// SavePackages can collect unloaded packages. Snapshot their names first.
		for (const UPackage* Package : Dirty)
		{
			Report.Saved.Add(Package->GetName());
		}
		if (!Dirty.IsEmpty() && !UEditorLoadingAndSavingUtils::SavePackages(Dirty, true))
		{
			return MakeError(FString::Printf(TEXT("%s: saving %d packages failed"), *Options.Map, Dirty.Num()));
		}
	}
	if (UWorldPartition* Partition = World->GetWorldPartition())
	{
		for (UWorldPartitionEditorLoaderAdapter* Area : Areas)
		{
			Partition->ReleaseEditorLoaderAdapter(Area);
		}
	}
	Report.Seconds = FPlatformTime::Seconds() - Start;
	Report.PeakMemoryMiB = static_cast<int64>(FPlatformMemory::GetStats().PeakUsedPhysical / (1024 * 1024));
	return MakeValue(MoveTemp(Report));
}
} // namespace L2WorldRun
