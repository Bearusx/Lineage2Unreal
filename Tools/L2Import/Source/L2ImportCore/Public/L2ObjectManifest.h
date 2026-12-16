// One normalized environment object (20_normalized/.../object.json, schemas/object-manifest.schema.json v1).
#pragma once

#include "CoreMinimal.h"
#include "Templates/ValueOrError.h"

/** Picks the master material. Invisible = not drawn (UE2 collision-only faces). */
enum class EL2MaterialKind : uint8
{
	Opaque,
	Masked,
	Translucent,
	Additive,
	Modulate,
	Invisible,
};

enum class EL2Channel : uint8
{
	Rgb,
	A,
};

struct FL2MeshSlot
{
	int32 Index = 0;
	TOptional<FString> Material; // MI_ name; unset = empty slot
	bool bCollision = false;
};

struct FL2ObjectMesh
{
	FString Name;
	FString UeName;
	FString Gltf; // workspace-relative
	TArray<FL2MeshSlot> Slots;
};

struct FL2TexUse
{
	FString Texture; // T_ name of an FL2ObjectTexture of the same object
	EL2Channel Channel = EL2Channel::Rgb;
};

/** uv' = uv * scale + offset + pan * time. */
struct FL2UvTransform
{
	float PanU = 0.f, PanV = 0.f, ScaleU = 1.f, ScaleV = 1.f, OffsetU = 0.f, OffsetV = 0.f;
};

/** An animated texture as one atlas: frame i is cell (i % Columns, i / Columns), played at Fps, looping. */
struct FL2Flipbook
{
	int32 Columns = 1, Rows = 1, Frames = 1;
	float Fps = 0.f;
};

struct FL2MaterialInstance
{
	FString UeName;
	FString Source;
	EL2MaterialKind Kind = EL2MaterialKind::Opaque;
	bool bTwoSided = false;
	TOptional<float> AlphaCutoff;
	TOptional<FL2TexUse> BaseColor; // unset = neutral stand-in
	TOptional<FL2TexUse> Opacity;
	TOptional<FL2TexUse> Emissive;
	TOptional<FL2TexUse> EmissiveMask;
	TOptional<FL2UvTransform> Uv;
	TArray<FString> Approximations;
	TOptional<FL2Flipbook> Flipbook; // the base colour (and its alpha) is a flipbook atlas
};

struct FL2ObjectTexture
{
	FString UeName;
	FString Source;
	FString Png; // workspace-relative
	bool bSrgb = true;
	bool bClampU = false;
	bool bClampV = false;
};

struct FL2ObjectManifest
{
	FString Object;
	FString Category;
	FString Area;
	FString SourcePackage;
	double ScaleCmPerUnit = 0.0;
	TArray<FL2ObjectMesh> Meshes;
	TArray<FL2MaterialInstance> Materials;
	TArray<FL2ObjectTexture> Textures;

	L2IMPORTCORE_API const FL2MaterialInstance* FindMaterial(const FString& UeName) const;
	L2IMPORTCORE_API const FL2ObjectTexture* FindTexture(const FString& UeName) const;
};

/** Parses and checks an object manifest: types, enums, slot order and every MI_/T_ reference.
 *  The error names the JSON path ("meshes[0].slots[1].index: expected 1, got 3"). */
L2IMPORTCORE_API TValueOrError<FL2ObjectManifest, FString> ParseObjectManifest(const FString& Json);

/** Reads `Path` and parses it; the error starts with the path. */
L2IMPORTCORE_API TValueOrError<FL2ObjectManifest, FString> LoadObjectManifest(const FString& Path);

L2IMPORTCORE_API const TCHAR* LexToString(EL2MaterialKind Kind);
