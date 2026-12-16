// One object end to end in memory: textures → material instances → meshes, and re-import in place.
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "HAL/FileManager.h"
#include "L2ImportReport.h"
#include "L2MasterMaterials.h"
#include "L2Metadata.h"
#include "L2ObjectImporter.h"
#include "MaterialEditingLibrary.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "L2TestWorkspace.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
using L2TestWorkspace::MakeWorkspace;
const TCHAR* Rel = L2TestWorkspace::BoxRel;
const TCHAR* Root = TEXT("/Temp/L2ImportTests/Content");
const TCHAR* Folder = TEXT("/Temp/L2ImportTests/Content/L2/Environment/Props/Test/Box");

template <typename T>
T* Find(const FString& Path)
{
	return FindObject<T>(nullptr, *(Path + TEXT(".") + FPaths::GetBaseFilename(Path)));
}
} // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FL2ObjectImportTest, "L2Import.Assets.Object",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FL2ObjectImportTest::RunTest(const FString& Parameters)
{
	FL2MasterMaterials Masters(TEXT("/Temp/L2ImportTests/Masters"));
	FL2ObjectImporter Importer(MakeWorkspace(TEXT("L2ObjectWs"), TEXT("masked")), Root, Masters);
	TArray<UPackage*> Packages;
	const FL2ObjectResult First = Importer.Import(Rel, Packages);
	for (const FString& E : First.Errors)
	{
		AddError(E);
	}
	TestTrue(TEXT("ok"), First.Ok());
	TestEqual(TEXT("assets"), First.Assets,
	          TArray<FString>{FString(Folder) + TEXT("/Textures/T_wall"), FString(Folder) + TEXT("/Materials/MI_wall"),
	                          FString(Folder) + TEXT("/Materials/MI_grey"), FString(Folder) + TEXT("/Meshes/SM_Box"),
	                          FString(Folder) + TEXT("/Meshes/SM_Box_LOD")});
	TestEqual(TEXT("one package per asset"), Packages.Num(), 5);
	TestEqual(TEXT("bounds of both meshes"), First.Meshes.Num(), 2);
	TestEqual(TEXT("sections"), First.Meshes[0].Sections, 3);
	TestTrue(TEXT("approximations are warnings"),
	         First.Warnings.Contains(TEXT("MI_wall: Shader Box_T.wall: Darken drawn as Modulate")));
	TestFalse(TEXT("the box is not inside out"),
	          First.Warnings.ContainsByPredicate([](const FString& W) { return W.Contains(TEXT("inside out")); }));

	UMaterialInstanceConstant* Wall = Find<UMaterialInstanceConstant>(FString(Folder) + TEXT("/Materials/MI_wall"));
	if (!TestNotNull(TEXT("MI_wall"), Wall))
	{
		return false;
	}
	FString Error;
	TestTrue(TEXT("parent masked"), Wall->Parent == Masters.Get(EL2MaterialKind::Masked, Error));
	TestTrue(TEXT("two sided"), Wall->BasePropertyOverrides.bOverride_TwoSided && Wall->BasePropertyOverrides.TwoSided);
	TestTrue(TEXT("cutoff"), Wall->BasePropertyOverrides.bOverride_OpacityMaskClipValue &&
	                             FMath::IsNearlyEqual(Wall->BasePropertyOverrides.OpacityMaskClipValue, 0.25f));
	UTexture2D* T = Find<UTexture2D>(FString(Folder) + TEXT("/Textures/T_wall"));
	TestTrue(TEXT("base colour"), UMaterialEditingLibrary::GetMaterialInstanceTextureParameterValue(Wall, L2MasterParams::BaseColor) == T);
	TestTrue(TEXT("opacity"), UMaterialEditingLibrary::GetMaterialInstanceTextureParameterValue(Wall, L2MasterParams::Opacity) == T);
	TestTrue(TEXT("emissive switch"), UMaterialEditingLibrary::GetMaterialInstanceStaticSwitchParameterValue(Wall, L2MasterParams::HasEmissive));
	TestEqual(TEXT("uv"), UMaterialEditingLibrary::GetMaterialInstanceVectorParameterValue(Wall, L2MasterParams::UVScaleOffset),
	          FLinearColor(2.f, 1.f, 0.f, 0.25f));
	TestEqual(TEXT("flipbook"), UMaterialEditingLibrary::GetMaterialInstanceVectorParameterValue(Wall, L2MasterParams::Flipbook),
	          FLinearColor(4.f, 4.f, 16.f, 30.f));
	TestEqual(TEXT("pan"), UMaterialEditingLibrary::GetMaterialInstanceVectorParameterValue(Wall, L2MasterParams::UVPan),
	          FLinearColor(0.5f, 0.f, 0.f, 0.f));
	TestEqual(TEXT("approximation metadata"), L2Metadata::Get(Wall, L2Metadata::Approximations),
	          FString(TEXT("Shader Box_T.wall: Darken drawn as Modulate")));

	UMaterialInstanceConstant* Grey = Find<UMaterialInstanceConstant>(FString(Folder) + TEXT("/Materials/MI_grey"));
	TestEqual(TEXT("stand-in is grey"), UMaterialEditingLibrary::GetMaterialInstanceVectorParameterValue(Grey, L2MasterParams::BaseColorTint),
	          FLinearColor(0.5f, 0.5f, 0.5f, 1.f));

	UStaticMesh* Box = Find<UStaticMesh>(FString(Folder) + TEXT("/Meshes/SM_Box"));
	if (!TestNotNull(TEXT("SM_Box"), Box))
	{
		return false;
	}
	TestTrue(TEXT("slot 0 = MI_wall"), Box->GetMaterial(0) == Wall);
	TestTrue(TEXT("empty slot = invisible master"), Box->GetMaterial(1) == Masters.Get(EL2MaterialKind::Invisible, Error));
	TestTrue(TEXT("slot 2 = MI_grey"), Box->GetMaterial(2) == Grey);
	TestEqual(TEXT("empty slot keeps geometry"), Box->GetRenderData()->LODResources[0].Sections[1].NumTriangles, 1u);
	TestFalse(TEXT("empty slot casts no shadow"), Box->GetRenderData()->LODResources[0].Sections[1].bCastShadow);

	// Re-import with the kind changed: same assets, re-parented, opacity cleared, no "_1".
	FL2ObjectImporter Again(MakeWorkspace(TEXT("L2ObjectWs"), TEXT("opaque")), Root, Masters);
	TArray<UPackage*> Packages2;
	const FL2ObjectResult Second = Again.Import(Rel, Packages2);
	TestTrue(TEXT("second ok"), Second.Ok());
	TestTrue(TEXT("same MI"), Find<UMaterialInstanceConstant>(FString(Folder) + TEXT("/Materials/MI_wall")) == Wall);
	TestTrue(TEXT("re-parented"), Wall->Parent == Masters.Get(EL2MaterialKind::Opaque, Error));
	TestNull(TEXT("opacity cleared"), UMaterialEditingLibrary::GetMaterialInstanceTextureParameterValue(Wall, L2MasterParams::Opacity));
	TestFalse(TEXT("cutoff override cleared"), Wall->BasePropertyOverrides.bOverride_OpacityMaskClipValue);
	TestNull(TEXT("no _1 mesh"), Find<UStaticMesh>(FString(Folder) + TEXT("/Meshes/SM_Box_1")));
	TestTrue(TEXT("same mesh"), Find<UStaticMesh>(FString(Folder) + TEXT("/Meshes/SM_Box")) == Box);

	// A missing PNG fails the object with a message naming it, and nothing is listed as imported.
	FL2ObjectImporter Broken(MakeWorkspace(TEXT("L2ObjectWs"), TEXT("masked"), TEXT("10_raw/Box_T/Texture/gone.png")), Root, Masters);
	TArray<UPackage*> Packages3;
	const FL2ObjectResult Third = Broken.Import(Rel, Packages3);
	TestFalse(TEXT("broken fails"), Third.Ok());
	TestTrue(TEXT("names the png"), Third.Errors.Num() == 1 && Third.Errors[0].Contains(TEXT("gone.png")));
	TestTrue(TEXT("touched packages returned for release"), Packages3.Num() >= 1);
	TestEqual(TEXT("no assets listed"), Third.Assets.Num(), 0);

	// A bad object.json path fails cleanly.
	TArray<UPackage*> Packages4;
	const FL2ObjectResult Fourth = Importer.Import(TEXT("20_normalized/Environment/Props/Test/Nope/object.json"), Packages4);
	TestTrue(TEXT("unreadable manifest"), !Fourth.Ok() && Fourth.Errors[0].Contains(TEXT("cannot read")));
	return true;
}

#endif
