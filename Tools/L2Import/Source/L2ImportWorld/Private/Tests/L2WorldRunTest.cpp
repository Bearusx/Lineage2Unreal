// A tile through the world run, from its files as the pipeline writes them: imported (Landscape region,
// patch, actors, BSP), then checked; and the check catching what went wrong.
#include "Dom/JsonObject.h"
#include "EngineUtils.h"
#include "Engine/StaticMeshActor.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "L2MasterMaterials.h"
#include "L2ObjectImporter.h"
#include "L2TestWorkspace.h"
#include "L2TestWorld.h"
#include "L2WorldActors.h"
#include "L2WorldRun.h"
#include "LocationVolume.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
constexpr int32 Quads = 16; // the tile's quads per side
const FIntPoint First(7, 7); // its first Landscape vertex
const FIntPoint Hole(3, 4); // region-relative
const FIntPoint Saddle(10, 10); // region-relative: under the raised vertex (11, 11)
const TCHAR* TileName = TEXT("20_21");
const TCHAR* Root = TEXT("/Temp/L2WorldRunTest/Content");

uint16 Height(int32 X, int32 Y) // region-relative vertex
{
	return static_cast<uint16>(32768 + 29 * X - 13 * Y + (X == Saddle.X + 1 && Y == Saddle.Y + 1 ? 2000 : 0));
}

void Save(const FString& Path, const FString& Text) { FFileHelper::SaveStringToFile(Text, *Path); }

/** The tile's tile.json, region.json and grids, and its BSP object (the Box with one mesh). */
void WriteTile(const FString& Ws)
{
	const FString Tiles = Ws / TEXT("20_normalized/World/Tiles") / TileName;
	const FString Land = Ws / TEXT("20_normalized/World/Landscape") / TileName;
	Save(Tiles / TEXT("tile.json"), FString::Printf(TEXT(R"({
  "schema_version": "1", "tile": "%s", "map": "%s_Classic", "source_manifest": "10_raw/World/%s/manifest.json",
  "scale_cm_per_unit": 4.0, "terrain": {},
  "placements": [
    {"actor": "StaticMeshActor1", "object_json": "%s", "mesh": "SM_Box", "source_mesh": "Box_S.Box",
     "location_cm": [96000.5, -46000.25, 5000.0], "rotation_deg": [0.0, 33.5, 0.0], "scale": [-1.0, 1.0, 1.5],
     "skins": [], "hidden": false, "collide_actors": true, "block_actors": true, "block_players": true},
    {"actor": "StaticMeshActor2", "object_json": "%s", "mesh": "SM_Gone", "source_mesh": "Box_S.Gone",
     "location_cm": [0.0, 0.0, 0.0], "rotation_deg": [0.0, 0.0, 0.0], "scale": [1.0, 1.0, 1.0],
     "skins": [], "hidden": false, "collide_actors": true, "block_actors": true, "block_players": true},
    {"actor": "StaticMeshActor3", "object_json": "%s", "mesh": "SM_Box", "source_mesh": "Box_S.Box",
     "location_cm": [96100.0, -46000.0, 5000.0], "rotation_deg": [0.0, 0.0, 0.0], "scale": [0.3, 0.3, 0.3],
     "skins": [], "hidden": false, "collide_actors": true, "block_actors": true, "block_players": true, "replaced": true}],
  "effects": [{"actor": "StaticMeshActor3", "effect": "20_normalized/World/Effects/FX_Test/effect.json",
               "location_cm": [96100.0, -46000.0, 5000.0], "rotation_deg": [0.0, 0.0, 0.0], "scale": 0.3}],
  "unresolved": [], "deleted_actors": 0,
  "bsp": {"object_json": "20_normalized/World/Tiles/%s/BSP/object.json", "location_cm": [96000.0, -46000.0, 2000.0]}
})"),
	                                              TileName, TileName, TileName, L2TestWorkspace::BoxRel, L2TestWorkspace::BoxRel, L2TestWorkspace::BoxRel, TileName));
	Save(Ws / TEXT("20_normalized/World/Effects/FX_Test/effect.json"), TEXT(R"({
  "schema_version": "1", "name": "FX_Test", "source": "a test",
  "emitters": [{"name": "Flame", "texture_png": "10_raw/Box_T/Texture/wall.png", "blend": "additive", "sub_uv": null,
    "rate_per_s": 10.0, "lifetime_s": [0.5, 1.0], "location_cm": [0.0, 0.0, 0.0], "box_cm": [0.0, 0.0, 0.0],
    "velocity_min_cm_s": [0.0, 0.0, 50.0], "velocity_max_cm_s": [0.0, 0.0, 100.0], "acceleration_cm_s2": [0.0, 0.0, 0.0],
    "size_cm": [50.0, 60.0], "size_over_life": [[0.0, 1.0]], "color_over_life": [[0.0, 1.0, 1.0, 1.0, 1.0]],
    "rotation_deg": [0.0, 0.0], "spin_deg_s": [0.0, 0.0]}]
})"));
	Save(Land / TEXT("region.json"), FString::Printf(TEXT(R"({
  "schema_version": "1", "tile": "%s", "source_tile": "20_normalized/World/Tiles/%s/tile.json", "scale_cm_per_unit": 4.0,
  "landscape": {"location_cm": [100000.0, -50000.0, 2000.0], "rotation_deg": [0.0, 90.0, 0.0],
                "scale": [512.0, 512.0, 152.0], "quads": [32, 32], "component_quads": 7, "sections_per_component": 1},
  "first_vertex": [%d, %d], "vertices": [%d, %d], "heights": "heights.r16", "height_rounding_cm": 0.0,
  "snapped_cm": [0.0, 0.0], "holes": "holes.u8", "seam_owners": {"east": null, "north": null, "north_east": "%s"},
  "layers": [{"name": "LA", "texture": "T_test.LA", "texture_png": "10_raw/T_test/Texture/LA.png", "u_scale": 1.0,
              "v_scale": 1.0, "u_pan": 0.0, "v_pan": 0.0, "texture_rotation": 0.0, "texture_map_axis": 0,
              "layer_scale": [32.0, 32.0, 76.0], "weights": "weights/LA.u8"}],
  "skipped_layers": [], "weight_loss_mean": 0.0, "weight_loss_max": 0.0,
  "turned": "turned.json", "turned_quads": 1, "turned_over_tolerance": 1
})"),
	                                             TileName, TileName, First.X, First.Y, Quads + 1, Quads + 1, TileName));
	Save(Land / TEXT("turned.json"),
	     FString::Printf(TEXT(R"({"schema_version": "1", "tile": "%s", "quads": [{"x": 0, "y": 0, "i": %d, "j": %d, "difference_cm": 1187.5}]})"),
	                     TileName, First.X + Saddle.X, First.Y + Saddle.Y));
	TArray<uint8> Heights, Holes, Weights;
	for (int32 Y = 0; Y <= Quads; ++Y)
	{
		for (int32 X = 0; X <= Quads; ++X)
		{
			Heights.Append({static_cast<uint8>(Height(X, Y) & 0xff), static_cast<uint8>(Height(X, Y) >> 8)});
			Weights.Add(255);
			if (X < Quads && Y < Quads)
			{
				Holes.Add(FIntPoint(X, Y) == Hole ? 1 : 0);
			}
		}
	}
	FFileHelper::SaveArrayToFile(Heights, *(Land / TEXT("heights.r16")));
	FFileHelper::SaveArrayToFile(Holes, *(Land / TEXT("holes.u8")));
	FFileHelper::SaveArrayToFile(Weights, *(Land / TEXT("weights/LA.u8")));
	TArray<FColor> Pixels;
	Pixels.Init(FColor(90, 120, 60), 16 * 16);
	FImageUtils::SaveImageByExtension(*(Ws / TEXT("10_raw/T_test/Texture/LA.png")), FImageView(Pixels.GetData(), 16, 16));

	FString BoxJson;
	TSharedPtr<FJsonObject> Bsp;
	FFileHelper::LoadFileToString(BoxJson, *(Ws / L2TestWorkspace::BoxRel));
	FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(BoxJson), Bsp);
	Bsp->SetArrayField(TEXT("meshes"), {Bsp->GetArrayField(TEXT("meshes"))[0]});
	FString BspJson;
	FJsonSerializer::Serialize(Bsp.ToSharedRef(), TJsonWriterFactory<>::Create(&BspJson));
	Save(Tiles / TEXT("BSP/object.json"), BspJson);
}
} // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FL2WorldRunTest, "L2Import.World.Run",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FL2WorldRunTest::RunTest(const FString& Parameters)
{
	const auto Args = L2WorldRun::ParseArgs(TEXT("-workspace=/abs/ws -map=/Game/L2/Maps/L2World -tile=17_25,16_24 -report=/abs/r.json -check"));
	if (TestTrue(TEXT("arguments parse"), Args.HasValue()))
	{
		TestEqual(TEXT("tiles in order"), Args.GetValue().Options.Tiles, TArray<FString>{TEXT("17_25"), TEXT("16_24")});
		TestTrue(TEXT("-check"), Args.GetValue().Options.bCheckOnly);
	}
	TestTrue(TEXT("a relative report is refused"), L2WorldRun::ParseArgs(TEXT("-workspace=/ws -map=/Game/M -tile=17_25 -report=r.json")).HasError());
	const auto Named = L2WorldRun::ParseArgs(TEXT("-workspace=/ws -map=/Game/M -tile=17_25 -report=/r.json ")
	                                         TEXT("-area=B01_Talking_Island -area-tiles=17_25,16_24"));
	if (TestTrue(TEXT("an area parses"), Named.HasValue()))
	{
		TestEqual(TEXT("its name: underscores carry its spaces"), Named.GetValue().Options.Area, FString(TEXT("B01 Talking Island")));
		TestEqual(TEXT("its tiles"), Named.GetValue().Options.AreaTiles, TArray<FString>{TEXT("17_25"), TEXT("16_24")});
	}
	TestTrue(TEXT("an area without its tiles is refused"),
	         L2WorldRun::ParseArgs(TEXT("-workspace=/ws -map=/Game/M -tile=17_25 -report=/r.json -area=B01")).HasError());
	TestTrue(TEXT("no tile is refused"), L2WorldRun::ParseArgs(TEXT("-workspace=/ws -map=/Game/M -report=/r.json")).HasError());

	const FString Ws = L2TestWorkspace::MakeWorkspace(TEXT("L2WorldRunWs"), TEXT("opaque"));
	WriteTile(Ws);
	FL2WorldOptions Options;
	Options.Workspace = Ws;
	Options.Tiles = {TileName};
	Options.ContentRoot = Root;
	Options.FxFolder = TEXT("/Temp/L2WorldRunTest/FX");
	Options.LandscapeFolder = TEXT("/Game/L2Tests/WorldRun/Landscape");
	FL2MasterMaterials Masters(TEXT("/Temp/L2WorldRunTest/Masters"));
	FL2ObjectImporter Importer(Ws, Root, Masters);
	TArray<UPackage*> Packages;
	if (!TestTrue(TEXT("the Box imports (as S5 would have)"), Importer.Import(L2TestWorkspace::BoxRel, Packages).Ok()))
	{
		return false;
	}
	FL2TestWorld TestWorld(TEXT("L2WorldRunTest"));

	FL2TileResult Result = L2WorldRun::ImportTile(TestWorld.World, Options, TileName, Importer, Packages);
	TestEqual(TEXT("imported: ") + FString::Join(Result.Errors, TEXT("; ")), Result.Errors.Num(), 0);
	if (TestTrue(TEXT("import results"), Result.Import.IsSet()))
	{
		TestEqual(TEXT("one actor placed"), Result.Import->Placed, 1);
		TestEqual(TEXT("one skipped"), Result.Import->Skipped.Num(), 1);
		TestEqual(TEXT("one flame card replaced"), Result.Import->Replaced, 1);
		TestEqual(TEXT("by one effect"), Result.Import->Effects, 1);
		TestTrue(TEXT("the BSP"), Result.Import->bBsp);
		TestEqual(TEXT("one hole"), Result.Import->Holes, 1);
		TestEqual(TEXT("one patched quad"), Result.Import->Patched, 1);
		TestEqual(TEXT("one layer added"), Result.Import->LayersAdded, TArray<FString>{TEXT("LA")});
	}
	L2WorldRun::CheckTile(TestWorld.World, Options, Result);
	TestEqual(TEXT("checked: ") + FString::Join(Result.Errors, TEXT("; ")), Result.Errors.Num(), 0);
	if (TestTrue(TEXT("check results"), Result.Check.IsSet()))
	{
		const FL2TileCheck& C = *Result.Check;
		TestEqual(TEXT("placeable: the Box, not the missing mesh"), C.Placeable, 1);
		TestEqual(TEXT("found"), C.ActorsFound, 1);
		TestEqual(TEXT("one effect"), C.Effects, 1);
		TestEqual(TEXT("found where it belongs"), C.EffectsFound, 1);
		TestTrue(FString::Printf(TEXT("exact transforms (%g cm, %g deg, %g)"), C.TransformMaxCm, C.TransformMaxDeg, C.ScaleMax),
		         C.TransformMaxCm < 0.01 && C.TransformMaxDeg < 0.01 && C.ScaleMax < 1.0e-6);
		// interior vertices 8 (one, not next to the hole) + quad centres (0,0) (0,8) (8,0) (8,8)
		TestEqual(TEXT("ground samples"), C.GroundSamples, 5);
		TestEqual(TEXT("no misses"), C.GroundMisses, 0);
		TestTrue(FString::Printf(TEXT("ground within a millimetre (%g cm)"), C.GroundMaxCm), C.GroundMaxCm < 0.1);
		TestEqual(TEXT("the patch sampled"), C.PatchSamples, 1);
		TestTrue(FString::Printf(TEXT("the patch exact (%g cm)"), C.PatchMaxCm), C.PatchMaxCm < 0.6);
		TestEqual(TEXT("the hole sampled"), C.HoleSamples, 1);
		TestEqual(TEXT("and open"), C.HolesClosed, 0);
	}

	// What the check is for: an actor moved by hand and one deleted show up.
	AStaticMeshActor* Box = FindObject<AStaticMeshActor>(TestWorld.World->PersistentLevel,
	                                                     *L2WorldActors::ActorName(TileName, TEXT("StaticMeshActor1")));
	if (TestNotNull(TEXT("the Box actor"), Box))
	{
		Box->SetActorLocation(Box->GetActorLocation() + FVector(0.0, 0.0, 3.0));
		FL2TileResult Moved;
		Moved.Tile = TileName;
		L2WorldRun::CheckTile(TestWorld.World, Options, Moved);
		TestTrue(TEXT("a moved actor is measured"), Moved.Check && FMath::IsNearlyEqual(Moved.Check->TransformMaxCm, 3.0, 1.0e-3));
		TestWorld.World->DestroyActor(Box);
		FL2TileResult Gone;
		Gone.Tile = TileName;
		L2WorldRun::CheckTile(TestWorld.World, Options, Gone);
		TestTrue(TEXT("a deleted actor is missing"),
		         Gone.Check && Gone.Check->ActorsFound == 0 &&
		             Gone.Check->MissingActors == TArray<FString>{L2WorldActors::ActorName(TileName, TEXT("StaticMeshActor1"))});
	}
	// The batch's load area: one location volume, labelled, covering the tile and its placements.
	FString AreaError;
	TestTrue(TEXT("the area is made"), L2WorldRun::UpdateArea(TestWorld.World, Options, TEXT("B01 Test"), {TileName}, AreaError));
	TestTrue(TEXT("and again"), L2WorldRun::UpdateArea(TestWorld.World, Options, TEXT("B01 Test"), {TileName}, AreaError));
	TArray<ALocationVolume*> Volumes;
	for (TActorIterator<ALocationVolume> It(TestWorld.World); It; ++It)
	{
		Volumes.Add(*It);
	}
	if (TestEqual(TEXT("one volume after two updates"), Volumes.Num(), 1))
	{
		TestEqual(TEXT("labelled with the area"), Volumes[0]->GetActorLabel(), FString(TEXT("B01 Test")));
		const FBox AreaBox = Volumes[0]->GetComponentsBoundingBox(true);
		TestTrue(TEXT("it covers the Box actor"), AreaBox.IsInsideXY(FVector(96000.5, -46000.25, 0.0)));
		// region (7..23) x (7..23) quads at (100000, -50000), yaw 90: local (i, j) -> (100000 - 512 j, -50000 + 512 i)
		TestTrue(TEXT("it covers the region"), AreaBox.IsInsideXY(FVector(100000.0 - 512.0 * 15, -50000.0 + 512.0 * 15, 0.0)));
	}
	FL2TileResult Unknown;
	Unknown.Tile = TEXT("21_21");
	L2WorldRun::CheckTile(TestWorld.World, Options, Unknown);
	TestTrue(TEXT("a tile without files fails, naming the file"),
	         Unknown.Errors.Num() == 1 && Unknown.Errors[0].Contains(TEXT("21_21/tile.json")));
	return true;
}

#endif
