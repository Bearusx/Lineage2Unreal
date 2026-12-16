// A still of the world from a fixed camera, rendered offscreen through a scene capture (final colour,
// tone-mapped) and written as a PNG: the batch screenshots of docs/budgets/<batch>.md.
#pragma once

#include "CoreMinimal.h"
#include "Templates/ValueOrError.h"

class UWorld;

struct FL2Camera
{
	FVector LocationCm = FVector::ZeroVector;
	FRotator Rotation = FRotator::ZeroRotator;
	float FovDeg = 75.f;
	FIntPoint Size = FIntPoint(1920, 1080);
	int32 Warmup = 64; // frames rendered first: Lumen, eye adaptation and the sky capture settle
};

struct FL2CaptureResult
{
	double MeanLuma = 0.0; // 0..255 over the image: a black or blown-out still shows here
	double Seconds = 0.0;
};

namespace L2WorldCapture
{
/** Renders `World` from `Camera` and writes `PngPath` (folders made). */
L2IMPORTWORLD_API TValueOrError<FL2CaptureResult, FString> Capture(UWorld* World, const FL2Camera& Camera, const FString& PngPath);

/** `-map=<package> -out=<abs dir> -shots=<name>:<x,y,z,pitch,yaw[,fov]>[;...] [-size=1920x1080]
 *  [-warmup=64] [-radius=150000]`: opens the map, loads its World Partition cells within `radius` cm of
 *  each camera and writes <out>/<name>.png; never saves. 0: every shot written, 1: a shot failed, 2: bad
 *  parameters or no map. The console command `L2.CaptureWorld` runs it (unreal/scripts/shots.sh). */
L2IMPORTWORLD_API int32 RunShots(const FString& Params);

/** "x,y,z,pitch,yaw[,fov]" in cm and degrees. */
L2IMPORTWORLD_API TValueOrError<FL2Camera, FString> ParseCamera(const FString& Text);
} // namespace L2WorldCapture
