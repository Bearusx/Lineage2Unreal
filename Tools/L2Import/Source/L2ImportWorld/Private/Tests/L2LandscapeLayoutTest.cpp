// Which way does a UE Landscape split its quads, in world space, and does a 90° yaw turn it into
// L2's default split? L2 splits a quad (x, y)..(x+1, y+1) along (x+1, y)-(x, y+1) unless edge_turn is
// set (L2MapConv TerrainGeometry.cpp). A checkerboard of heights makes every quad a saddle, so the two
// splits give the two different corner heights at the quad's centre.
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Landscape.h"
#include "LandscapeHeightfieldCollisionComponent.h"
#include "LandscapeInfo.h"
#include "L2TestWorld.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
constexpr int32 QuadsPerComponent = 7;
constexpr int32 Components = 2;
constexpr int32 Quads = QuadsPerComponent * Components; // 14
constexpr double QuadCm = 512.0;                        // 128 units at 4 cm
constexpr double ZScale = 152.0;                        // 76 / 256 units a step at 4 cm, x 128
constexpr uint16 Raise = 1000;                          // 1,187.5 cm

struct FSplitCount
{
	int32 L2Default = 0; // centre = mean of world corners (x+1, y) and (x, y+1)
	int32 Other = 0;     // centre = mean of world corners (x, y) and (x+1, y+1)
	int32 Neither = 0;
};

ALandscape* SpawnCheckerboard(UWorld* World, const FVector& Location, const FRotator& Rotation)
{
	const int32 Size = Quads + 1;
	TArray<uint16> Heights;
	Heights.SetNumUninitialized(Size * Size);
	for (int32 Y = 0; Y < Size; ++Y)
	{
		for (int32 X = 0; X < Size; ++X)
		{
			Heights[Y * Size + X] = static_cast<uint16>(32768 + ((X + Y) % 2 ? Raise : 0));
		}
	}
	TMap<FGuid, TArray<uint16>> HeightData;
	HeightData.Add(FGuid(), MoveTemp(Heights));
	TMap<FGuid, TArray<FLandscapeImportLayerInfo>> LayerData;
	LayerData.Add(FGuid(), {});
	ALandscape* Landscape = World->SpawnActor<ALandscape>(Location, Rotation);
	Landscape->SetActorRelativeScale3D(FVector(QuadCm, QuadCm, ZScale));
	Landscape->Import(FGuid::NewGuid(), 0, 0, Quads, Quads, 1, QuadsPerComponent, HeightData, nullptr, LayerData,
	                  ELandscapeImportAlphamapType::Additive, TArrayView<const FLandscapeLayer>());
	return Landscape;
}

/** The checkerboard's height (cm) at a world point that is a Landscape vertex: its local index from
 * the actor transform (scale = quad size, so local units are vertex indices). */
double KnownHeight(const ALandscape* Landscape, const FVector& World)
{
	const FVector Local = Landscape->GetActorTransform().InverseTransformPosition(World);
	const int32 I = FMath::RoundToInt(Local.X), J = FMath::RoundToInt(Local.Y);
	return ((I + J) % 2 ? Raise : 0) / 128.0 * ZScale;
}

/** Counts, over every quad of the world-axis grid the Landscape covers, which split its centre follows
 * (heights are queried at centres only: queries on the Landscape's outer edge return nothing). */
FSplitCount CountSplits(FAutomationTestBase& Test, const ALandscape* Landscape, const FVector& Min,
                        EHeightfieldSource Source)
{
	FSplitCount Count;
	for (int32 J = 0; J < Quads; ++J)
	{
		for (int32 I = 0; I < Quads; ++I)
		{
			const double X0 = Min.X + I * QuadCm, Y0 = Min.Y + J * QuadCm;
			const double A = KnownHeight(Landscape, FVector(X0, Y0, 0)),
			             B = KnownHeight(Landscape, FVector(X0 + QuadCm, Y0, 0)),
			             C = KnownHeight(Landscape, FVector(X0, Y0 + QuadCm, 0)),
			             D = KnownHeight(Landscape, FVector(X0 + QuadCm, Y0 + QuadCm, 0));
			const TOptional<float> Centre =
				Landscape->GetHeightAtLocation(FVector(X0 + QuadCm / 2, Y0 + QuadCm / 2, 0.0), Source);
			if (!Centre)
			{
				Test.AddError(FString::Printf(TEXT("no height at the centre of quad (%d, %d)"), I, J));
				return Count;
			}
			if (FMath::IsNearlyEqual(*Centre, (B + C) / 2, 0.6))
			{
				++Count.L2Default;
			}
			else if (FMath::IsNearlyEqual(*Centre, (A + D) / 2, 0.6))
			{
				++Count.Other;
			}
			else
			{
				++Count.Neither;
			}
		}
	}
	return Count;
}

} // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FL2LandscapeLayoutTest, "L2Import.World.LandscapeLayout",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FL2LandscapeLayoutTest::RunTest(const FString& Parameters)
{
	FL2TestWorld TestWorld(TEXT("L2LandscapeLayoutTest"));
	const double Extent = Quads * QuadCm;
	// Unrotated: local (i, j) -> world (i, j). Rotated by yaw 90: local (i, j) -> world (-j, i), so the
	// Landscape's world box starts at Location - (Extent, 0).
	const ALandscape* Plain = SpawnCheckerboard(TestWorld.World, FVector(0, 0, 0), FRotator::ZeroRotator);
	const FVector TurnedLocation(3 * Extent, 0, 0);
	const ALandscape* Turned = SpawnCheckerboard(TestWorld.World, TurnedLocation, FRotator(0, 90, 0));
	for (const EHeightfieldSource Source : {EHeightfieldSource::Complex, EHeightfieldSource::Editor})
	{
		const TCHAR* Name = Source == EHeightfieldSource::Complex ? TEXT("collision") : TEXT("editor");
		const FSplitCount PlainCount = CountSplits(*this, Plain, FVector::ZeroVector, Source);
		const FSplitCount TurnedCount = CountSplits(*this, Turned, TurnedLocation - FVector(Extent, 0, 0), Source);
		AddInfo(FString::Printf(TEXT("%s: plain L2-default %d other %d neither %d; turned L2-default %d other %d neither %d"),
		                        Name, PlainCount.L2Default, PlainCount.Other, PlainCount.Neither, TurnedCount.L2Default,
		                        TurnedCount.Other, TurnedCount.Neither));
		TestEqual(FString::Printf(TEXT("%s: turned Landscape follows L2's default split"), Name), TurnedCount.L2Default,
		          Quads * Quads);
		TestEqual(FString::Printf(TEXT("%s: plain Landscape follows the other split"), Name), PlainCount.Other,
		          Quads * Quads);
	}
	return true;
}

#endif
