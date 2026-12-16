// The world Landscape writer: regions in, heights / holes / layer weights out, every region leaving its
// neighbours alone. Two synthetic 8-quad tiles side by side on a Landscape of 7-quad components (so
// tiles and components never line up, as in L2World: 256 against 255).
#include "CollisionQueryParams.h"
#include "Components/RuntimeVirtualTextureComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "L2LandscapeRegion.h"
#include "L2StaticMeshBuilder.h"
#include "L2TestWorld.h"
#include "L2WorldLandscape.h"
#include "Landscape.h"
#include "LandscapeEdit.h"
#include "LandscapeEditLayer.h"
#include "LandscapeInfo.h"
#include "LandscapeLayerInfoObject.h"
#include "Materials/Material.h"
#include "MaterialShared.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "StaticMeshResources.h"
#include "VT/RuntimeVirtualTexture.h"
#include "VT/RuntimeVirtualTextureVolume.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
constexpr int32 Tile = 8; // quads per tile
const TCHAR* Folder = TEXT("/Game/L2Tests/WorldLandscape");

FL2LandscapeLayout Layout()
{
	FL2LandscapeLayout L;
	L.LocationCm = FVector(100000.0, -50000.0, 2000.0);
	L.Rotation = FRotator(0.0, 90.0, 0.0);
	L.Scale = FVector(512.0, 512.0, 152.0);
	L.Quads = FIntPoint(32, 24);
	L.ComponentQuads = 7;
	return L;
}

/** The whole test world's data, by local vertex (i, j): seams agree because both tiles read it. A plane,
 *  but for one raised vertex that makes the quads around it saddles. */
const FIntPoint Raised(12, 12);
uint16 Height(int32 I, int32 J)
{
	return static_cast<uint16>(32768 + 37 * I + 101 * J + (FIntPoint(I, J) == Raised ? 2000 : 0));
}
uint8 WeightA(int32 I) { return I < 11 ? static_cast<uint8>(FMath::Max(0, 255 - 64 * (I - 7))) : 0; }
uint8 WeightC(int32 I) { return I > 19 ? static_cast<uint8>(64 * (I - 19) - 1) : 0; }
uint8 WeightB(int32 I) { return static_cast<uint8>(255 - WeightA(I) - WeightC(I)); }
uint8 Weight(const FString& Layer, int32 I)
{
	return Layer == TEXT("LA") ? WeightA(I) : Layer == TEXT("LB") ? WeightB(I) : WeightC(I);
}

const FIntPoint HoleWest(9, 10); // a hole in the west tile
const FIntPoint HoleEast(18, 12);
// The saddle quad below the raised vertex: the Landscape splits it along (11, 11)-(12, 12), through the
// raised vertex; L2 along (12, 11)-(11, 12): their centres differ by 1000 steps x 1.1875 cm.
const FIntPoint PatchWest(11, 11);
const FIntPoint TurnedFlat(13, 9); // turned too, but flat: within the tolerance, left to the Landscape

FString Workspace() { return FPaths::ConvertRelativePathToFull(FPaths::AutomationTransientDir() / TEXT("L2WorldLandscape")); }

/** A tile's region at `First` with `Layers` (named LA, LB, LC), its grids written under Workspace(). */
FL2LandscapeRegion MakeRegion(const FString& Name, FIntPoint First, std::initializer_list<const TCHAR*> Layers,
                              FIntPoint Hole, TArray<FL2TurnedQuad> Turned, FString& OutDir)
{
	FL2LandscapeRegion R;
	R.Tile = Name;
	R.ScaleCmPerUnit = 4.0;
	R.Landscape = Layout();
	R.FirstVertex = First;
	R.Vertices = FIntPoint(Tile + 1, Tile + 1);
	R.Heights = TEXT("heights.r16");
	R.Holes = TEXT("holes.u8");
	R.Turned = TEXT("turned.json");
	OutDir = Workspace() / TEXT("20_normalized/World/Landscape") / Name;
	TArray<uint8> Heights, Holes;
	for (int32 J = First.Y; J <= First.Y + Tile; ++J)
	{
		for (int32 I = First.X; I <= First.X + Tile; ++I)
		{
			const uint16 H = Height(I, J);
			Heights.Add(static_cast<uint8>(H & 0xff));
			Heights.Add(static_cast<uint8>(H >> 8));
			if (I < First.X + Tile && J < First.Y + Tile)
			{
				Holes.Add(FIntPoint(I, J) == Hole ? 1 : 0);
			}
		}
	}
	FFileHelper::SaveArrayToFile(Heights, *(OutDir / R.Heights));
	FFileHelper::SaveArrayToFile(Holes, *(OutDir / R.Holes));
	FString Quads;
	for (const FL2TurnedQuad& Q : Turned)
	{
		Quads += FString::Printf(TEXT("%s{\"x\": 0, \"y\": 0, \"i\": %d, \"j\": %d, \"difference_cm\": %.4f}"),
		                         Quads.IsEmpty() ? TEXT("") : TEXT(", "), Q.Quad.X, Q.Quad.Y, Q.DifferenceCm);
	}
	FFileHelper::SaveStringToFile(
	    FString::Printf(TEXT("{\"schema_version\": \"1\", \"tile\": \"%s\", \"quads\": [%s]}"), *Name, *Quads),
	    *(OutDir / R.Turned));
	for (const TCHAR* Layer : Layers)
	{
		FL2RegionLayer& L = R.Layers.AddDefaulted_GetRef();
		L.Name = Layer;
		L.Texture = FString::Printf(TEXT("T_test.%s"), Layer);
		L.TexturePng = FString::Printf(TEXT("10_raw/T_test/Texture/%s.png"), Layer);
		L.LayerScale = FVector(32.0, 32.0, 76.0);
		L.Weights = FString::Printf(TEXT("weights/%s.u8"), Layer);
		TArray<uint8> Weights;
		for (int32 J = First.Y; J <= First.Y + Tile; ++J)
		{
			for (int32 I = First.X; I <= First.X + Tile; ++I)
			{
				Weights.Add(Weight(L.Name, I));
			}
		}
		FFileHelper::SaveArrayToFile(Weights, *(OutDir / L.Weights));
		TArray<FColor> Pixels;
		Pixels.Init(FColor(40 * (L.Name[1] - TEXT('A') + 1), 120, 60), 16 * 16);
		FImageUtils::SaveImageByExtension(*(Workspace() / L.TexturePng), FImageView(Pixels.GetData(), 16, 16));
	}
	return R;
}

/** Everything a region owns: heights and layer weights over its vertices, visibility over its quads
 *  (vertex (i, j) holds quad (i, j)'s: the last row and column belong to the neighbours' quads). */
struct FSnapshot
{
	TArray<uint16> Heights;
	TMap<FString, TArray<uint8>> Weights;
	TArray<uint8> Visibility;
	/** Empty when equal, else the first difference ("height at (3, 0): 33734 then 32768"). */
	FString Diff(const FSnapshot& Then) const
	{
		const auto First = [](const TCHAR* What, const auto& A, const auto& B, int32 Width = Tile + 1) -> FString
		{
			if (A.Num() != B.Num())
			{
				return FString::Printf(TEXT("%s: %d then %d values"), What, A.Num(), B.Num());
			}
			for (int32 K = 0; K < A.Num(); ++K)
			{
				if (A[K] != B[K])
				{
					return FString::Printf(TEXT("%s at (%d, %d): %d then %d"), What, K % Width, K / Width, A[K], B[K]);
				}
			}
			return FString();
		};
		FString D = First(TEXT("height"), Heights, Then.Heights);
		D = D.IsEmpty() ? First(TEXT("visibility"), Visibility, Then.Visibility, Tile) : D;
		for (const TPair<FString, TArray<uint8>>& Layer : Weights)
		{
			static const TArray<uint8> None;
			const TArray<uint8>* Other = Then.Weights.Find(Layer.Key);
			D = D.IsEmpty() ? First(*(TEXT("layer ") + Layer.Key), Layer.Value, Other ? *Other : None) : D;
		}
		return D;
	}
};

FSnapshot Read(ALandscape* Landscape, FIntPoint First)
{
	FSnapshot S;
	ULandscapeInfo* Info = Landscape->GetLandscapeInfo();
	FLandscapeEditDataInterface Edit(Info);
	const int32 N = (Tile + 1) * (Tile + 1);
	int32 X1 = First.X, Y1 = First.Y, X2 = First.X + Tile, Y2 = First.Y + Tile;
	S.Heights.SetNumZeroed(N);
	Edit.GetHeightData(X1, Y1, X2, Y2, S.Heights.GetData(), Tile + 1);
	for (const TPair<FName, FLandscapeTargetLayerSettings>& Layer : Landscape->GetTargetLayers())
	{
		if (ULandscapeLayerInfoObject* LayerInfo = Layer.Value.LayerInfoObj)
		{
			TArray<uint8>& W = S.Weights.Add(Layer.Key.ToString());
			W.SetNumZeroed(N);
			X1 = First.X, Y1 = First.Y, X2 = First.X + Tile, Y2 = First.Y + Tile;
			Edit.GetWeightData(LayerInfo, X1, Y1, X2, Y2, W.GetData(), Tile + 1);
		}
	}
	S.Visibility.SetNumZeroed(Tile * Tile);
	X1 = First.X, Y1 = First.Y, X2 = First.X + Tile - 1, Y2 = First.Y + Tile - 1;
	Edit.GetWeightData(ALandscapeProxy::VisibilityLayer, X1, Y1, X2, Y2, S.Visibility.GetData(), Tile);
	return S;
}

/** Does a vertical trace through the centre of local quad (i, j) hit the Landscape's game collision?
 *  (World-static objects: an editor world also has an editor-only heightfield on the Visibility channel
 *  that keeps holes solid, so they can be painted over: LandscapeCollision.cpp.) */
bool Hits(UWorld* World, const ALandscape* Landscape, FIntPoint Quad)
{
	const FVector Centre = Landscape->GetActorTransform().TransformPosition(FVector(Quad.X + 0.5, Quad.Y + 0.5, 0.0));
	FHitResult Hit;
	return World->LineTraceSingleByObjectType(Hit, FVector(Centre.X, Centre.Y, 1.0e6), FVector(Centre.X, Centre.Y, -1.0e6),
	                                          FCollisionObjectQueryParams(ECC_WorldStatic),
	                                          FCollisionQueryParams(SCENE_QUERY_STAT(L2Test), true));
}

/** Where a vertical trace through the centre of local quad (i, j) meets game collision, if it does. */
TOptional<double> HitZ(UWorld* World, const ALandscape* Landscape, FIntPoint Quad)
{
	const FVector Centre = Landscape->GetActorTransform().TransformPosition(FVector(Quad.X + 0.5, Quad.Y + 0.5, 0.0));
	FHitResult Hit;
	if (!World->LineTraceSingleByObjectType(Hit, FVector(Centre.X, Centre.Y, 1.0e6), FVector(Centre.X, Centre.Y, -1.0e6),
	                                        FCollisionObjectQueryParams(ECC_WorldStatic),
	                                        FCollisionQueryParams(SCENE_QUERY_STAT(L2Test), true)))
	{
		return {};
	}
	return Hit.ImpactPoint.Z;
}

/** World Z of a Landscape height value (UE: local z = (h - 32768) / 128). */
double WorldZ(const ALandscape* Landscape, double H)
{
	return Landscape->GetActorTransform().TransformPosition(FVector(0.0, 0.0, (H - 32768.0) / 128.0)).Z;
}

int32 Tagged(UWorld* World, const FString& Tag)
{
	int32 Count = 0;
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		Count += IsValid(*It) && It->Tags.Contains(FName(Tag)) ? 1 : 0;
	}
	return Count;
}

bool Compiles(FAutomationTestBase& Test, UMaterial* Material)
{
	FMaterialResource* Resource = Material->GetMaterialResource(GMaxRHIShaderPlatform);
	if (!Test.TestNotNull(Material->GetName() + TEXT(" compiled for this platform"), Resource))
	{
		return false;
	}
	Resource->FinishCompilation();
	return Test.TestEqual(Material->GetName() + TEXT(" compiles: ") + FString::Join(Resource->GetCompileErrors(), TEXT("; ")),
	                      Resource->GetCompileErrors().Num(), 0);
}

uint8 MaskAt(UTexture2D* Mask, FIntPoint Quad)
{
	const uint8* Texels = Mask->Source.LockMipReadOnly(0);
	const uint8 Value = Texels[Quad.Y * Mask->Source.GetSizeX() + Quad.X];
	Mask->Source.UnlockMip(0);
	return Value;
}
} // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FL2WorldLandscapeTest, "L2Import.World.Landscape",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FL2WorldLandscapeTest::RunTest(const FString& Parameters)
{
	IFileManager::Get().DeleteDirectory(*Workspace(), false, true);
	FL2TestWorld TestWorld(TEXT("L2WorldLandscapeTest"));
	FString WestDir, EastDir;
	const FIntPoint West(7, 7), East(15, 7); // share the vertex column i = 15
	const FL2LandscapeRegion WestRegion = MakeRegion(TEXT("10_10"), West, {TEXT("LA"), TEXT("LB")}, HoleWest,
	                                                 {{PatchWest, 1187.5}, {TurnedFlat, 3.0}}, WestDir);
	const FL2LandscapeRegion EastRegion = MakeRegion(TEXT("11_10"), East, {TEXT("LB"), TEXT("LC")}, HoleEast, {}, EastDir);

	FString Error;
	ALandscape* Landscape = L2WorldLandscape::FindOrCreate(TestWorld.World, Layout(), 4.0, Folder, Error);
	if (!Landscape)
	{
		AddError(Error);
		return false;
	}
	TestTrue(TEXT("found again, not made twice"), L2WorldLandscape::FindOrCreate(TestWorld.World, Layout(), 4.0, Folder, Error) == Landscape);
	FL2LandscapeLayout Other = Layout();
	Other.LocationCm.X += 1.0;
	TestNull(TEXT("another frame is refused"), L2WorldLandscape::FindOrCreate(TestWorld.World, Other, 4.0, Folder, Error));
	TestTrue(TEXT("the refusal names both frames"), Error.Contains(TEXT("100001.0")) && Error.Contains(TEXT("100000.0")));

	const auto First = L2WorldLandscape::WriteRegion(Landscape, WestRegion, WestDir, Workspace(), Folder);
	if (First.HasError())
	{
		AddError(First.GetError());
		return false;
	}
	const FSnapshot West1 = Read(Landscape, West);
	bool bHeights = true, bWeights = true, bVisibility = true;
	for (int32 J = 0; J <= Tile; ++J)
	{
		for (int32 I = 0; I <= Tile; ++I)
		{
			const int32 K = J * (Tile + 1) + I;
			const FIntPoint V = West + FIntPoint(I, J);
			bHeights &= West1.Heights[K] == Height(V.X, V.Y);
			bWeights &= West1.Weights.FindRef(TEXT("LA"))[K] == WeightA(V.X) && West1.Weights.FindRef(TEXT("LB"))[K] == WeightB(V.X);
			if (I < Tile && J < Tile)
			{
				bVisibility &= West1.Visibility[J * Tile + I] == (V == HoleWest || V == PatchWest ? 255 : 0);
			}
		}
	}
	TestTrue(TEXT("heights read back as written"), bHeights);
	TestTrue(TEXT("layer weights read back as written"), bWeights);
	TestTrue(TEXT("the hole and the patched quad are invisible, no other quad"), bVisibility);
	TestEqual(TEXT("one quad patched"), First.GetValue().Patched, 1);
	const double L2Centre = WorldZ(Landscape, (Height(12, 11) + Height(11, 12)) / 2.0);
	const TOptional<double> AtPatch = HitZ(TestWorld.World, Landscape, PatchWest);
	TestTrue(FString::Printf(TEXT("the patched quad's centre is at L2's height %.2f (got %.2f)"), L2Centre, AtPatch.Get(0.0)),
	         AtPatch.IsSet() && FMath::Abs(*AtPatch - L2Centre) < 0.6);
	const TOptional<double> AtFlat = HitZ(TestWorld.World, Landscape, TurnedFlat);
	TestTrue(TEXT("a turned quad within the tolerance stays on the Landscape"),
	         AtFlat.IsSet() && FMath::Abs(*AtFlat - WorldZ(Landscape, (Height(13, 9) + Height(14, 10)) / 2.0)) < 0.6);
	TestEqual(TEXT("one patch actor"), Tagged(TestWorld.World, TEXT("L2.TerrainPatch:10_10")), 1);
	UStaticMesh* Patch = LoadObject<UStaticMesh>(nullptr, *(FString(Folder) / TEXT("Patches/SM_TerrainPatch_10_10.SM_TerrainPatch_10_10")));
	if (TestNotNull(TEXT("SM_TerrainPatch_10_10"), Patch))
	{
		TestEqual(TEXT("two triangles: L2's"), Patch->GetRenderData()->LODResources[0].GetNumTriangles(), 2);
		const FL2Winding Faces = L2StaticMesh::Winding(*Patch->GetMeshDescription(0));
		TestTrue(TEXT("both triangles face up, as UE draws them"), Faces.Measured == 2 && Faces.Agreeing == 2);
	}
	TestTrue(TEXT("the hole quad traces through"), !Hits(TestWorld.World, Landscape, HoleWest));
	TestTrue(TEXT("its neighbour does not"), Hits(TestWorld.World, Landscape, HoleWest + FIntPoint(1, 0)));
	TestTrue(TEXT("a component outside every region is a hole"), !Hits(TestWorld.World, Landscape, FIntPoint(1, 1)));
	UTexture2D* Mask = L2WorldLandscape::HoleMask(Folder);
	if (TestNotNull(TEXT("hole mask"), Mask))
	{
		TestEqual(TEXT("mask size = the Landscape's quads"), FIntPoint(Mask->Source.GetSizeX(), Mask->Source.GetSizeY()), Layout().Quads);
		TestEqual(TEXT("mask: the hole"), MaskAt(Mask, HoleWest), uint8(255));
		TestEqual(TEXT("mask: the patched quad"), MaskAt(Mask, PatchWest), uint8(255));
		TestEqual(TEXT("mask: its neighbour"), MaskAt(Mask, HoleWest + FIntPoint(0, 1)), uint8(0));
		TestEqual(TEXT("mask: outside every region"), MaskAt(Mask, FIntPoint(1, 1)), uint8(255));
	}

	const auto Second = L2WorldLandscape::WriteRegion(Landscape, EastRegion, EastDir, Workspace(), Folder);
	if (Second.HasError())
	{
		AddError(Second.GetError());
		return false;
	}
	TestEqual(TEXT("the east tile leaves the west tile's data alone"), West1.Diff(Read(Landscape, West)), FString());
	const FSnapshot East1 = Read(Landscape, East);
	TestEqual(TEXT("east: the far corner's height"), East1.Heights.Last(), Height(East.X + Tile, East.Y + Tile));
	TestEqual(TEXT("east: layer C at its far edge"), East1.Weights.FindRef(TEXT("LC")).Last(), WeightC(East.X + Tile));
	TestTrue(TEXT("east: the hole traces through"), !Hits(TestWorld.World, Landscape, HoleEast));
	TestEqual(TEXT("east: nothing to patch"), Second.GetValue().Patched, 0);
	TestEqual(TEXT("east: no patch actor"), Tagged(TestWorld.World, TEXT("L2.TerrainPatch:11_10")), 0);

	UMaterial* Material = LoadObject<UMaterial>(nullptr, *(FString(Folder) / TEXT("M_L2_Landscape.M_L2_Landscape")));
	if (TestNotNull(TEXT("M_L2_Landscape"), Material))
	{
		TestTrue(TEXT("it is the Landscape's material"), Landscape->GetLandscapeMaterial() == Material);
		Compiles(*this, Material);
	}
	// The patches take the Landscape's colour from a runtime virtual texture covering the whole layout.
	URuntimeVirtualTexture* Rvt = LoadObject<URuntimeVirtualTexture>(nullptr, *(FString(Folder) / TEXT("RVT_L2_Landscape.RVT_L2_Landscape")));
	if (TestNotNull(TEXT("RVT_L2_Landscape"), Rvt))
	{
		TestTrue(TEXT("the Landscape writes it"), Landscape->RuntimeVirtualTextures.Contains(Rvt));
		ARuntimeVirtualTextureVolume* Volume = nullptr;
		for (TActorIterator<ARuntimeVirtualTextureVolume> It(TestWorld.World); It; ++It)
		{
			Volume = It->Tags.Contains(FName(TEXT("L2World.LandscapeRVT"))) ? *It : Volume;
		}
		if (TestNotNull(TEXT("its volume"), Volume))
		{
			const FL2LandscapeLayout L = Layout();
			const FTransform Expected(L.Rotation, Landscape->GetActorTransform().TransformPosition(FVector(0.0, 0.0, -256.0)),
			                          FVector(L.Quads.X * L.Scale.X, L.Quads.Y * L.Scale.Y, 512.0 * L.Scale.Z));
			TestTrue(TEXT("its volume holds the RVT"), Volume->VirtualTextureComponent->GetVirtualTexture() == Rvt);
			TestTrue(FString::Printf(TEXT("its volume covers the whole layout (got %s)"),
			                         *Volume->VirtualTextureComponent->GetComponentTransform().ToString()),
			         Volume->VirtualTextureComponent->GetComponentTransform().Equals(Expected, 1.0e-3));
		}
	}
	UMaterial* PatchMaterial = LoadObject<UMaterial>(nullptr, *(FString(Folder) / TEXT("M_L2_TerrainPatch.M_L2_TerrainPatch")));
	if (TestNotNull(TEXT("M_L2_TerrainPatch"), PatchMaterial))
	{
		Compiles(*this, PatchMaterial);
		TestTrue(TEXT("the patch draws with it"), Patch && Patch->GetMaterial(0) == PatchMaterial);
	}

	const int32 TargetLayers = Landscape->GetTargetLayers().Num();
	const auto Again = L2WorldLandscape::WriteRegion(Landscape, WestRegion, WestDir, Workspace(), Folder);
	TestTrue(TEXT("rewritten"), Again.HasValue());
	TestEqual(TEXT("re-writing a region gives the same data"), West1.Diff(Read(Landscape, West)), FString());
	TestEqual(TEXT("and no new layers"), Landscape->GetTargetLayers().Num(), TargetLayers);
	TestEqual(TEXT("three layers in all"), TargetLayers, 3);
	TestEqual(TEXT("nothing added the second time"), Again.HasValue() ? Again.GetValue().ComponentsAdded : -1, 0);
	TestEqual(TEXT("still one patch actor"), Tagged(TestWorld.World, TEXT("L2.TerrainPatch:10_10")), 1);
	TestEqual(TEXT("one RVT volume"), Tagged(TestWorld.World, TEXT("L2World.LandscapeRVT")), 1);
	return true;
}

#endif
