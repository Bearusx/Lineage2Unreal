#include "L2StaticMeshBuilder.h"

#include "InterchangeHelper.h"

#include "Engine/StaticMesh.h"
#include "GLTFAsset.h"
#include "GLTFReader.h"
#include "L2Frame.h"
#include "L2ObjectManifest.h"
#include "PhysicsEngine/BodySetup.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshOperations.h"

namespace
{
/** "Pkg_T.Group.wall" → "wall": umodel names a glTF material after the object. */
FString ObjectName(const FString& Ref)
{
	int32 Dot = INDEX_NONE;
	return Ref.FindLastChar(TEXT('.'), Dot) ? Ref.RightChop(Dot + 1) : Ref;
}

FName SlotName(const FL2MeshSlot& Slot)
{
	return FName(FString::Printf(TEXT("Slot%d_%s"), Slot.Index, Slot.Material.IsSet() ? **Slot.Material : TEXT("Empty")));
}

/** Checks primitive k against slot k; adds a warning when umodel dropped a slot's material. */
TOptional<FString> CheckSlot(const FL2ObjectManifest& Object, const FL2ObjectMesh& Mesh, const FL2MeshSlot& Slot,
                             const FString& GltfMaterial, TArray<FString>& OutWarnings)
{
	const FString Dummy = FString::Printf(TEXT("dummy_material_%d"), Slot.Index);
	const FString Uses = FString::Printf(TEXT("primitive %d uses material \"%s\""), Slot.Index, *GltfMaterial);
	if (!Slot.Material.IsSet())
	{
		if (GltfMaterial == Dummy)
		{
			return {};
		}
		return FString::Printf(TEXT("%s; slot %d is empty, expected \"%s\""), *Uses, Slot.Index, *Dummy);
	}
	const FL2MaterialInstance* Mi = Object.FindMaterial(*Slot.Material);
	check(Mi != nullptr); // ParseObjectManifest checks every slot reference
	// GLTFCore turns every material name into a valid object name as it reads the file
	// (UE::Interchange::SanitizeName: "sp _ch_deco" → "sp__ch_deco"); compare the same way.
	FString Expected = ObjectName(Mi->Source);
	UE::Interchange::SanitizeName(Expected);
	if (GltfMaterial == Dummy)
	{
		OutWarnings.Add(FString::Printf(TEXT("%s: slot %d (%s) has no material in the glTF (umodel could not load %s)"),
		                                *Mesh.UeName, Slot.Index, **Slot.Material, *Mi->Source));
		return {};
	}
	if (GltfMaterial != Expected)
	{
		return FString::Printf(TEXT("%s; slot %d is %s (%s), expected \"%s\" or \"%s\""), *Uses, Slot.Index, **Slot.Material,
		                       *Mi->Source, *Expected, *Dummy);
	}
	return {};
}
} // namespace

namespace L2StaticMesh
{
FL2Winding Winding(const FMeshDescription& Description)
{
	FMeshDescription Copy = Description; // face normals are computed on a copy: the build makes its own
	FStaticMeshOperations::ComputeTriangleTangentsAndNormals(Copy); // UE's own face-normal convention
	const FStaticMeshConstAttributes Attributes(Copy);
	const TVertexInstanceAttributesConstRef<FVector3f> Normals = Attributes.GetVertexInstanceNormals();
	const TTriangleAttributesConstRef<FVector3f> FaceNormals = Attributes.GetTriangleNormals();
	FL2Winding Out;
	for (const FTriangleID Triangle : Copy.Triangles().GetElementIDs())
	{
		const FVector Geometric(FaceNormals[Triangle]);
		if (Geometric.IsNearlyZero())
		{
			continue; // degenerate
		}
		FVector3f Stored = FVector3f::ZeroVector;
		for (const FVertexInstanceID Corner : Copy.GetTriangleVertexInstances(Triangle))
		{
			Stored += Normals[Corner];
		}
		++Out.Measured;
		Out.Agreeing += FVector::DotProduct(Geometric, FVector(Stored)) > 0.0 ? 1 : 0;
	}
	return Out;
}

TValueOrError<FMeshDescription, FString> Describe(const FString& GltfPath, const FL2ObjectManifest& Object,
                                                 const FL2ObjectMesh& Mesh, TArray<FString>& OutWarnings)
{
	using FResult = TValueOrError<FMeshDescription, FString>;
	auto Fail = [&GltfPath](const FString& Message) -> FResult { return MakeError(GltfPath + TEXT(": ") + Message); };
	GLTF::FAsset Asset;
	GLTF::FFileReader Reader;
	Reader.ReadFile(GltfPath, false, false, Asset);
	for (const GLTF::FLogMessage& Message : Reader.GetLogMessages())
	{
		if (Message.Get<0>() == GLTF::EMessageSeverity::Error)
		{
			return Fail(Message.Get<1>().ToString());
		}
	}
	if (Asset.Meshes.Num() != 1)
	{
		return Fail(FString::Printf(TEXT("%d meshes, expected 1"), Asset.Meshes.Num()));
	}
	const TArray<GLTF::FPrimitive>& Primitives = Asset.Meshes[0].Primitives;
	if (Primitives.Num() != Mesh.Slots.Num())
	{
		return Fail(FString::Printf(TEXT("%d primitives for %d slots"), Primitives.Num(), Mesh.Slots.Num()));
	}

	FMeshDescription Description;
	FStaticMeshAttributes Attributes(Description);
	Attributes.Register();
	TVertexAttributesRef<FVector3f> Positions = Attributes.GetVertexPositions();
	TVertexInstanceAttributesRef<FVector3f> Normals = Attributes.GetVertexInstanceNormals();
	TVertexInstanceAttributesRef<FVector3f> Tangents = Attributes.GetVertexInstanceTangents();
	TVertexInstanceAttributesRef<float> BinormalSigns = Attributes.GetVertexInstanceBinormalSigns();
	TVertexInstanceAttributesRef<FVector2f> Uvs = Attributes.GetVertexInstanceUVs();
	Uvs.SetNumChannels(1);
	TPolygonGroupAttributesRef<FName> SlotNames = Attributes.GetPolygonGroupMaterialSlotNames();

	TArray<FVector3f> P, N;
	TArray<FVector4f> T;
	TArray<FVector2f> Uv;
	TArray<uint32> Indices;
	for (int32 K = 0; K < Primitives.Num(); ++K)
	{
		const GLTF::FPrimitive& Prim = Primitives[K];
		const FString Material = Asset.Materials.IsValidIndex(Prim.MaterialIndex) ? Asset.Materials[Prim.MaterialIndex].Name
		                                                                          : FString(TEXT("<none>"));
		if (Prim.Mode != GLTF::FPrimitive::EMode::Triangles)
		{
			return Fail(FString::Printf(TEXT("primitive %d is not a triangle list"), K));
		}
		if (Prim.MaterialIndex != K)
		{
			return Fail(FString::Printf(TEXT("primitive %d uses material index %d, expected %d"), K, Prim.MaterialIndex, K));
		}
		if (TOptional<FString> Error = CheckSlot(Object, Mesh, Mesh.Slots[K], Material, OutWarnings))
		{
			return Fail(*Error);
		}
		P.Reset(); // some GLTFCore getters append
		N.Reset();
		T.Reset();
		Uv.Reset();
		Indices.Reset();
		Prim.GetPositions(P);
		Prim.GetNormals(N);
		Prim.GetTangents(T);
		Prim.GetTexCoords(0, Uv);
		Prim.GetTriangleIndices(Indices);
		if (N.Num() != P.Num() || Uv.Num() != P.Num() || (!T.IsEmpty() && T.Num() != P.Num()))
		{
			return Fail(FString::Printf(TEXT("primitive %d: attribute counts differ (%d positions, %d normals, %d UVs, %d tangents)"),
			                            K, P.Num(), N.Num(), Uv.Num(), T.Num()));
		}
		if (Indices.Num() % 3 != 0) // an empty primitive is a UE2 section without faces: kept as an empty slot
		{
			return Fail(FString::Printf(TEXT("primitive %d: %d positions, %d indices"), K, P.Num(), Indices.Num()));
		}
		const FPolygonGroupID Group = Description.CreatePolygonGroup();
		SlotNames[Group] = SlotName(Mesh.Slots[K]);
		TArray<FVertexID> Vertices;
		Vertices.Reserve(P.Num());
		for (const FVector3f& Position : P)
		{
			const FVector3f Cm = L2Frame::ToUnrealCm(Position, Object.ScaleCmPerUnit);
			if (!FMath::IsFinite(Cm.X) || !FMath::IsFinite(Cm.Y) || !FMath::IsFinite(Cm.Z))
			{
				return Fail(FString::Printf(TEXT("primitive %d: a position is not finite"), K));
			}
			const FVertexID Vertex = Description.CreateVertex();
			Positions[Vertex] = Cm;
			Vertices.Add(Vertex);
		}
		for (int32 Corner = 0; Corner + 2 < Indices.Num(); Corner += 3)
		{
			TArray<FVertexInstanceID, TFixedAllocator<3>> Instances;
			for (int32 C = 0; C < 3; ++C)
			{
				const uint32 Index = Indices[Corner + C];
				if (!Vertices.IsValidIndex(static_cast<int32>(Index)))
				{
					return Fail(FString::Printf(TEXT("primitive %d: index %u out of range"), K, Index));
				}
				const FVertexInstanceID Instance = Description.CreateVertexInstance(Vertices[Index]);
				Normals[Instance] = N[Index];
				if (!T.IsEmpty())
				{
					Tangents[Instance] = FVector3f(T[Index]);
					BinormalSigns[Instance] = T[Index].W;
				}
				Uvs.Set(Instance, 0, Uv[Index]);
				Instances.Add(Instance);
			}
			Description.CreateTriangle(Group, Instances);
		}
	}
	if (const FL2Winding W = Winding(Description); W.Agreeing < W.Measured * MinAgreeingShare)
	{
		OutWarnings.Add(FString::Printf(TEXT("%s: %d of %d triangles face away from their normals (drawn inside out?)"),
		                                *Mesh.UeName, W.Measured - W.Agreeing, W.Measured));
	}
	return MakeValue(MoveTemp(Description));
}

UStaticMesh* Build(UPackage* Package, FName Name, FMeshDescription&& Description,
                   TConstArrayView<FL2SectionSetup> Sections, FString& OutError)
{
	const FStaticMeshConstAttributes Attributes(Description);
	if (Description.PolygonGroups().Num() != Sections.Num())
	{
		OutError = FString::Printf(TEXT("%s: %d polygon groups for %d sections"), *Name.ToString(),
		                           Description.PolygonGroups().Num(), Sections.Num());
		return nullptr;
	}
	UStaticMesh* Mesh = FindObject<UStaticMesh>(Package, *Name.ToString());
	if (Mesh == nullptr)
	{
		Mesh = NewObject<UStaticMesh>(Package, Name, RF_Public | RF_Standalone);
	}
	Mesh->PreEditChange(nullptr);
	Mesh->GetStaticMaterials().Reset();
	TArray<FName> Slots;
	for (const FPolygonGroupID Group : Description.PolygonGroups().GetElementIDs())
	{
		Slots.Add(Attributes.GetPolygonGroupMaterialSlotNames()[Group]);
	}
	for (int32 K = 0; K < Sections.Num(); ++K)
	{
		FStaticMaterial Material(Sections[K].Material, Slots[K], Slots[K]);
		Material.UVChannelData = FMeshUVChannelInfo(1.f);
		Mesh->GetStaticMaterials().Add(Material);
	}

	Mesh->SetNumSourceModels(1);
	FStaticMeshSourceModel& Source = Mesh->GetSourceModel(0);
	Source.BuildSettings.bRecomputeNormals = false; // the file's normals are UE2's
	Source.BuildSettings.bRecomputeTangents = false;
	Source.BuildSettings.bRemoveDegenerates = true;
	Source.BuildSettings.bGenerateLightmapUVs = true;
	Source.BuildSettings.SrcLightmapIndex = 0;
	Source.BuildSettings.DstLightmapIndex = 1;
	Mesh->SetLightMapCoordinateIndex(1);
	Mesh->NaniteSettings.bEnabled = false;
	Mesh->CreateMeshDescription(0, MoveTemp(Description));
	Mesh->CommitMeshDescription(0);

	FMeshSectionInfoMap& SectionInfo = Mesh->GetSectionInfoMap();
	SectionInfo.Clear();
	for (int32 K = 0; K < Sections.Num(); ++K)
	{
		FMeshSectionInfo Info(K);
		Info.bEnableCollision = Sections[K].bCollision;
		Info.bCastShadow = Sections[K].bCastShadow;
		SectionInfo.Set(0, K, Info);
	}
	Mesh->CreateBodySetup();
	Mesh->GetBodySetup()->CollisionTraceFlag = CTF_UseComplexAsSimple;
	Mesh->Build(true);
	Mesh->PostEditChange();
	Mesh->MarkPackageDirty();
	return Mesh;
}
} // namespace L2StaticMesh
