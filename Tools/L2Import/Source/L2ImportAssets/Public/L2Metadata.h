// Asset metadata the importer writes (package metadata, visible in the editor's asset details).
#pragma once

#include "CoreMinimal.h"

namespace L2Metadata
{
inline constexpr const TCHAR* Source = TEXT("L2.Source");                 // the UE2 ref the asset came from
inline constexpr const TCHAR* SourceHash = TEXT("L2.SourceHash");         // SHA-1 of the imported file
inline constexpr const TCHAR* Linear = TEXT("L2.Linear");                 // "true": S3 marked the texture alpha-only
inline constexpr const TCHAR* MasterVersion = TEXT("L2.MasterVersion");   // FL2MasterMaterials::Version
inline constexpr const TCHAR* Approximations = TEXT("L2.Approximations"); // what of UE2's look was not carried

L2IMPORTASSETS_API void Set(UObject* Object, const TCHAR* Key, const FString& Value);
/** Empty when absent. */
L2IMPORTASSETS_API FString Get(const UObject* Object, const TCHAR* Key);
} // namespace L2Metadata
