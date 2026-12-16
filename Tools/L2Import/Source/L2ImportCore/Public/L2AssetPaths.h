// UE package paths of one object (docs/CONTENT_LAYOUT.md §2): /Game/L2/Environment/<Category>/<Area>/<Object>/,
// or for a tile's own objects (its BSP) /Game/L2/World/Tiles/<XX_YY>/<Object>/ (WORLD_LAYOUT §3).
#pragma once

#include "CoreMinimal.h"
#include "Templates/ValueOrError.h"

struct L2IMPORTCORE_API FL2ObjectPaths
{
	/** Longest object folder accepted, leaving room for /Meshes/<name> under UE's path limits. */
	static constexpr int32 MaxFolderLength = 200;

	FString Folder; // /Game/L2/Environment/<Category>/<Area>/<Object> or /Game/L2/World/Tiles/<XX_YY>/<Object>

	/** From the object.json path S3 wrote (workspace-relative); the folder names are S3's, unchanged. */
	static TValueOrError<FL2ObjectPaths, FString> FromManifestPath(const FString& ObjectJsonRel);

	FString Mesh(const FString& UeName) const { return Folder / TEXT("Meshes") / UeName; }
	FString Texture(const FString& UeName) const { return Folder / TEXT("Textures") / UeName; }
	FString Material(const FString& UeName) const { return Folder / TEXT("Materials") / UeName; }
	static FString Master(const FString& Name) { return FString(TEXT("/Game/L2/Materials/Masters")) / Name; }
};
