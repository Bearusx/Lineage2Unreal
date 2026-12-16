// Object manifest parsing (schemas/object-manifest.schema.json v1).
#include "L2ObjectManifest.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
const TCHAR* ValidManifest = TEXT(R"({
  "schema_version": "1",
  "object": "SI_H03",
  "category": "Buildings",
  "area": "TalkingIsland",
  "source_package": "SI_V_S",
  "scale_cm_per_unit": 4.0,
  "source_frame": "umodel_gltf_yup_m100",
  "meshes": [{"name": "SI_H03", "ue_name": "SM_SI_H03", "gltf": "10_raw/SI_V_S/StaticMesh/SI_H03.gltf",
              "slots": [{"index": 0, "material": "MI_wall", "collision": true},
                        {"index": 1, "material": null, "collision": false}]}],
  "materials": [{"ue_name": "MI_wall", "source": "SI_V_T.wall", "kind": "masked", "two_sided": true,
                 "alpha_cutoff": 0.5, "base_color": {"texture": "T_wall", "channel": "rgb"},
                 "opacity": {"texture": "T_wall", "channel": "a"}, "emissive": null, "emissive_mask": null,
                 "uv": {"pan_u": 0.1, "pan_v": 0.0, "scale_u": 1.0, "scale_v": 2.0, "offset_u": 0.0, "offset_v": 0.5},
                 "approximations": ["Shader X: Darken drawn as Modulate"]}],
  "textures": [{"ue_name": "T_wall", "source": "SI_V_T.wall", "png": "10_raw/SI_V_T/Texture/wall.png",
                "srgb": true, "clamp_u": false, "clamp_v": true}]
})");

FString Replace(const FString& From, const FString& To)
{
	FString Json = ValidManifest;
	Json.ReplaceInline(*From, *To, ESearchCase::CaseSensitive);
	return Json;
}
} // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FL2ManifestParseTest, "L2Import.Core.Manifest.Parse",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FL2ManifestParseTest::RunTest(const FString& Parameters)
{
	const TValueOrError<FL2ObjectManifest, FString> Result = ParseObjectManifest(ValidManifest);
	if (!TestTrue(TEXT("parses"), Result.HasValue()))
	{
		AddError(Result.GetError());
		return false;
	}
	const FL2ObjectManifest& M = Result.GetValue();
	TestEqual(TEXT("object"), M.Object, TEXT("SI_H03"));
	TestEqual(TEXT("category"), M.Category, TEXT("Buildings"));
	TestEqual(TEXT("scale"), M.ScaleCmPerUnit, 4.0);
	TestEqual(TEXT("one mesh"), M.Meshes.Num(), 1);
	TestEqual(TEXT("two slots"), M.Meshes[0].Slots.Num(), 2);
	TestEqual(TEXT("slot 0 material"), M.Meshes[0].Slots[0].Material.Get(TEXT("")), TEXT("MI_wall"));
	TestFalse(TEXT("slot 1 empty"), M.Meshes[0].Slots[1].Material.IsSet());
	TestFalse(TEXT("slot 1 no collision"), M.Meshes[0].Slots[1].bCollision);
	const FL2MaterialInstance& Mi = M.Materials[0];
	TestTrue(TEXT("kind"), Mi.Kind == EL2MaterialKind::Masked);
	TestEqual(TEXT("cutoff"), Mi.AlphaCutoff.Get(-1.f), 0.5f);
	TestTrue(TEXT("opacity alpha"), Mi.Opacity.IsSet() && Mi.Opacity->Channel == EL2Channel::A);
	TestFalse(TEXT("no emissive"), Mi.Emissive.IsSet());
	TestTrue(TEXT("uv"), Mi.Uv.IsSet() && Mi.Uv->ScaleV == 2.f && Mi.Uv->OffsetV == 0.5f);
	TestEqual(TEXT("approximations"), Mi.Approximations.Num(), 1);
	TestTrue(TEXT("texture clamp"), M.Textures[0].bClampV && !M.Textures[0].bClampU && M.Textures[0].bSrgb);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FL2ManifestFlipbookTest, "L2Import.Core.Manifest.Flipbook",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FL2ManifestFlipbookTest::RunTest(const FString& Parameters)
{
	const FString Notes = TEXT("\"approximations\": [\"Shader X: Darken drawn as Modulate\"]");
	const auto With = [&](const TCHAR* Flipbook) { return Replace(Notes, Notes + TEXT(", \"flipbook\": ") + Flipbook); };
	const TValueOrError<FL2ObjectManifest, FString> Animated =
		ParseObjectManifest(With(TEXT("{\"columns\": 4, \"rows\": 4, \"frames\": 16, \"fps\": 30.0}")));
	if (!TestTrue(TEXT("parses"), Animated.HasValue()))
	{
		AddError(Animated.GetError());
		return false;
	}
	const TOptional<FL2Flipbook>& F = Animated.GetValue().Materials[0].Flipbook;
	TestTrue(TEXT("flipbook"), F.IsSet() && F->Columns == 4 && F->Rows == 4 && F->Frames == 16 && F->Fps == 30.f);
	const TValueOrError<FL2ObjectManifest, FString> Null = ParseObjectManifest(With(TEXT("null")));
	TestTrue(TEXT("null: none"), Null.HasValue() && !Null.GetValue().Materials[0].Flipbook.IsSet());
	TestFalse(TEXT("absent: none"), ParseObjectManifest(ValidManifest).GetValue().Materials[0].Flipbook.IsSet());
	for (const TCHAR* Bad : {TEXT("{\"columns\": 4, \"rows\": 4, \"frames\": 1, \"fps\": 30.0}"),
	                         TEXT("{\"columns\": 2, \"rows\": 2, \"frames\": 5, \"fps\": 30.0}"),
	                         TEXT("{\"columns\": 4, \"rows\": 4, \"frames\": 16, \"fps\": 0.0}"),
	                         TEXT("{\"columns\": 4, \"rows\": 4, \"frames\": 16}")})
	{
		TestTrue(FString::Printf(TEXT("rejects %s"), Bad), ParseObjectManifest(With(Bad)).HasError());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FL2ManifestRejectTest, "L2Import.Core.Manifest.Reject",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FL2ManifestRejectTest::RunTest(const FString& Parameters)
{
	auto ErrorOf = [](const FString& Json) {
		const TValueOrError<FL2ObjectManifest, FString> R = ParseObjectManifest(Json);
		return R.HasError() ? R.GetError() : FString(TEXT("<parsed>"));
	};
	TestEqual(TEXT("version"), ErrorOf(Replace(TEXT("\"schema_version\": \"1\""), TEXT("\"schema_version\": \"2\""))),
	          TEXT("schema_version: expected \"1\", got \"2\""));
	TestEqual(TEXT("frame"), ErrorOf(Replace(TEXT("umodel_gltf_yup_m100"), TEXT("zup"))),
	          TEXT("source_frame: expected \"umodel_gltf_yup_m100\", got \"zup\""));
	TestEqual(TEXT("kind"), ErrorOf(Replace(TEXT("\"masked\""), TEXT("\"glow\""))),
	          TEXT("materials[0].kind: unknown \"glow\""));
	TestEqual(TEXT("missing"), ErrorOf(Replace(TEXT("\"area\": \"TalkingIsland\","), TEXT(""))),
	          TEXT("area: missing"));
	TestEqual(TEXT("type"), ErrorOf(Replace(TEXT("\"collision\": true"), TEXT("\"collision\": 1"))),
	          TEXT("meshes[0].slots[0].collision: not a boolean"));
	TestEqual(TEXT("scale"), ErrorOf(Replace(TEXT("4.0"), TEXT("0"))), TEXT("scale_cm_per_unit: must be > 0"));
	TestEqual(TEXT("slot order"), ErrorOf(Replace(TEXT("\"index\": 1"), TEXT("\"index\": 3"))),
	          TEXT("meshes[0].slots[1].index: expected 1, got 3"));
	TestEqual(TEXT("unknown MI"), ErrorOf(Replace(TEXT("\"material\": \"MI_wall\""), TEXT("\"material\": \"MI_x\""))),
	          TEXT("meshes[0].slots[0].material: no material MI_x"));
	TestEqual(TEXT("unknown T"), ErrorOf(Replace(TEXT("\"texture\": \"T_wall\", \"channel\": \"rgb\""),
	                                             TEXT("\"texture\": \"T_x\", \"channel\": \"rgb\""))),
	          TEXT("materials[0].base_color.texture: no texture T_x"));
	TestEqual(TEXT("not json"), ErrorOf(TEXT("{")), TEXT("not a JSON object"));
	return true;
}

#endif

#if WITH_DEV_AUTOMATION_TESTS
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "L2AssetPaths.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FL2ManifestRealTest, "L2Import.Core.Manifest.Real",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Every object.json S3 wrote parses and has valid UE paths (skipped without L2UE_WORKSPACE). */
bool FL2ManifestRealTest::RunTest(const FString& Parameters)
{
	const FString Workspace = FPlatformMisc::GetEnvironmentVariable(TEXT("L2UE_WORKSPACE"));
	if (Workspace.IsEmpty())
	{
		AddInfo(TEXT("L2UE_WORKSPACE not set: skipped"));
		return true;
	}
	TArray<FString> Files;
	IFileManager::Get().FindFilesRecursive(Files, *(Workspace / TEXT("20_normalized/Environment")), TEXT("object.json"),
	                                       true, false);
	TestTrue(TEXT("some objects"), Files.Num() > 0);
	for (const FString& File : Files)
	{
		const auto Manifest = LoadObjectManifest(File);
		if (Manifest.HasError())
		{
			AddError(Manifest.GetError());
			continue;
		}
		FString Rel = File;
		FPaths::MakePathRelativeTo(Rel, *(Workspace / TEXT("")));
		const auto Paths = FL2ObjectPaths::FromManifestPath(Rel);
		if (Paths.HasError())
		{
			AddError(Paths.GetError());
		}
	}
	AddInfo(FString::Printf(TEXT("%d objects"), Files.Num()));
	return true;
}
#endif
