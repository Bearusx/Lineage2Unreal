#include "L2WorldActors.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/Level.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "L2AssetPaths.h"
#include "L2ObjectImporter.h"
#include "L2TileManifest.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"

namespace
{
/** "/Game/L2/…" with "/Game" replaced by the content root, as the object importer does. */
FString Rooted(const FString& ContentRoot, const FString& GamePath)
{
	check(GamePath.StartsWith(TEXT("/Game/")));
	return ContentRoot + GamePath.Mid(5);
}

/** The mesh asset at a package path, in memory or on disk; null (and no load warning) when absent. */
UStaticMesh* FindMesh(const FString& PackagePath)
{
	const FString ObjectPath = PackagePath + TEXT(".") + FPackageName::GetShortName(PackagePath);
	if (UStaticMesh* Mesh = FindObject<UStaticMesh>(nullptr, *ObjectPath))
	{
		return Mesh;
	}
	return FPackageName::DoesPackageExist(PackagePath) ? LoadObject<UStaticMesh>(nullptr, *ObjectPath) : nullptr;
}

/** UE2's collision flags as a UE profile: no collision without bCollideActors; blocking when it blocks
 *  actors or players (UE has no player-only static profile; L2 meshes that block one block both);
 *  touch-only otherwise. */
FName CollisionProfile(const FL2Placement& P)
{
	if (!P.bCollideActors)
	{
		return UCollisionProfile::NoCollision_ProfileName;
	}
	return P.bBlockActors || P.bBlockPlayers ? UCollisionProfile::BlockAll_ProfileName : FName(TEXT("OverlapAll"));
}

FName TagOf(const FString& Tile)
{
	return FName(FString(L2WorldActors::TileTag) + Tile);
}

/** Frees the actor's name at once (a destroyed actor keeps it until GC), then destroys it. */
void Remove(UWorld* World, AActor* Actor)
{
	const FName Free = MakeUniqueObjectName(Actor->GetOuter(), Actor->GetClass(), FName(TEXT("L2_Removed")));
	Actor->Rename(*Free.ToString(), nullptr, REN_DontCreateRedirectors | REN_NonTransactional);
#if WITH_EDITOR
	World->EditorDestroyActor(Actor, false); // also marks a World Partition actor's own package for deletion
#else
	World->DestroyActor(Actor);
#endif
}

AStaticMeshActor* Spawn(UWorld* World, const FString& Tile, const FString& Name, const FString& Folder, const FString& Source,
                        const FTransform& Transform, UStaticMesh* Mesh)
{
	FActorSpawnParameters Params;
	Params.Name = FName(Name);
	Params.NameMode = FActorSpawnParameters::ESpawnActorNameMode::Required_ReturnNull;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AStaticMeshActor* Actor = World->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), Transform, Params);
	if (Actor == nullptr)
	{
		return nullptr;
	}
	Actor->GetStaticMeshComponent()->SetMobility(EComponentMobility::Static);
	Actor->GetStaticMeshComponent()->SetStaticMesh(Mesh);
	Actor->Tags = {TagOf(Tile), FName(FString(L2WorldActors::SourceTag) + Source)};
#if WITH_EDITOR
	Actor->SetActorLabel(Name, false);
	Actor->SetFolderPath(FName(FString::Printf(TEXT("Tiles/%s/%s"), *Tile, *Folder)));
#endif
	return Actor;
}

/** The placement's mesh, or null with why it has none. */
UStaticMesh* PlacementMesh(const FL2Placement& P, const FString& ContentRoot, FString& OutWhy)
{
	if (P.Scale.X == 0.0 || P.Scale.Y == 0.0 || P.Scale.Z == 0.0)
	{
		OutWhy = TEXT("scale 0: draws nothing");
		return nullptr;
	}
	const TValueOrError<FL2ObjectPaths, FString> Paths = FL2ObjectPaths::FromManifestPath(P.ObjectJson);
	if (Paths.HasError())
	{
		OutWhy = Paths.GetError();
		return nullptr;
	}
	const FString MeshPath = Rooted(ContentRoot, Paths.GetValue().Mesh(P.Mesh));
	UStaticMesh* Mesh = FindMesh(MeshPath);
	if (Mesh == nullptr)
	{
		OutWhy = FString::Printf(TEXT("mesh %s not imported"), *MeshPath);
	}
	return Mesh;
}

/** Spawns one placement, or returns why not. */
FString Place(UWorld* World, const FL2TileManifest& Tile, const FL2Placement& P, const FString& ContentRoot)
{
	FString Why;
	UStaticMesh* Mesh = PlacementMesh(P, ContentRoot, Why);
	if (Mesh == nullptr)
	{
		return Why;
	}
	const FString Name = L2WorldActors::ActorName(Tile.Tile, P.Actor);
	AStaticMeshActor* Actor = Spawn(World, Tile.Tile, Name, TEXT("StaticMeshes"), Tile.Map + TEXT(".") + P.Actor,
	                                FTransform(P.Rotation, P.LocationCm, P.Scale), Mesh);
	if (Actor == nullptr)
	{
		return FString::Printf(TEXT("%s: name taken (the map names this actor twice?)"), *Name);
	}
	Actor->SetActorHiddenInGame(P.bHidden);
	Actor->GetStaticMeshComponent()->SetCollisionProfileName(CollisionProfile(P));
	return FString();
}

/** Imports the tile's BSP object and places its one mesh at the BSP pivot. */
FL2ObjectResult PlaceBsp(UWorld* World, const FL2TileManifest& Tile, FL2ObjectImporter& Importer, const FString& ContentRoot,
                         TArray<UPackage*>& OutPackages)
{
	FL2ObjectResult Result = Importer.Import(Tile.Bsp->ObjectJson, OutPackages);
	if (!Result.Ok())
	{
		return Result;
	}
	if (Result.Meshes.Num() != 1)
	{
		Result.Errors.Add(FString::Printf(TEXT("a BSP object holds one mesh, this one %d"), Result.Meshes.Num()));
		return Result;
	}
	const FString MeshPath =
		Rooted(ContentRoot, FL2ObjectPaths::FromManifestPath(Tile.Bsp->ObjectJson).GetValue().Mesh(Result.Meshes[0].Mesh));
	UStaticMesh* Mesh = FindMesh(MeshPath);
	const FString Name = FString::Printf(TEXT("L2_%s_BSP"), *Tile.Tile);
	if (Mesh == nullptr || Spawn(World, Tile.Tile, Name, TEXT("BSP"), Tile.Map + TEXT(".BSP"),
	                             FTransform(Tile.Bsp->LocationCm), Mesh) == nullptr)
	{
		Result.Errors.Add(FString::Printf(TEXT("%s: not placed (mesh %s)"), *Name, *MeshPath));
	}
	return Result;
}
} // namespace

FString L2WorldActors::ActorName(const FString& Tile, const FString& Actor)
{
	return FString::Printf(TEXT("L2_%s_%s"), *Tile, *Actor);
}

FString L2WorldActors::WhyNotPlaceable(const FL2Placement& P, const FString& ContentRoot)
{
	if (P.bReplaced)
	{
		return TEXT("replaced by its effect");
	}
	FString Why;
	PlacementMesh(P, ContentRoot, Why);
	return Why;
}

TArray<AActor*> L2WorldActors::TileActors(UWorld* World, const FString& Tile)
{
	const FName Tag = TagOf(Tile);
	TArray<AActor*> Actors;
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		if (IsValid(*It) && It->Tags.Contains(Tag))
		{
			Actors.Add(*It);
		}
	}
	return Actors;
}

FL2TileActorsResult L2WorldActors::PlaceTile(UWorld* World, const FL2TileManifest& Tile, FL2ObjectImporter& Importer,
                                             const FString& ContentRoot, TArray<UPackage*>& OutPackages)
{
	FL2TileActorsResult Result;
	for (AActor* Old : TileActors(World, Tile.Tile))
	{
		Remove(World, Old);
		++Result.Removed;
	}
	for (const FL2Placement& P : Tile.Placements)
	{
		if (P.bReplaced)
		{
			++Result.Replaced;
			continue;
		}
		const FString Why = Place(World, Tile, P, ContentRoot);
		if (Why.IsEmpty())
		{
			++Result.Placed;
		}
		else
		{
			Result.Skipped.Add(FString::Printf(TEXT("%s: %s"), *P.Actor, *Why));
		}
	}
	if (Tile.Bsp)
	{
		Result.Bsp = PlaceBsp(World, Tile, Importer, ContentRoot, OutPackages);
	}
	return Result;
}
