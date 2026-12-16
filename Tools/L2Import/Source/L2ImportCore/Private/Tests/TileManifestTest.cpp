// Tile manifest parsing (schemas/tile-manifest.schema.json v1 with the scene keys, written by S3 normalize_world).
#include "HAL/FileManager.h"
#include "L2TileManifest.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
const TCHAR* ValidTile = TEXT(R"({
  "schema_version": "1", "tile": "17_25", "map": "17_25_Classic",
  "source_manifest": "10_raw/World/17_25/manifest.json", "scale_cm_per_unit": 4.0,
  "terrain": {"anything": "is S3's business"},
  "placements": [
    {"actor": "StaticMeshActor555",
     "object_json": "20_normalized/Environment/Buildings/TalkingIsland/SI_Fighter_torchlight/object.json",
     "mesh": "SM_SI_Fighter_torchlight", "source_mesh": "speakingfighter_s.SI_Fighter_torchlight",
     "location_cm": [-284676.625, 1031845.8125, -11440.0], "rotation_deg": [10.0, -40.2978515625, 5.0],
     "scale": [-1.0, 1.0, 2.0], "skins": [null, "speakingfighter_t.wall"], "hidden": true,
     "collide_actors": false, "block_actors": false, "block_players": true},
    {"actor": "StaticMeshActor12",
     "object_json": "20_normalized/Environment/Props/Common/Default_Flame01/object.json",
     "mesh": "SM_Default_Flame01", "source_mesh": "FX_E_S.Flameset.Default_Flame01",
     "location_cm": [0.0, 0.0, 0.0], "rotation_deg": [0.0, 0.0, 0.0], "scale": [0.3, 0.3, 0.3], "skins": [],
     "hidden": false, "collide_actors": true, "block_actors": true, "block_players": true, "replaced": true}],
  "unresolved": [{"actor": "StaticMeshActor9", "mesh": null, "reason": "no mesh"}],
  "deleted_actors": 2,
  "bsp": {"object_json": "20_normalized/World/Tiles/17_25/BSP/object.json", "location_cm": [1.0, 2.0, 3.0]},
  "lights": [
    {"actor": "Light8", "kind": "point", "location_cm": [400.0, -200.0, 100.0], "rotation_deg": [0.0, 0.0, 0.0],
     "color": [1.0, 0.9, 0.7], "intensity_cd": 65.0, "radius_cm": 5100.0, "cone_deg": 0.0, "effect": "steady",
     "on_hour": 19, "off_hour": 8},
    {"actor": "Spot1", "kind": "spot", "location_cm": [0.0, 0.0, 0.0], "rotation_deg": [-90.0, 0.0, 0.0],
     "color": [1.0, 1.0, 1.0], "intensity_cd": 32.0, "radius_cm": 6500.0, "cone_deg": 22.5, "effect": "flicker",
     "on_hour": null, "off_hour": null, "fire": true}],
  "unlit_lights": 19,
  "sun": {"actor": "NMovableSunLight0", "rotation_deg": [-60.0, 90.0, 0.0], "color": [1.0, 1.0, 1.0], "brightness": 70.0},
  "fog": {"zone": "ZoneInfo1", "color": [0.64, 0.67, 0.68], "start_cm": 12000.0, "end_cm": 60000.0},
  "emitters": [{"actor": "Emitter2", "location_cm": [1.0, 2.0, 3.0], "rotation_deg": [0.0, 0.0, 0.0], "scale": 1.0}],
  "effects": [{"actor": "StaticMeshActor12", "effect": "20_normalized/World/Effects/FX_Fire_Default_Flame01/effect.json",
               "location_cm": [5.0, 6.0, 7.0], "rotation_deg": [0.0, 45.0, 0.0], "scale": 0.3}]
})");

FString Replace(const FString& From, const FString& To)
{
	FString Json = ValidTile;
	Json.ReplaceInline(*From, *To, ESearchCase::CaseSensitive);
	return Json;
}
} // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FL2TileManifestParseTest, "L2Import.Core.TileManifest.Parse",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FL2TileManifestParseTest::RunTest(const FString& Parameters)
{
	const TValueOrError<FL2TileManifest, FString> Parsed = ParseTileManifest(ValidTile);
	if (!Parsed.HasValue())
	{
		AddError(Parsed.GetError());
		return false;
	}
	const FL2TileManifest& T = Parsed.GetValue();
	TestEqual(TEXT("tile"), T.Tile, FString(TEXT("17_25")));
	TestEqual(TEXT("map"), T.Map, FString(TEXT("17_25_Classic")));
	TestEqual(TEXT("k"), T.ScaleCmPerUnit, 4.0);
	TestEqual(TEXT("unresolved"), T.Unresolved, 1);
	TestEqual(TEXT("two placements"), T.Placements.Num(), 2);
	if (T.Placements.Num() == 2)
	{
		const FL2Placement& P = T.Placements[0];
		TestEqual(TEXT("actor"), P.Actor, FString(TEXT("StaticMeshActor555")));
		TestEqual(TEXT("mesh"), P.Mesh, FString(TEXT("SM_SI_Fighter_torchlight")));
		TestEqual(TEXT("location"), P.LocationCm, FVector(-284676.625, 1031845.8125, -11440.0));
		TestEqual(TEXT("rotation_deg is pitch, yaw, roll"), P.Rotation, FRotator(10.0, -40.2978515625, 5.0));
		TestEqual(TEXT("mirrored scale"), P.Scale, FVector(-1.0, 1.0, 2.0));
		TestEqual(TEXT("one skin override"), P.SkinOverrides, 1);
		TestTrue(TEXT("hidden"), P.bHidden);
		TestFalse(TEXT("collide actors"), P.bCollideActors);
		TestFalse(TEXT("block actors"), P.bBlockActors);
		TestTrue(TEXT("block players"), P.bBlockPlayers);
	}
	TestTrue(TEXT("bsp"), T.Bsp.IsSet());
	if (T.Bsp)
	{
		TestEqual(TEXT("bsp object"), T.Bsp->ObjectJson, FString(TEXT("20_normalized/World/Tiles/17_25/BSP/object.json")));
		TestEqual(TEXT("bsp location"), T.Bsp->LocationCm, FVector(1.0, 2.0, 3.0));
	}
	TestEqual(TEXT("two lights"), T.Lights.Num(), 2);
	if (T.Lights.Num() == 2)
	{
		const FL2TileLight& L = T.Lights[0];
		TestEqual(TEXT("light actor"), L.Actor, FString(TEXT("Light8")));
		TestFalse(TEXT("a point light"), L.bSpot);
		TestEqual(TEXT("light location"), L.LocationCm, FVector(400.0, -200.0, 100.0));
		TestEqual(TEXT("light colour"), L.Color, FLinearColor(1.f, 0.9f, 0.7f));
		TestEqual(TEXT("candela"), L.IntensityCd, 65.f);
		TestEqual(TEXT("radius"), L.RadiusCm, 5100.f);
		TestTrue(TEXT("steady"), L.Effect == EL2LightEffect::Steady);
		TestTrue(TEXT("night hours"), L.OnHour == TOptional<int32>(19) && L.OffHour == TOptional<int32>(8));
		const FL2TileLight& S = T.Lights[1];
		TestTrue(TEXT("a flickering spot"), S.bSpot && S.ConeDeg == 22.5f && S.Effect == EL2LightEffect::Flicker);
		TestTrue(TEXT("always lit"), !S.OnHour.IsSet() && !S.OffHour.IsSet());
		TestTrue(TEXT("a firelight"), S.bFire && !L.bFire);
		TestEqual(TEXT("spot rotation"), S.Rotation, FRotator(-90.0, 0.0, 0.0));
	}
	TestEqual(TEXT("unlit lights"), T.UnlitLights, 19);
	TestTrue(TEXT("sun"), T.Sun.IsSet() && T.Sun->Rotation == FRotator(-60.0, 90.0, 0.0) && T.Sun->Brightness == 70.f);
	TestTrue(TEXT("fog"), T.Fog.IsSet() && T.Fog->Color.IsSet() && T.Fog->StartCm == 12000.f && T.Fog->EndCm == 60000.f);
	TestEqual(TEXT("emitters"), T.Emitters, 1);
	const auto Old = ParseTileManifest(Replace(TEXT(R"(,
  "lights": [)"), TEXT(R"(,
  "x_lights": [)")));
	TestTrue(TEXT("an unknown key still fails"), Old.HasError());
	const auto Bare = ParseTileManifest(Replace(TEXT(R"("sun": {"actor": "NMovableSunLight0", "rotation_deg": [-60.0, 90.0, 0.0], "color": [1.0, 1.0, 1.0], "brightness": 70.0})"),
	                                            TEXT(R"("sun": null)")));
	TestTrue(TEXT("no sun parses"), Bare.HasValue() && !Bare.GetValue().Sun.IsSet());
	const auto BadEffect = ParseTileManifest(Replace(TEXT(R"("effect": "steady")"), TEXT(R"("effect": "disco")")));
	TestTrue(TEXT("an unknown effect fails"), BadEffect.HasError());
	const auto NoBsp = ParseTileManifest(
	    Replace(TEXT(R"("bsp": {"object_json": "20_normalized/World/Tiles/17_25/BSP/object.json", "location_cm": [1.0, 2.0, 3.0]})"),
	            TEXT(R"("bsp": null)")));
	const auto Flat = ParseTileManifest(Replace(TEXT(R"("scale": [-1.0, 1.0, 2.0])"), TEXT(R"("scale": [0.0, 0.0, 0.0])")));
	TestTrue(TEXT("a zero scale parses (the placer skips it: one actor never fails its tile)"), Flat.HasValue());
	TestTrue(TEXT("bsp null parses"), NoBsp.HasValue() && !NoBsp.GetValue().Bsp.IsSet());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FL2TileManifestEffectsTest, "L2Import.Core.TileManifest.Effects",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FL2TileManifestEffectsTest::RunTest(const FString& Parameters)
{
	const auto Parsed = ParseTileManifest(ValidTile);
	if (!TestTrue(TEXT("parses"), Parsed.HasValue()))
	{
		AddError(Parsed.GetError());
		return false;
	}
	const FL2TileManifest& T = Parsed.GetValue();
	TestFalse(TEXT("a placement is drawn by default"), T.Placements[0].bReplaced);
	TestTrue(TEXT("a flame card replaced by its effect"), T.Placements[1].bReplaced);
	if (TestEqual(TEXT("one effect"), T.Effects.Num(), 1))
	{
		const FL2TileEffect& E = T.Effects[0];
		TestEqual(TEXT("actor"), E.Actor, FString(TEXT("StaticMeshActor12")));
		TestEqual(TEXT("effect"), E.EffectJson, FString(TEXT("20_normalized/World/Effects/FX_Fire_Default_Flame01/effect.json")));
		TestEqual(TEXT("location"), E.LocationCm, FVector(5.0, 6.0, 7.0));
		TestEqual(TEXT("rotation"), E.Rotation, FRotator(0.0, 45.0, 0.0));
		TestEqual(TEXT("scale"), E.Scale, 0.3f);
	}
	const auto Older = ParseTileManifest(Replace(TEXT(R"(, "replaced": true)"), TEXT("")));
	TestTrue(TEXT("a tile.json from before effects still parses"), Older.HasValue());
	TestTrue(TEXT("a zero scale is refused"),
	         ParseTileManifest(Replace(TEXT(R"("scale": 0.3}])"), TEXT(R"("scale": 0.0}])"))).HasError());
	TestTrue(TEXT("an unknown key is refused"),
	         ParseTileManifest(Replace(TEXT(R"("scale": 0.3}])"), TEXT(R"("scale": 0.3, "x": 1}])"))).HasError());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FL2TileManifestRejectTest, "L2Import.Core.TileManifest.Reject",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FL2TileManifestRejectTest::RunTest(const FString& Parameters)
{
	const auto Expect = [this](const FString& Json, const FString& Error)
	{
		const TValueOrError<FL2TileManifest, FString> Parsed = ParseTileManifest(Json);
		if (Parsed.HasValue())
		{
			AddError(FString::Printf(TEXT("accepted, expected \"%s\""), *Error));
			return;
		}
		TestEqual(Error, Parsed.GetError(), Error);
	};
	Expect(Replace(TEXT(R"("schema_version": "1")"), TEXT(R"("schema_version": "2")")),
	       TEXT(R"(schema_version: expected "1", got "2")"));
	Expect(Replace(TEXT(R"("map": "17_25_Classic")"), TEXT(R"("map": "17_25_Classic", "extra": 1)")),
	       TEXT("extra: unknown field"));
	Expect(Replace(TEXT(R"("tile": "17_25")"), TEXT(R"("tile": "17-25")")), TEXT("tile: expected XX_YY"));
	Expect(Replace(TEXT(R"("scale": [-1.0, 1.0, 2.0])"), TEXT(R"("scale": [-1.0, 1.0])")),
	       TEXT("placements[0].scale: expected 3 numbers"));
	Expect(Replace(TEXT(R"("mesh": "SM_SI_Fighter_torchlight")"), TEXT(R"("mesh": "SM SI")")),
	       TEXT("placements[0].mesh: only A-Z a-z 0-9 _ allowed"));
	Expect(Replace(TEXT(R"("actor": "StaticMeshActor555")"), TEXT(R"("actor": "Static/Mesh")")),
	       TEXT("placements[0].actor: only A-Z a-z 0-9 _ allowed"));
	Expect(Replace(TEXT(R"("hidden": true)"), TEXT(R"("hidden": 1)")), TEXT("placements[0].hidden: not a boolean"));
	Expect(Replace(TEXT(R"("skins": [null, "speakingfighter_t.wall"])"), TEXT(R"("skins": [3])")),
	       TEXT("placements[0].skins[0]: not a string or null"));
	Expect(Replace(TEXT(R"("location_cm": [1.0, 2.0, 3.0])"), TEXT(R"("location_cm": [1.0, 2.0])")),
	       TEXT("bsp.location_cm: expected 3 numbers"));
	Expect(TEXT("[]"), TEXT("not a JSON object"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FL2TileManifestRealTest, "L2Import.Core.TileManifest.Real",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Every tile.json S3 wrote parses (skipped without L2UE_WORKSPACE). */
bool FL2TileManifestRealTest::RunTest(const FString& Parameters)
{
	const FString Workspace = FPlatformMisc::GetEnvironmentVariable(TEXT("L2UE_WORKSPACE"));
	if (Workspace.IsEmpty())
	{
		AddInfo(TEXT("L2UE_WORKSPACE not set: skipped"));
		return true;
	}
	TArray<FString> Files;
	IFileManager::Get().FindFilesRecursive(Files, *(Workspace / TEXT("20_normalized/World/Tiles")), TEXT("tile.json"), true,
	                                       false);
	int32 Placements = 0;
	for (const FString& File : Files)
	{
		const auto Tile = LoadTileManifest(File);
		if (Tile.HasError())
		{
			AddError(Tile.GetError());
			continue;
		}
		TestEqual(File + TEXT(": the folder names the tile"), Tile.GetValue().Tile, FPaths::GetCleanFilename(FPaths::GetPath(File)));
		Placements += Tile.GetValue().Placements.Num();
	}
	AddInfo(FString::Printf(TEXT("%d tiles, %d placements"), Files.Num(), Placements));
	return true;
}

#endif
