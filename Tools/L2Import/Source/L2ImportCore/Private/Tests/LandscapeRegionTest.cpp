// Landscape region parsing (schemas/landscape-region.schema.json v1, written by S4w landscape_build).
#include "L2LandscapeRegion.h"
#include "Algo/Count.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
const TCHAR* ValidRegion = TEXT(R"({
  "schema_version": "1", "tile": "17_25", "source_tile": "20_normalized/World/Tiles/17_25/tile.json",
  "scale_cm_per_unit": 4.0,
  "landscape": {"location_cm": [1300992.0, -1048576.0, 2000.0], "rotation_deg": [0.0, 90.0, 0.0],
                "scale": [512.0, 512.0, 152.0], "quads": [4590, 4845], "component_quads": 255,
                "sections_per_component": 1},
  "first_vertex": [3840, 3053], "vertices": [257, 257], "heights": "heights.r16",
  "height_rounding_cm": 0.4176, "snapped_cm": [0.0, 0.0], "holes": "holes.u8",
  "seam_owners": {"east": "18_25", "north": null, "north_east": "18_26"},
  "layers": [{"name": "T_sland_SL_C_ca98f5", "texture": "T_sland.SL_C", "texture_png": "10_raw/T_sland/Texture/SL_C.png",
              "u_scale": 1.5, "v_scale": 1.5, "u_pan": 0.0, "v_pan": 0.0, "texture_rotation": 0.0,
              "texture_map_axis": 0, "layer_scale": [32.0, 32.0, 76.0], "weights": "weights/T_sland_SL_C_ca98f5.u8"}],
  "skipped_layers": ["slot 10"], "weight_loss_mean": 0.03, "weight_loss_max": 0.9375,
  "turned": "turned.json", "turned_quads": 4643, "turned_over_tolerance": 1492
})");

FString Replace(const FString& From, const FString& To)
{
	FString Json = ValidRegion;
	Json.ReplaceInline(*From, *To, ESearchCase::CaseSensitive);
	return Json;
}
} // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FL2LandscapeRegionParseTest, "L2Import.Core.LandscapeRegion.Parse",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FL2LandscapeRegionParseTest::RunTest(const FString& Parameters)
{
	const TValueOrError<FL2LandscapeRegion, FString> Parsed = ParseLandscapeRegion(ValidRegion);
	if (!Parsed.HasValue())
	{
		AddError(Parsed.GetError());
		return false;
	}
	const FL2LandscapeRegion& R = Parsed.GetValue();
	TestEqual(TEXT("tile"), R.Tile, FString(TEXT("17_25")));
	TestEqual(TEXT("location"), R.Landscape.LocationCm, FVector(1300992.0, -1048576.0, 2000.0));
	TestEqual(TEXT("rotation is pitch, yaw, roll"), R.Landscape.Rotation, FRotator(0.0, 90.0, 0.0));
	TestEqual(TEXT("scale"), R.Landscape.Scale, FVector(512.0, 512.0, 152.0));
	TestEqual(TEXT("quads"), R.Landscape.Quads, FIntPoint(4590, 4845));
	TestEqual(TEXT("component quads"), R.Landscape.ComponentQuads, 255);
	TestEqual(TEXT("first vertex"), R.FirstVertex, FIntPoint(3840, 3053));
	TestEqual(TEXT("vertices"), R.Vertices, FIntPoint(257, 257));
	TestEqual(TEXT("turned quads"), R.TurnedQuads, 4643);
	TestEqual(TEXT("one layer"), R.Layers.Num(), 1);
	if (R.Layers.Num() == 1)
	{
		const FL2RegionLayer& L = R.Layers[0];
		TestEqual(TEXT("layer name"), L.Name, FString(TEXT("T_sland_SL_C_ca98f5")));
		TestEqual(TEXT("layer png"), L.TexturePng, FString(TEXT("10_raw/T_sland/Texture/SL_C.png")));
		TestEqual(TEXT("u scale"), L.UScale, 1.5);
		TestEqual(TEXT("layer scale"), L.LayerScale, FVector(32.0, 32.0, 76.0));
		TestEqual(TEXT("map axis"), L.TextureMapAxis, 0);
		TestEqual(TEXT("weights"), L.Weights, FString(TEXT("weights/T_sland_SL_C_ca98f5.u8")));
	}
	TestTrue(TEXT("the same frame compares equal"), R.Landscape == Parsed.GetValue().Landscape);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FL2LandscapeRegionRejectTest, "L2Import.Core.LandscapeRegion.Reject",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FL2LandscapeRegionRejectTest::RunTest(const FString& Parameters)
{
	const auto Expect = [this](const FString& Json, const FString& Error)
	{
		const TValueOrError<FL2LandscapeRegion, FString> Parsed = ParseLandscapeRegion(Json);
		if (Parsed.HasValue())
		{
			AddError(FString::Printf(TEXT("accepted, expected \"%s\""), *Error));
			return;
		}
		TestEqual(Error, Parsed.GetError(), Error);
	};
	Expect(Replace(TEXT(R"("schema_version": "1")"), TEXT(R"("schema_version": "2")")),
	       TEXT(R"(schema_version: expected "1", got "2")"));
	Expect(Replace(TEXT(R"("tile": "17_25")"), TEXT(R"("tile": "17_25", "extra": 1)")), TEXT("extra: unknown field"));
	Expect(Replace(TEXT(R"("vertices": [257, 257])"), TEXT(R"("vertices": [257])")),
	       TEXT("vertices: expected 2 numbers"));
	Expect(Replace(TEXT(R"("vertices": [257, 257])"), TEXT(R"("vertices": [257, 0])")),
	       TEXT("vertices: must be >= 2"));
	Expect(Replace(TEXT(R"("first_vertex": [3840, 3053])"), TEXT(R"("first_vertex": [3840.5, 3053])")),
	       TEXT("first_vertex[0]: not an integer"));
	Expect(Replace(TEXT(R"("first_vertex": [3840, 3053])"), TEXT(R"("first_vertex": [4500, 3053])")),
	       TEXT("first_vertex: the region leaves the Landscape (4590 x 4845 quads)"));
	Expect(Replace(TEXT(R"("component_quads": 255)"), TEXT(R"("component_quads": 256)")),
	       TEXT("landscape.component_quads: must be 7, 15, 31, 63, 127 or 255"));
	Expect(Replace(TEXT(R"("name": "T_sland_SL_C_ca98f5")"), TEXT(R"("name": "T sland")")),
	       TEXT("layers[0].name: only A-Z a-z 0-9 _ allowed"));
	Expect(Replace(TEXT(R"("weights": "weights/T_sland_SL_C_ca98f5.u8")"), TEXT(R"("weights": "../x.u8")")),
	       TEXT("layers[0].weights: must stay inside the region's folder"));
	Expect(TEXT("[]"), TEXT("not a JSON object"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FL2TurnedQuadsTest, "L2Import.Core.LandscapeRegion.Turned",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FL2TurnedQuadsTest::RunTest(const FString& Parameters)
{
	const FL2LandscapeRegion Region = ParseLandscapeRegion(ValidRegion).GetValue(); // quads i 3840..4095, j 3053..3308
	const FString Valid = TEXT(R"({"schema_version": "1", "tile": "17_25", "quads": [
	    {"x": 51, "y": 37, "i": 3877, "j": 3257, "difference_cm": 2.375},
	    {"x": 52, "y": 37, "i": 3877, "j": 3256, "difference_cm": 30.2812}]})");
	const auto Parsed = ParseTurnedQuads(Valid, Region);
	if (!Parsed.HasValue())
	{
		AddError(Parsed.GetError());
		return false;
	}
	TestEqual(TEXT("two quads"), Parsed.GetValue().Num(), 2);
	if (Parsed.GetValue().Num() == 2)
	{
		TestEqual(TEXT("the Landscape quad"), Parsed.GetValue()[1].Quad, FIntPoint(3877, 3256));
		TestEqual(TEXT("its difference"), Parsed.GetValue()[1].DifferenceCm, 30.2812);
	}
	const auto Expect = [&](const FString& From, const FString& To, const FString& Error)
	{
		const auto Bad = ParseTurnedQuads(Valid.Replace(*From, *To, ESearchCase::CaseSensitive), Region);
		if (Bad.HasValue())
		{
			AddError(FString::Printf(TEXT("accepted, expected \"%s\""), *Error));
			return;
		}
		TestEqual(Error, Bad.GetError(), Error);
	};
	Expect(TEXT(R"("tile": "17_25")"), TEXT(R"("tile": "17_24")"), TEXT("tile: 17_24, the region is 17_25's"));
	Expect(TEXT(R"("i": 3877, "j": 3257)"), TEXT(R"("i": 4096, "j": 3257)"), TEXT("quads[0]: (4096, 3257) is outside the region"));
	Expect(TEXT(R"("difference_cm": 2.375)"), TEXT(R"("difference_cm": -1)"), TEXT("quads[0].difference_cm: must be >= 0"));
	Expect(TEXT(R"("x": 51, )"), TEXT(R"("x": 51, "z": 0, )"), TEXT("quads[0].z: unknown field"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FL2LandscapeRegionRealTest, "L2Import.Core.LandscapeRegion.Real",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Every region.json S4w wrote parses, and all describe the same Landscape (skipped without L2UE_WORKSPACE). */
bool FL2LandscapeRegionRealTest::RunTest(const FString& Parameters)
{
	const FString Workspace = FPlatformMisc::GetEnvironmentVariable(TEXT("L2UE_WORKSPACE"));
	if (Workspace.IsEmpty())
	{
		AddInfo(TEXT("L2UE_WORKSPACE not set: skipped"));
		return true;
	}
	TArray<FString> Files;
	IFileManager::Get().FindFilesRecursive(Files, *(Workspace / TEXT("20_normalized/World/Landscape")), TEXT("region.json"),
	                                       true, false);
	TOptional<FL2LandscapeLayout> First;
	for (const FString& File : Files)
	{
		const auto Region = LoadLandscapeRegion(File);
		if (Region.HasError())
		{
			AddError(Region.GetError());
			continue;
		}
		if (!First)
		{
			First = Region.GetValue().Landscape;
		}
		else if (!(*First == Region.GetValue().Landscape))
		{
			AddError(FString::Printf(TEXT("%s: another Landscape: %s"), *File, *Region.GetValue().Landscape.Describe()));
		}
		const auto Turned = LoadTurnedQuads(FPaths::GetPath(File) / Region.GetValue().Turned, Region.GetValue());
		if (Turned.HasError())
		{
			AddError(Turned.GetError());
		}
		else
		{
			const int32 Over = Algo::CountIf(Turned.GetValue(), [](const FL2TurnedQuad& Q) { return Q.DifferenceCm > L2Landscape::PatchToleranceCm; });
			TestEqual(File + TEXT(": turned quads as counted"), Turned.GetValue().Num(), Region.GetValue().TurnedQuads);
			TestEqual(File + TEXT(": over tolerance as counted"), Over, Region.GetValue().TurnedOverTolerance);
		}
	}
	AddInfo(FString::Printf(TEXT("%d regions"), Files.Num()));
	return true;
}

#endif
