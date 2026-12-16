// Writes tiny glTF files for tests: triangles with positions, normals, tangents and UV0, one
// primitive per material, all buffers in one base64 data URI (as umodel's frame: Y up, metres).
#pragma once

#include "CoreMinimal.h"

namespace L2TestGltf
{
struct FTriangle
{
	FVector3f P[3];
	FVector3f Normal; // the same for all three corners
};

struct FPrimitive
{
	FString Material; // glTF material name
	TArray<FTriangle> Triangles;
};

/** Writes `Path`; returns false if the file cannot be written. */
bool Write(const FString& Path, const TArray<FPrimitive>& Primitives);

/** A 4×4 PNG filled with one colour. */
bool WritePng(const FString& Path, FColor Color);
} // namespace L2TestGltf
