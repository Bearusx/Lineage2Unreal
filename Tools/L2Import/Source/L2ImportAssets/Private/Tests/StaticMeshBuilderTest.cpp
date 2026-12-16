// glTF → mesh description: slot checks, scale, winding (UE's polygon normal vs the file's normals).
#include "Dom/JsonObject.h"
#include "Engine/StaticMesh.h"
#include "Materials/Material.h"
#include "UObject/Package.h"
#include "HAL/PlatformMisc.h"
#include "L2ObjectManifest.h"
#include "L2StaticMeshBuilder.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshOperations.h"
#include "TestGltf.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
FL2ObjectManifest TwoSlotObject()
{
	FL2ObjectManifest O;
	O.Object = TEXT("Box");
	O.ScaleCmPerUnit = 4.0;
	FL2MaterialInstance Wall;
	Wall.UeName = TEXT("MI_wall");
	Wall.Source = TEXT("Pkg_T.Group.wall");
	O.Materials.Add(Wall);
	FL2ObjectMesh& M = O.Meshes.AddDefaulted_GetRef();
	M.Name = TEXT("Box");
	M.UeName = TEXT("SM_Box");
	M.Slots = {{0, FString(TEXT("MI_wall")), true}, {1, TOptional<FString>(), false}};
	return O;
}

L2TestGltf::FTriangle Up(float Z)
{
	// glTF frame (Y up): a triangle in the ground plane facing +Y (UE +Z): glTF's front face is
	// counter-clockwise, (P1 - P0) x (P2 - P0) = (0, 0, 1) x (1, 0, 0) = +Y.
	return {{FVector3f(0.f, Z, 0.f), FVector3f(0.f, Z, 1.f), FVector3f(1.f, Z, 0.f)}, FVector3f(0.f, 1.f, 0.f)};
}

FString TempGltf(const TCHAR* Name)
{
	return FPaths::ConvertRelativePathToFull(FPaths::AutomationTransientDir() / TEXT("L2MeshBuilder") / Name);
}

double AgreeingShare(const FMeshDescription& Desc)
{
	const FL2Winding W = L2StaticMesh::Winding(Desc);
	return W.Measured == 0 ? 0.0 : static_cast<double>(W.Agreeing) / W.Measured;
}
} // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FL2MeshDescribeTest, "L2Import.Assets.Mesh.Describe",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FL2MeshDescribeTest::RunTest(const FString& Parameters)
{
	const FL2ObjectManifest Object = TwoSlotObject();
	const FString Path = TempGltf(TEXT("ok.gltf"));
	TestTrue(TEXT("written"), L2TestGltf::Write(Path, {{TEXT("wall"), {Up(0.f)}}, {TEXT("dummy_material_1"), {Up(1.f)}}}));
	TArray<FString> Warnings;
	auto Desc = L2StaticMesh::Describe(Path, Object, Object.Meshes[0], Warnings);
	if (!TestTrue(TEXT("described"), Desc.HasValue()))
	{
		AddError(Desc.GetError());
		return false;
	}
	const FMeshDescription& D = Desc.GetValue();
	TestEqual(TEXT("two polygon groups"), D.PolygonGroups().Num(), 2);
	TestEqual(TEXT("two triangles"), D.Triangles().Num(), 2);
	const FStaticMeshConstAttributes A(D);
	TestEqual(TEXT("slot names"), A.GetPolygonGroupMaterialSlotNames()[FPolygonGroupID(1)], FName(TEXT("Slot1_Empty")));
	// glTF (1, 1, 0) m → UE (1, 0, 1) × 100 units × 4 cm = (400, 0, 400)
	FBox Box(ForceInit);
	for (const FVertexID V : D.Vertices().GetElementIDs())
	{
		Box += FVector(A.GetVertexPositions()[V]);
	}
	TestEqual(TEXT("bounds min"), Box.Min, FVector(0.0, 0.0, 0.0));
	TestEqual(TEXT("bounds max"), Box.Max, FVector(400.0, 400.0, 400.0));
	TestEqual(TEXT("UVs kept"), A.GetVertexInstanceUVs().GetNumChannels(), 1);
	TestEqual(TEXT("no warnings"), Warnings.Num(), 0);

	auto ErrorOf = [&](const TArray<L2TestGltf::FPrimitive>& Prims) {
		const FString P = TempGltf(TEXT("bad.gltf"));
		L2TestGltf::Write(P, Prims);
		TArray<FString> W;
		const auto R = L2StaticMesh::Describe(P, Object, Object.Meshes[0], W);
		return R.HasError() ? R.GetError().Replace(*P, TEXT("<gltf>")) : FString(TEXT("<described>"));
	};
	TestEqual(TEXT("primitive count"), ErrorOf({{TEXT("wall"), {Up(0.f)}}}), TEXT("<gltf>: 1 primitives for 2 slots"));
	TestEqual(TEXT("slot name"), ErrorOf({{TEXT("roof"), {Up(0.f)}}, {TEXT("dummy_material_1"), {Up(1.f)}}}),
	          TEXT("<gltf>: primitive 0 uses material \"roof\"; slot 0 is MI_wall (Pkg_T.Group.wall), expected \"wall\" or \"dummy_material_0\""));
	TestEqual(TEXT("empty slot name"), ErrorOf({{TEXT("wall"), {Up(0.f)}}, {TEXT("wall"), {Up(1.f)}}}),
	          TEXT("<gltf>: primitive 1 uses material \"wall\"; slot 1 is empty, expected \"dummy_material_1\""));
	TestEqual(TEXT("unreadable"), ErrorOf({}).StartsWith(TEXT("<gltf>: ")), true);

	// A slot with a material that umodel could not load comes as dummy_material_k: kept, with a warning.
	const FString Dummy = TempGltf(TEXT("dummy.gltf"));
	L2TestGltf::Write(Dummy, {{TEXT("dummy_material_0"), {Up(0.f)}}, {TEXT("dummy_material_1"), {Up(1.f)}}});
	TArray<FString> DummyWarnings;
	TestTrue(TEXT("dummy accepted"), L2StaticMesh::Describe(Dummy, Object, Object.Meshes[0], DummyWarnings).HasValue());
	TestEqual(TEXT("dummy warning"), DummyWarnings,
	          TArray<FString>{TEXT("SM_Box: slot 0 (MI_wall) has no material in the glTF (umodel could not load Pkg_T.Group.wall)")});

	// Every import checks the winding (2B M4): a mesh whose triangles face away from their normals
	// would draw inside out, so it gets a warning.
	L2TestGltf::FTriangle Down = Up(0.f);
	Down.Normal = FVector3f(0.f, -1.f, 0.f);
	const FString Inverted = TempGltf(TEXT("inverted.gltf"));
	L2TestGltf::Write(Inverted, {{TEXT("wall"), {Down}}, {TEXT("dummy_material_1"), {Up(1.f)}}});
	TArray<FString> InvertedWarnings;
	TestTrue(TEXT("inverted described"), L2StaticMesh::Describe(Inverted, Object, Object.Meshes[0], InvertedWarnings).HasValue());
	TestEqual(TEXT("inverted warning"), InvertedWarnings,
	          TArray<FString>{TEXT("SM_Box: 1 of 2 triangles face away from their normals (drawn inside out?)")});

	// UE2 names may hold spaces (SI_V_T.sp _ch_deco); GLTFCore makes every name a valid object name
	// ("sp__ch_deco") as it reads the file, so the slot check compares the same way.
	FL2ObjectManifest Spaced = TwoSlotObject();
	Spaced.Materials[0].Source = TEXT("Pkg_T.sp _ch_deco");
	const FString SpacedPath = TempGltf(TEXT("spaced.gltf"));
	L2TestGltf::Write(SpacedPath, {{TEXT("sp _ch_deco"), {Up(0.f)}}, {TEXT("dummy_material_1"), {Up(1.f)}}});
	TArray<FString> SpacedWarnings;
	const auto SpacedResult = L2StaticMesh::Describe(SpacedPath, Spaced, Spaced.Meshes[0], SpacedWarnings);
	TestTrue(TEXT("spaced name accepted"), SpacedResult.HasValue());
	if (SpacedResult.HasError())
	{
		AddError(SpacedResult.GetError());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FL2MeshRealTest, "L2Import.Assets.Mesh.Real",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** SI_H03 (skipped without L2UE_WORKSPACE): winding and bounds against the file's own data. */
bool FL2MeshRealTest::RunTest(const FString& Parameters)
{
	const FString Workspace = FPlatformMisc::GetEnvironmentVariable(TEXT("L2UE_WORKSPACE"));
	if (Workspace.IsEmpty())
	{
		AddInfo(TEXT("L2UE_WORKSPACE not set: skipped"));
		return true;
	}
	const auto Object =
		LoadObjectManifest(Workspace / TEXT("20_normalized/Environment/Buildings/TalkingIsland/SI_H03/object.json"));
	if (!TestTrue(TEXT("manifest"), Object.HasValue()))
	{
		AddError(Object.GetError());
		return false;
	}
	for (const FL2ObjectMesh& Mesh : Object.GetValue().Meshes)
	{
		const FString Gltf = Workspace / Mesh.Gltf;
		TArray<FString> Warnings;
		const auto Desc = L2StaticMesh::Describe(Gltf, Object.GetValue(), Mesh, Warnings);
		if (!TestTrue(Mesh.Name, Desc.HasValue()))
		{
			AddError(Desc.GetError());
			continue;
		}
		const double Share = AgreeingShare(Desc.GetValue());
		AddInfo(FString::Printf(TEXT("%s: %.1f%% of triangles face their normals"), *Mesh.Name, Share * 100.0));
		TestTrue(FString::Printf(TEXT("%s winding"), *Mesh.Name), Share >= 0.99);

		// Bounds: the file's POSITION accessor min/max, swapped to UE axes, × 100 × k.
		FString Json;
		FFileHelper::LoadFileToString(Json, *Gltf);
		TSharedPtr<FJsonObject> Root;
		FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Root);
		FBox Expected(ForceInit);
		for (const TSharedPtr<FJsonValue>& Prim : Root->GetArrayField(TEXT("meshes"))[0]->AsObject()->GetArrayField(TEXT("primitives")))
		{
			const int32 Index = static_cast<int32>(Prim->AsObject()->GetObjectField(TEXT("attributes"))->GetNumberField(TEXT("POSITION")));
			const TSharedPtr<FJsonObject> Acc = Root->GetArrayField(TEXT("accessors"))[Index]->AsObject();
			if (Acc->GetNumberField(TEXT("count")) == 0)
			{
				continue; // a slot without faces: umodel writes min/max of 0
			}
			for (const TCHAR* Key : {TEXT("min"), TEXT("max")})
			{
				const TArray<TSharedPtr<FJsonValue>>& V = Acc->GetArrayField(Key);
				const double K = 100.0 * Object.GetValue().ScaleCmPerUnit;
				Expected += FVector(V[0]->AsNumber() * K, V[2]->AsNumber() * K, V[1]->AsNumber() * K);
			}
		}
		const FStaticMeshConstAttributes A(Desc.GetValue());
		FBox Box(ForceInit);
		for (const FVertexID V : Desc.GetValue().Vertices().GetElementIDs())
		{
			Box += FVector(A.GetVertexPositions()[V]);
		}
		TestTrue(FString::Printf(TEXT("%s bounds %s vs %s"), *Mesh.Name, *Box.ToString(), *Expected.ToString()),
		         Box.Min.Equals(Expected.Min, 0.01) && Box.Max.Equals(Expected.Max, 0.01));
	}
	return true;
}

#endif

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FL2MeshBuildTest, "L2Import.Assets.Mesh.Build",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Three slots, the middle one without faces: material k stays slot k, collision follows the slot,
 *  and a rebuild updates the same asset. */
bool FL2MeshBuildTest::RunTest(const FString& Parameters)
{
	FL2ObjectManifest Object = TwoSlotObject();
	FL2ObjectMesh& M = Object.Meshes[0];
	M.Slots = {{0, FString(TEXT("MI_wall")), false}, {1, FString(TEXT("MI_wall")), true}, {2, TOptional<FString>(), true}};
	const FString Path = TempGltf(TEXT("three.gltf"));
	L2TestGltf::Write(Path, {{TEXT("wall"), {Up(0.f)}}, {TEXT("wall"), {}}, {TEXT("dummy_material_2"), {Up(1.f), Up(2.f)}}});
	UMaterialInterface* Default = UMaterial::GetDefaultMaterial(MD_Surface);
	const TArray<FL2SectionSetup> Sections = {{Default, false, true}, {Default, true, true}, {Default, true, false}};
	UPackage* Package = CreatePackage(TEXT("/Temp/L2ImportTests/SM_Box"));

	UStaticMesh* First = nullptr;
	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		TArray<FString> Warnings;
		auto Desc = L2StaticMesh::Describe(Path, Object, M, Warnings);
		if (!TestTrue(TEXT("described"), Desc.HasValue()))
		{
			AddError(Desc.GetError());
			return false;
		}
		FString Error;
		UStaticMesh* Mesh = L2StaticMesh::Build(Package, TEXT("SM_Box"), Desc.StealValue(), Sections, Error);
		if (!TestNotNull(TEXT("built"), Mesh))
		{
			AddError(Error);
			return false;
		}
		First = First ? First : Mesh;
		TestTrue(TEXT("same asset on rebuild"), Mesh == First);
		TestEqual(TEXT("three material slots"), Mesh->GetStaticMaterials().Num(), 3);
		TestEqual(TEXT("slot 2 name"), Mesh->GetStaticMaterials()[2].MaterialSlotName, FName(TEXT("Slot2_Empty")));
		const FStaticMeshLODResources& Lod = Mesh->GetRenderData()->LODResources[0];
		TArray<FString> Seen;
		for (const FStaticMeshSection& Section : Lod.Sections)
		{
			Seen.Add(FString::Printf(TEXT("m%d:t%u:c%d:s%d"), Section.MaterialIndex, Section.NumTriangles,
			                         Section.bEnableCollision ? 1 : 0, Section.bCastShadow ? 1 : 0));
		}
		// Section k is slot k, the empty one included (UE keeps it with 0 triangles).
		TestEqual(TEXT("sections"), FString::Join(Seen, TEXT(" ")), TEXT("m0:t1:c0:s1 m1:t0:c1:s1 m2:t2:c1:s0"));
		TestEqual(TEXT("bounds"), Mesh->GetBoundingBox().Max, FVector(400.0, 400.0, 800.0));
	}
	First->ClearFlags(RF_Standalone);
	return true;
}

#endif
