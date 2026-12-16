// A tile's actors: placements with their exact transforms and flags, the BSP imported and placed,
// missing pieces reported while the rest goes in, and a re-run that replaces rather than adds.
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Dom/JsonObject.h"
#include "L2MasterMaterials.h"
#include "L2ObjectImporter.h"
#include "L2TestWorkspace.h"
#include "L2TestWorld.h"
#include "L2TileManifest.h"
#include "L2WorldActors.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
const TCHAR* Root = TEXT("/Temp/L2WorldActorsTest/Content");
const TCHAR* BspRel = TEXT("20_normalized/World/Tiles/99_99/BSP/object.json");

FL2Placement Box(const TCHAR* Actor)
{
	FL2Placement P;
	P.Actor = Actor;
	P.ObjectJson = L2TestWorkspace::BoxRel;
	P.Mesh = TEXT("SM_Box");
	P.SourceMesh = TEXT("Box_S.Box");
	return P;
}

FL2TileManifest Tile(const TCHAR* Name)
{
	FL2TileManifest T;
	T.Tile = Name;
	T.Map = FString(Name) + TEXT("_Classic");
	T.ScaleCmPerUnit = 4.0;
	// Mirrored on X, rotated on all three axes, hidden, no collision. The UE2 PrePivot is already in
	// the location (S3), so the actor's transform is the placement's, unchanged.
	FL2Placement& Mirrored = T.Placements.Add_GetRef(Box(TEXT("StaticMeshActor1")));
	Mirrored.LocationCm = FVector(100.0, -200.0, 300.25);
	Mirrored.Rotation = FRotator(10.0, -40.2978515625, 30.0);
	Mirrored.Scale = FVector(-1.0, 2.0, 0.5);
	Mirrored.bHidden = true;
	Mirrored.bCollideActors = false;
	FL2Placement& Plain = T.Placements.Add_GetRef(Box(TEXT("StaticMeshActor2")));
	Plain.LocationCm = FVector(-5000.0, 0.0, 0.0);
	FL2Placement& Missing = T.Placements.Add_GetRef(Box(TEXT("StaticMeshActor3")));
	Missing.Mesh = TEXT("SM_Gone");
	FL2Placement& BadPath = T.Placements.Add_GetRef(Box(TEXT("StaticMeshActor4")));
	BadPath.ObjectJson = TEXT("elsewhere/object.json");
	FL2Placement& Flat = T.Placements.Add_GetRef(Box(TEXT("StaticMeshActor5")));
	Flat.Scale = FVector::ZeroVector;
	FL2Placement& TouchOnly = T.Placements.Add_GetRef(Box(TEXT("StaticMeshActor6")));
	TouchOnly.bBlockActors = false;
	TouchOnly.bBlockPlayers = false;
	FL2Placement& Flame = T.Placements.Add_GetRef(Box(TEXT("StaticMeshActor7")));
	Flame.bReplaced = true; // a flame card: its particle effect stands in its place
	T.Bsp.Emplace();
	T.Bsp->ObjectJson = FString(BspRel).Replace(TEXT("99_99"), Name);
	T.Bsp->LocationCm = FVector(5.0, 6.0, 7.0);
	return T;
}

AStaticMeshActor* Named(UWorld* World, const TCHAR* Name)
{
	return FindObject<AStaticMeshActor>(World->PersistentLevel, Name);
}

/** "/Temp/…/Content" + the object's path below "/Game". */
UStaticMesh* Mesh(const FString& GameFolder, const TCHAR* Name)
{
	return FindObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("%s%s/Meshes/%s.%s"), Root, *GameFolder.Mid(5), Name, Name));
}
} // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FL2WorldActorsTest, "L2Import.World.Actors",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FL2WorldActorsTest::RunTest(const FString& Parameters)
{
	const FString Ws = L2TestWorkspace::MakeWorkspace(TEXT("L2WorldActorsWs"), TEXT("opaque"));
	// Each tile's BSP object: the Box object with its first mesh only (a BSP object holds one mesh).
	FString BoxJson;
	TSharedPtr<FJsonObject> BspObject;
	if (!FFileHelper::LoadFileToString(BoxJson, *(Ws / L2TestWorkspace::BoxRel)) ||
	    !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(BoxJson), BspObject) || !BspObject.IsValid())
	{
		AddError(TEXT("Box object.json unreadable"));
		return false;
	}
	BspObject->SetArrayField(TEXT("meshes"), {BspObject->GetArrayField(TEXT("meshes"))[0]});
	FString BspJson;
	FJsonSerializer::Serialize(BspObject.ToSharedRef(), TJsonWriterFactory<>::Create(&BspJson));
	for (const TCHAR* TileName : {TEXT("99_99"), TEXT("99_98")})
	{
		FFileHelper::SaveStringToFile(BspJson, *(Ws / FString(BspRel).Replace(TEXT("99_99"), TileName)));
	}
	FL2MasterMaterials Masters(TEXT("/Temp/L2WorldActorsTest/Masters"));
	FL2ObjectImporter Importer(Ws, Root, Masters);
	TArray<UPackage*> Packages;
	if (!TestTrue(TEXT("the Box object imports (as S5 would have)"), Importer.Import(L2TestWorkspace::BoxRel, Packages).Ok()))
	{
		return false;
	}
	FL2TestWorld TestWorld(TEXT("L2WorldActorsTest"));
	UWorld* World = TestWorld.World;
	const FL2TileManifest T = Tile(TEXT("99_99"));

	const FL2TileActorsResult First = L2WorldActors::PlaceTile(World, T, Importer, Root, Packages);
	TestEqual(TEXT("placed"), First.Placed, 3);
	TestEqual(TEXT("nothing to remove"), First.Removed, 0);
	TestEqual(TEXT("the flame card left to its effect"), First.Replaced, 1);
	TestNull(TEXT("and not spawned"), Named(World, TEXT("L2_99_99_StaticMeshActor7")));
	TestEqual(TEXT("not placeable, so not checked"), L2WorldActors::WhyNotPlaceable(T.Placements.Last(), Root),
	          FString(TEXT("replaced by its effect")));
	TestEqual(TEXT("skipped, each with its reason"), First.Skipped,
	          TArray<FString>{
	              FString(TEXT("StaticMeshActor3: mesh ")) + Root +
	                  TEXT("/L2/Environment/Props/Test/Box/Meshes/SM_Gone not imported"),
	              TEXT("StaticMeshActor4: elsewhere/object.json: expected 20_normalized/Environment/<Category>/<Area>/<Object>/"
	                   "object.json or 20_normalized/World/Tiles/<XX_YY>/<Object>/object.json"),
	              TEXT("StaticMeshActor5: scale 0: draws nothing")});
	TestTrue(TEXT("the BSP imported: ") + (First.Bsp ? FString::Join(First.Bsp->Errors, TEXT("; ")) : FString(TEXT("not tried"))),
	         First.Bsp.IsSet() && First.Bsp->Ok());

	UStaticMesh* BoxMesh = Mesh(TEXT("/Game/L2/Environment/Props/Test/Box"), TEXT("SM_Box"));
	AStaticMeshActor* Mirrored = Named(World, TEXT("L2_99_99_StaticMeshActor1"));
	if (TestNotNull(TEXT("the mirrored actor, named after its tile and L2 actor"), Mirrored))
	{
		const FTransform Expected(FRotator(10.0, -40.2978515625, 30.0), FVector(100.0, -200.0, 300.25), FVector(-1.0, 2.0, 0.5));
		TestTrue(FString::Printf(TEXT("its transform (got %s)"), *Mirrored->GetActorTransform().ToString()),
		         Mirrored->GetActorTransform().Equals(Expected, 1.0e-4));
		TestTrue(TEXT("its mesh"), Mirrored->GetStaticMeshComponent()->GetStaticMesh() == BoxMesh);
		TestTrue(TEXT("hidden in game"), Mirrored->IsHidden());
		TestEqual(TEXT("no collision"), Mirrored->GetStaticMeshComponent()->GetCollisionProfileName(),
		          UCollisionProfile::NoCollision_ProfileName);
		TestEqual(TEXT("labelled like its name"), Mirrored->GetActorLabel(), FString(TEXT("L2_99_99_StaticMeshActor1")));
		TestEqual(TEXT("in the tile's folder"), Mirrored->GetFolderPath(), FName(TEXT("Tiles/99_99/StaticMeshes")));
		TestTrue(TEXT("tagged with its tile"), Mirrored->Tags.Contains(FName(TEXT("L2.Tile:99_99"))));
		TestTrue(TEXT("tagged with its source"), Mirrored->Tags.Contains(FName(TEXT("L2.Source:99_99_Classic.StaticMeshActor1"))));
		TestEqual(TEXT("static"), Mirrored->GetStaticMeshComponent()->Mobility.GetValue(), EComponentMobility::Static);
	}
	AStaticMeshActor* Plain = Named(World, TEXT("L2_99_99_StaticMeshActor2"));
	if (TestNotNull(TEXT("the plain actor"), Plain))
	{
		TestFalse(TEXT("visible"), Plain->IsHidden());
		TestEqual(TEXT("blocks"), Plain->GetStaticMeshComponent()->GetCollisionProfileName(), UCollisionProfile::BlockAll_ProfileName);
	}
	AStaticMeshActor* TouchOnly = Named(World, TEXT("L2_99_99_StaticMeshActor6"));
	if (TestNotNull(TEXT("the touch-only actor"), TouchOnly))
	{
		TestEqual(TEXT("overlaps, does not block"), TouchOnly->GetStaticMeshComponent()->GetCollisionProfileName(),
		          FName(TEXT("OverlapAll")));
	}
	AStaticMeshActor* Bsp = Named(World, TEXT("L2_99_99_BSP"));
	if (TestNotNull(TEXT("the BSP actor"), Bsp))
	{
		TestEqual(TEXT("at the BSP pivot"), Bsp->GetActorLocation(), FVector(5.0, 6.0, 7.0));
		TestTrue(TEXT("the tile's own BSP mesh"),
		         Bsp->GetStaticMeshComponent()->GetStaticMesh() == Mesh(TEXT("/Game/L2/World/Tiles/99_99/BSP"), TEXT("SM_Box")));
		TestEqual(TEXT("in the BSP folder"), Bsp->GetFolderPath(), FName(TEXT("Tiles/99_99/BSP")));
	}

	const FL2TileActorsResult Neighbour = L2WorldActors::PlaceTile(World, Tile(TEXT("99_98")), Importer, Root, Packages);
	TestEqual(TEXT("the neighbour tile placed"), Neighbour.Placed, 3);

	const FL2TileActorsResult Again = L2WorldActors::PlaceTile(World, T, Importer, Root, Packages);
	TestEqual(TEXT("a re-run removes the tile's earlier actors"), Again.Removed, 4);
	TestEqual(TEXT("and places them again"), Again.Placed, 3);
	TestEqual(TEXT("the same actor count"), L2WorldActors::TileActors(World, TEXT("99_99")).Num(), 4);
	TestNotNull(TEXT("under the same names"), Named(World, TEXT("L2_99_99_StaticMeshActor1")));
	TestNull(TEXT("no _1 doubles"), FindObject<AActor>(World->PersistentLevel, TEXT("L2_99_99_StaticMeshActor1_1")));
	TestEqual(TEXT("the neighbour tile untouched"), L2WorldActors::TileActors(World, TEXT("99_98")).Num(), 4);
	return true;
}

#endif
