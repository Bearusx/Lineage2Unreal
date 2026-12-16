// One normalized mesh: umodel glTF → FMeshDescription (UE cm) → UStaticMesh.
#pragma once

#include "CoreMinimal.h"
#include "MeshDescription.h"
#include "Templates/ValueOrError.h"

struct FL2ObjectManifest;
struct FL2ObjectMesh;
class UMaterialInterface;
class UStaticMesh;

/** How one section (= one slot) is set up. */
struct FL2SectionSetup
{
	UMaterialInterface* Material = nullptr; // never null: empty slots get the Invisible master
	bool bCollision = false;
	bool bCastShadow = true;
};

/** How many non-degenerate triangles face the way their stored normals point (UE's polygon normal). */
struct FL2Winding
{
	int32 Measured = 0;
	int32 Agreeing = 0;
};

namespace L2StaticMesh
{
/** Below this share of agreeing triangles, Describe warns that the mesh may draw inside out. */
inline constexpr double MinAgreeingShare = 0.99;

L2IMPORTASSETS_API FL2Winding Winding(const FMeshDescription& Description);

/** Reads `GltfPath` (one mesh, one triangle primitive per slot) into a mesh description in UE cm.
 *  Primitive k must use glTF material k, named after slot k's UE2 object ("dummy_material_k" when the
 *  slot is empty, or — with a warning — when umodel could not load the slot's material).
 *  Positions, normals and tangents come from the file (GLTFCore puts them back in UE axes); UE2's
 *  triangle order is kept. One polygon group per slot, named "Slot<k>_<MI>" or "Slot<k>_Empty".
 *  Warns when fewer than MinAgreeingShare of the triangles face their normals. */
L2IMPORTASSETS_API TValueOrError<FMeshDescription, FString> Describe(const FString& GltfPath,
                                                                    const FL2ObjectManifest& Object,
                                                                    const FL2ObjectMesh& Mesh,
                                                                    TArray<FString>& OutWarnings);

/** Creates `Name` in `Package`, or rebuilds the mesh already there in place (same object, no "_1").
 *  Sections[k] sets up slot k. Complex collision is used as simple (UE2 collides per polygon);
 *  Nanite off. Returns nullptr with `OutError` set on failure. */
L2IMPORTASSETS_API UStaticMesh* Build(UPackage* Package, FName Name, FMeshDescription&& Description,
                                      TConstArrayView<FL2SectionSetup> Sections, FString& OutError);
} // namespace L2StaticMesh
