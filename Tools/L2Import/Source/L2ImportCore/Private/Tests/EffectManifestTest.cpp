// Effect parsing (schemas/effect.schema.json v1, written by S3 normalize_world).
#include "L2EffectManifest.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
const TCHAR* ValidEffect = TEXT(R"({
  "schema_version": "1", "name": "FX_Fire_Default_Flame01", "source": "Default_Flame01: a flame card",
  "emitters": [
    {"name": "Flame", "texture_png": "20_normalized/Flipbooks/FX_E_T/Flameset/de_fire_0000.png", "blend": "additive",
     "sub_uv": {"columns": 4, "rows": 4, "frames": 16, "mode": "loop", "fps": 30.0},
     "rate_per_s": 18.0, "lifetime_s": [0.55, 0.85], "location_cm": [0.0, 0.0, 80.0], "box_cm": [27.0, 27.0, 18.0],
     "velocity_min_cm_s": [-18.0, -18.0, 112.0], "velocity_max_cm_s": [18.0, 18.0, 224.0],
     "acceleration_cm_s2": [0.0, 0.0, 0.0], "size_cm": [157.0, 224.0],
     "size_over_life": [[0.0, 0.7], [0.3, 1.0], [1.0, 0.45]],
     "color_over_life": [[0.0, 2.0, 2.0, 2.0, 0.0], [0.15, 2.0, 2.0, 2.0, 1.0], [1.0, 1.6, 1.0, 0.6, 0.0]],
     "rotation_deg": [-12.0, 12.0], "spin_deg_s": [-10.0, 10.0]},
    {"name": "Smoke", "texture_png": "10_raw/FX_E_T/Texture/smoke/small_smoke4.png", "blend": "translucent",
     "sub_uv": null, "rate_per_s": 3.0, "lifetime_s": [2.5, 3.5], "location_cm": [0.0, 0.0, 300.0],
     "box_cm": [0.0, 0.0, 0.0], "velocity_min_cm_s": [0.0, 0.0, 10.0], "velocity_max_cm_s": [0.0, 0.0, 20.0],
     "acceleration_cm_s2": [0.0, 0.0, -5.0], "size_cm": [100.0, 150.0], "size_over_life": [[0.0, 0.6], [1.0, 2.5]],
     "color_over_life": [[0.0, 0.3, 0.3, 0.3, 0.0], [1.0, 0.3, 0.3, 0.3, 0.0]],
     "rotation_deg": [0.0, 360.0], "spin_deg_s": [-25.0, 25.0]}],
  "notes": ["a note"]
})");

FString Replace(const FString& From, const FString& To)
{
	FString Json = ValidEffect;
	Json.ReplaceInline(*From, *To, ESearchCase::CaseSensitive);
	return Json;
}
} // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FL2EffectManifestTest, "L2Import.Core.EffectManifest",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FL2EffectManifestTest::RunTest(const FString& Parameters)
{
	const auto Parsed = ParseEffect(ValidEffect);
	if (!TestTrue(TEXT("parses"), Parsed.HasValue()))
	{
		AddError(Parsed.GetError());
		return false;
	}
	const FL2Effect& E = Parsed.GetValue();
	TestEqual(TEXT("name"), E.Name, FString(TEXT("FX_Fire_Default_Flame01")));
	TestEqual(TEXT("notes"), E.Notes.Num(), 1);
	TestEqual(TEXT("no warmup by default"), E.WarmupS, 0.f);
	if (!TestEqual(TEXT("two emitters"), E.Emitters.Num(), 2))
	{
		return false;
	}
	const FL2SpriteEmitter& F = E.Emitters[0];
	TestEqual(TEXT("name"), F.Name, FString(TEXT("Flame")));
	TestEqual(TEXT("additive"), F.Blend, EL2SpriteBlend::Additive);
	TestTrue(TEXT("sub-UV"), F.SubUv.IsSet() && F.SubUv->Columns == 4 && F.SubUv->Rows == 4 && F.SubUv->Frames == 16 &&
	                             F.SubUv->Mode == EL2SubUvMode::Loop && F.SubUv->Fps == 30.f && F.SubUv->FirstFrame == 0);
	TestEqual(TEXT("rate"), F.RatePerS, 18.f);
	TestEqual(TEXT("lifetime"), F.LifetimeS, FVector2f(0.55f, 0.85f));
	TestEqual(TEXT("location"), F.LocationCm, FVector(0.0, 0.0, 80.0));
	TestEqual(TEXT("velocity max"), F.VelocityMaxCmS, FVector(18.0, 18.0, 224.0));
	TestEqual(TEXT("size"), F.SizeCm, FVector2f(157.f, 224.f));
	TestEqual(TEXT("size curve"), F.SizeOverLife.Num(), 3);
	TestEqual(TEXT("size curve key"), F.SizeOverLife[1], FVector2f(0.3f, 1.f));
	TestEqual(TEXT("colour curve"), F.ColorOverLife.Num(), 3);
	TestEqual(TEXT("colour key time"), F.ColorOverLife[1].Key, 0.15f);
	TestEqual(TEXT("colour key"), F.ColorOverLife[1].Value, FLinearColor(2.f, 2.f, 2.f, 1.f));
	TestEqual(TEXT("spin"), F.SpinDegS, FVector2f(-10.f, 10.f));
	const FL2SpriteEmitter& S = E.Emitters[1];
	TestEqual(TEXT("translucent"), S.Blend, EL2SpriteBlend::Translucent);
	TestFalse(TEXT("no sub-UV"), S.SubUv.IsSet());
	TestEqual(TEXT("acceleration"), S.AccelerationCmS2, FVector(0.0, 0.0, -5.0));

	// a map Emitter's: one row of a 4x4 sheet over a particle's life, warmed up 7 s
	const FString Row = Replace(TEXT(R"("frames": 16, "mode": "loop", "fps": 30.0})"),
	                            TEXT(R"("frames": 4, "first_frame": 4, "mode": "life"})"))
	                        .Replace(TEXT(R"("notes": ["a note"])"), TEXT(R"("notes": [], "warmup_s": 7.0)"));
	const auto Emitter = ParseEffect(Row);
	if (TestTrue(TEXT("a frame range parses"), Emitter.HasValue()))
	{
		const FL2Effect& M = Emitter.GetValue();
		TestEqual(TEXT("warmup"), M.WarmupS, 7.f);
		TestTrue(TEXT("frames 4..7"), M.Emitters[0].SubUv->FirstFrame == 4 && M.Emitters[0].SubUv->Frames == 4 &&
		                                  M.Emitters[0].SubUv->Mode == EL2SubUvMode::Life);
	}
	else
	{
		AddError(Emitter.GetError());
	}

	const auto Expect = [this](const FString& Json, const TCHAR* Error) {
		const auto R = ParseEffect(Json);
		TestTrue(FString::Printf(TEXT("refused: %s"), Error), R.HasError() && R.GetError().Contains(Error));
		if (R.HasError() && !R.GetError().Contains(Error))
		{
			AddInfo(R.GetError());
		}
	};
	Expect(Replace(TEXT(R"("blend": "additive")"), TEXT(R"("blend": "modulated")")), TEXT("emitters[0].blend"));
	Expect(Replace(TEXT(R"("mode": "loop")"), TEXT(R"("mode": "pingpong")")), TEXT("emitters[0].sub_uv.mode"));
	Expect(Replace(TEXT(R"("rate_per_s": 18.0)"), TEXT(R"("rate_per_s": 0.0)")), TEXT("emitters[0].rate_per_s"));
	Expect(Replace(TEXT(R"("lifetime_s": [0.55, 0.85])"), TEXT(R"("lifetime_s": [0.85, 0.55])")), TEXT("emitters[0].lifetime_s"));
	Expect(Replace(TEXT(R"("size_over_life": [[0.0, 0.7], [0.3, 1.0], [1.0, 0.45]])"), TEXT(R"("size_over_life": [])")),
	       TEXT("emitters[0].size_over_life"));
	Expect(Replace(TEXT(R"([0.3, 1.0], [1.0, 0.45])"), TEXT(R"([1.0, 1.0], [0.3, 0.45])")), TEXT("emitters[0].size_over_life"));
	Expect(Replace(TEXT(R"("name": "Flame")"), TEXT(R"("name": "Fl ame")")), TEXT("emitters[0].name"));
	Expect(Replace(TEXT(R"("schema_version": "1")"), TEXT(R"("schema_version": "2")")), TEXT("schema_version"));
	Expect(Replace(TEXT(R"("notes": ["a note"])"), TEXT(R"("notes": ["a note"], "x": 1)")), TEXT("x"));
	Expect(Replace(TEXT(R"("name": "FX_Fire_Default_Flame01")"), TEXT(R"("name": "Fire")")), TEXT("name"));
	Expect(Replace(TEXT(R"("frames": 16,)"), TEXT(R"("frames": 16, "first_frame": 1,)")), TEXT("emitters[0].sub_uv"));
	Expect(Replace(TEXT(R"("notes": ["a note"])"), TEXT(R"("warmup_s": -1.0)")), TEXT("warmup_s"));
	// Niagara loops wrap over the whole sheet: a loop must play all of it
	Expect(Replace(TEXT(R"("frames": 16,)"), TEXT(R"("frames": 8,)")), TEXT("emitters[0].sub_uv"));
	return true;
}

#endif
