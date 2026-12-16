// Frame conversion and asset paths.
#include "L2AssetPaths.h"
#include "L2Frame.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FL2FrameTest, "L2Import.Core.Frame",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FL2FrameTest::RunTest(const FString& Parameters)
{
	// GLTFCore already swapped umodel's (X, Z, Y) back; 1 glTF metre = 100 L2 units; k cm per unit.
	TestEqual(TEXT("scaled"), L2Frame::ToUnrealCm(FVector3f(1.f, 2.f, 3.f), 4.0), FVector3f(400.f, 800.f, 1200.f));
	TestEqual(TEXT("other scale"), L2Frame::ToUnrealCm(FVector3f(-0.5f, 0.f, 2.f), 2.5), FVector3f(-125.f, 0.f, 500.f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FL2PathsTest, "L2Import.Core.Paths",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FL2PathsTest::RunTest(const FString& Parameters)
{
	const auto P = FL2ObjectPaths::FromManifestPath(
		TEXT("20_normalized/Environment/Props/TalkingIsland/2f_fire_plane01/object.json"));
	if (!TestTrue(TEXT("valid"), P.HasValue()))
	{
		AddError(P.GetError());
		return false;
	}
	TestEqual(TEXT("folder"), P.GetValue().Folder, TEXT("/Game/L2/Environment/Props/TalkingIsland/2f_fire_plane01"));
	TestEqual(TEXT("mesh"), P.GetValue().Mesh(TEXT("SM_2f_fire_plane01")),
	          TEXT("/Game/L2/Environment/Props/TalkingIsland/2f_fire_plane01/Meshes/SM_2f_fire_plane01"));
	TestEqual(TEXT("texture"), P.GetValue().Texture(TEXT("T_a")),
	          TEXT("/Game/L2/Environment/Props/TalkingIsland/2f_fire_plane01/Textures/T_a"));
	TestEqual(TEXT("material"), P.GetValue().Material(TEXT("MI_a")),
	          TEXT("/Game/L2/Environment/Props/TalkingIsland/2f_fire_plane01/Materials/MI_a"));
	TestEqual(TEXT("master"), FL2ObjectPaths::Master(TEXT("M_L2_Opaque")), TEXT("/Game/L2/Materials/Masters/M_L2_Opaque"));

	auto ErrorOf = [](const FString& Rel) {
		const auto R = FL2ObjectPaths::FromManifestPath(Rel);
		return R.HasError() ? R.GetError() : FString(TEXT("<valid>"));
	};
	TestEqual(TEXT("not environment"), ErrorOf(TEXT("20_normalized/Characters/X/object.json")),
	          TEXT("20_normalized/Characters/X/object.json: expected 20_normalized/Environment/<Category>/<Area>/<Object>/object.json"
	               " or 20_normalized/World/Tiles/<XX_YY>/<Object>/object.json"));
	// a tile's own objects (its BSP) live beside the tile: WORLD_LAYOUT §3
	const auto Bsp = FL2ObjectPaths::FromManifestPath(TEXT("20_normalized/World/Tiles/17_25/BSP/object.json"));
	TestEqual(TEXT("tile object"), Bsp.HasValue() ? Bsp.GetValue().Folder : Bsp.GetError(),
	          TEXT("/Game/L2/World/Tiles/17_25/BSP"));
	TestEqual(TEXT("bad tile"), ErrorOf(TEXT("20_normalized/World/Tiles/17-25/BSP/object.json")),
	          TEXT("tile \"17-25\": only A-Z a-z 0-9 _ allowed"));
	TestEqual(TEXT("bad segment"), ErrorOf(TEXT("20_normalized/Environment/Props/Talking Island/X/object.json")),
	          TEXT("area \"Talking Island\": only A-Z a-z 0-9 _ allowed"));
	const FString Long = FString::ChrN(190, TEXT('a'));
	const FString LongFolder = FString(TEXT("/Game/L2/Environment/Props/A/")) + Long;
	TestEqual(TEXT("too long"), ErrorOf(FString::Printf(TEXT("20_normalized/Environment/Props/A/%s/object.json"), *Long)),
	          FString::Printf(TEXT("%s is %d characters; the limit is %d"), *LongFolder, LongFolder.Len(),
	                          FL2ObjectPaths::MaxFolderLength));
	return true;
}

#endif
