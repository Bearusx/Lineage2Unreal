#include "L2TestWorkspace.h"

#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "TestGltf.h"

namespace L2TestWorkspace
{
namespace
{
FString ObjectJson(const TCHAR* Kind, const TCHAR* Png)
{
	return FString::Printf(TEXT(R"({
  "schema_version": "1", "object": "Box", "category": "Props", "area": "Test", "source_package": "Box_S",
  "scale_cm_per_unit": 4.0, "source_frame": "umodel_gltf_yup_m100",
  "meshes": [
    {"name": "Box", "ue_name": "SM_Box", "gltf": "10_raw/Box_S/StaticMesh/Box.gltf",
     "slots": [{"index": 0, "material": "MI_wall", "collision": true},
               {"index": 1, "material": null, "collision": true},
               {"index": 2, "material": "MI_grey", "collision": false}]},
    {"name": "Box_LOD", "ue_name": "SM_Box_LOD", "gltf": "10_raw/Box_S/StaticMesh/Box_LOD.gltf",
     "slots": [{"index": 0, "material": "MI_wall", "collision": true}]}],
  "materials": [
    {"ue_name": "MI_wall", "source": "Box_T.wall", "kind": "%s", "two_sided": true, "alpha_cutoff": 0.25,
     "base_color": {"texture": "T_wall", "channel": "rgb"}, "opacity": {"texture": "T_wall", "channel": "a"},
     "emissive": {"texture": "T_wall", "channel": "rgb"}, "emissive_mask": null,
     "uv": {"pan_u": 0.5, "pan_v": 0.0, "scale_u": 2.0, "scale_v": 1.0, "offset_u": 0.0, "offset_v": 0.25},
     "approximations": ["Shader Box_T.wall: Darken drawn as Modulate"],
     "flipbook": {"columns": 4, "rows": 4, "frames": 16, "fps": 30.0}},
    {"ue_name": "MI_grey", "source": "Box_T.gone", "kind": "opaque", "two_sided": false, "alpha_cutoff": null,
     "base_color": null, "opacity": null, "emissive": null, "emissive_mask": null, "uv": null,
     "approximations": ["Box_T.gone: no texture found, neutral stand-in"]}],
  "textures": [{"ue_name": "T_wall", "source": "Box_T.wall", "png": "%s", "srgb": true, "clamp_u": false, "clamp_v": false}]
})"), Kind, Png);
}

} // namespace

FString MakeWorkspace(const TCHAR* Name, const TCHAR* Kind, const TCHAR* Png)
{
	const FString Ws = FPaths::ConvertRelativePathToFull(FPaths::AutomationTransientDir() / Name);
	// facing +Y, its normal's way (glTF front faces are counter-clockwise)
	const L2TestGltf::FTriangle Tri = {{FVector3f(0.f, 0.f, 0.f), FVector3f(0.f, 0.f, 1.f), FVector3f(1.f, 0.f, 0.f)},
	                                   FVector3f(0.f, 1.f, 0.f)};
	L2TestGltf::Write(Ws / TEXT("10_raw/Box_S/StaticMesh/Box.gltf"),
	                  {{TEXT("wall"), {Tri}}, {TEXT("dummy_material_1"), {Tri}}, {TEXT("gone"), {Tri}}});
	L2TestGltf::Write(Ws / TEXT("10_raw/Box_S/StaticMesh/Box_LOD.gltf"), {{TEXT("wall"), {Tri}}});
	L2TestGltf::WritePng(Ws / TEXT("10_raw/Box_T/Texture/wall.png"), FColor(10, 20, 30, 128));
	FFileHelper::SaveStringToFile(ObjectJson(Kind, Png), *(Ws / BoxRel));
	return Ws;
}
} // namespace L2TestWorkspace
