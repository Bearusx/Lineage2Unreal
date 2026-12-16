// Test support, also used by L2ImportWorld's tests. A pipeline workspace with one object "Box" (3-slot
// mesh with an empty slot, a LOD mesh, one texture, a textured MI and a stand-in MI), written under
// Saved/Automation/Tmp/<Name>.
#pragma once

#include "CoreMinimal.h"

namespace L2TestWorkspace
{
inline constexpr const TCHAR* BoxRel = TEXT("20_normalized/Environment/Props/Test/Box/object.json");

/** `Kind`: MI_wall's kind ("masked", "opaque", ...). `Png`: MI_wall's texture path, workspace-relative
 *  (point it at a missing file to break the object). Returns the workspace's absolute path. */
L2IMPORTASSETS_API FString MakeWorkspace(const TCHAR* Name, const TCHAR* Kind,
                                         const TCHAR* Png = TEXT("10_raw/Box_T/Texture/wall.png"));
} // namespace L2TestWorkspace
