#include "L2TerrainPatch.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "L2LandscapeRegion.h"
#include "L2StaticMeshBuilder.h"
#include "Landscape.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshCompiler.h"
#include "UObject/Package.h"

namespace
{
FName TagOf(const FString& Tile)
{
	return FName(FString(L2TerrainPatch::Tag) + Tile);
}

AStaticMeshActor* FindActor(UWorld* World, const FString& Tile)
{
	for (TActorIterator<AStaticMeshActor> It(World); It; ++It)
	{
		if (IsValid(*It) && It->Tags.Contains(TagOf(Tile)))
		{
			return *It;
		}
	}
	return nullptr;
}

/** Two triangles per quad along L2's diagonal for it, the other one than the Landscape's: local
 *  (i + 1, j)-(i, j + 1). Positions are relative to `Origin`; each triangle faces up, flat-shaded (UE's
 *  face normal is (P2 - P0) x (P1 - P0): FStaticMeshOperations). */
FMeshDescription Describe(const ALandscape* Landscape, const FL2LandscapeRegion& Region, const TArray<uint16>& Heights,
                          const TArray<FIntPoint>& Quads, const FVector& Origin)
{
	FMeshDescription Description;
	FStaticMeshAttributes Attributes(Description);
	Attributes.Register();
	TVertexAttributesRef<FVector3f> Positions = Attributes.GetVertexPositions();
	TVertexInstanceAttributesRef<FVector3f> Normals = Attributes.GetVertexInstanceNormals();
	TVertexInstanceAttributesRef<FVector2f> Uvs = Attributes.GetVertexInstanceUVs();
	const FPolygonGroupID Group = Description.CreatePolygonGroup();
	Attributes.GetPolygonGroupMaterialSlotNames()[Group] = TEXT("Patch");

	const FTransform& T = Landscape->GetActorTransform();
	TMap<FIntPoint, FVertexID> Vertices;
	const auto Vertex = [&](FIntPoint V)
	{
		if (const FVertexID* Found = Vertices.Find(V))
		{
			return *Found;
		}
		const FIntPoint In = V - Region.FirstVertex;
		const double H = Heights[In.Y * Region.Vertices.X + In.X];
		const FVertexID Id = Description.CreateVertex();
		Positions[Id] = FVector3f(T.TransformPosition(FVector(V.X, V.Y, (H - 32768.0) / 128.0)) - Origin);
		return Vertices.Add(V, Id);
	};
	const auto Triangle = [&](FIntPoint A, FIntPoint B, FIntPoint C)
	{
		FVertexID Ids[3] = {Vertex(A), Vertex(B), Vertex(C)};
		FVector3f Normal = FVector3f::CrossProduct(Positions[Ids[2]] - Positions[Ids[0]], Positions[Ids[1]] - Positions[Ids[0]]);
		if (Normal.Z < 0.f)
		{
			Swap(Ids[1], Ids[2]);
			Normal = -Normal;
		}
		Normal.Normalize();
		TArray<FVertexInstanceID, TFixedAllocator<3>> Corners;
		for (const FVertexID Id : Ids)
		{
			const FVertexInstanceID Corner = Description.CreateVertexInstance(Id);
			Normals[Corner] = Normal;
			Uvs[Corner] = FVector2f(Positions[Id].X, Positions[Id].Y) / 512.f;
			Corners.Add(Corner);
		}
		Description.CreateTriangle(Group, Corners);
	};
	for (const FIntPoint& Q : Quads)
	{
		const FIntPoint A = Q, B = Q + FIntPoint(1, 0), C = Q + FIntPoint(0, 1), D = Q + FIntPoint(1, 1);
		Triangle(A, B, C);
		Triangle(B, D, C);
	}
	return Description;
}
} // namespace

namespace L2TerrainPatch
{
bool Update(ALandscape* Landscape, const FL2LandscapeRegion& Region, const TArray<uint16>& Heights,
            const TArray<FIntPoint>& Quads, const FString& Folder, UMaterialInterface* Material, FString& OutError)
{
	UWorld* World = Landscape->GetWorld();
	AStaticMeshActor* Actor = FindActor(World, Region.Tile);
	if (Quads.IsEmpty())
	{
		if (Actor)
		{
			World->EditorDestroyActor(Actor, false); // also its World Partition package
		}
		return true;
	}
	// The actor sits at the patch's centre: vertex offsets stay small, exact in floats.
	FBox Bounds(ForceInit);
	for (const FIntPoint& Q : Quads)
	{
		Bounds += Landscape->GetActorTransform().TransformPosition(FVector(Q.X + 0.5, Q.Y + 0.5, 0.0));
	}
	const FVector Origin = Bounds.GetCenter().GridSnap(1.0);

	const FString Name = TEXT("SM_TerrainPatch_") + Region.Tile;
	UPackage* Package = CreatePackage(*(Folder / TEXT("Patches") / Name));
	Package->FullyLoad();
	const FL2SectionSetup Section{Material, true, true};
	UStaticMesh* Mesh = L2StaticMesh::Build(Package, FName(Name), Describe(Landscape, Region, Heights, Quads, Origin),
	                                        MakeArrayView(&Section, 1), OutError);
	if (Mesh == nullptr)
	{
		return false;
	}
	// UE builds meshes in the background and gives a component its collision only once the build is
	// done: finish it, so the patch collides as soon as this returns (verify_world traces it next).
	FStaticMeshCompilingManager::Get().FinishCompilation({Mesh});
	if (Actor == nullptr)
	{
		FActorSpawnParameters Params;
		Params.Name = FName(FString::Printf(TEXT("L2_%s_TerrainPatch"), *Region.Tile));
		Params.NameMode = FActorSpawnParameters::ESpawnActorNameMode::Requested;
		Actor = World->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), FTransform(Origin), Params);
		Actor->Tags.Add(TagOf(Region.Tile));
		Actor->GetStaticMeshComponent()->SetMobility(EComponentMobility::Static);
		Actor->GetStaticMeshComponent()->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
#if WITH_EDITOR
		Actor->SetActorLabel(Params.Name.ToString(), false);
		Actor->SetFolderPath(FName(FString::Printf(TEXT("Tiles/%s/Terrain"), *Region.Tile)));
#endif
	}
	Actor->SetActorLocation(Origin);
	Actor->GetStaticMeshComponent()->SetStaticMesh(nullptr); // re-registers the rebuilt mesh's render and physics state
	Actor->GetStaticMeshComponent()->SetStaticMesh(Mesh);
	return true;
}
} // namespace L2TerrainPatch
