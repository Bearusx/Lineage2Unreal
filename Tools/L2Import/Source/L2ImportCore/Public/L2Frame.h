// Geometry frame: umodel writes glTF as (X, Z, Y) / 100 of UE2 units; GLTFCore's GetPositions/GetNormals
// swap Y and Z back (ConvertVec3), so only the scale is left: 1 glTF metre = 100 L2 units = 100 * k cm.
#pragma once

#include "CoreMinimal.h"

namespace L2Frame
{
inline constexpr double UnitsPerGltfMetre = 100.0;

/** A GLTFCore position (already in UE axis order) in UE centimetres. */
inline FVector3f ToUnrealCm(const FVector3f& GltfCore, double ScaleCmPerUnit)
{
	return GltfCore * static_cast<float>(UnitsPerGltfMetre * ScaleCmPerUnit);
}
} // namespace L2Frame
