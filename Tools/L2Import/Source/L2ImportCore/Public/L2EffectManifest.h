// A particle effect as S3 normalize_world wrote it: 20_normalized/World/Effects/<FX_name>/effect.json
// (schema: schemas/effect.schema.json). Sprite emitters in UE units (cm, s, degrees), in the effect's
// own space; L2ImportWorld builds one Niagara system per effect (L2Effects.h).
#pragma once

#include "CoreMinimal.h"
#include "Templates/ValueOrError.h"

enum class EL2SpriteBlend : uint8
{
	Additive,
	Translucent,
};

enum class EL2SubUvMode : uint8
{
	Loop,   // at Fps
	Life,   // every frame once over a particle's life
	Random, // one frame per particle
};

/** The texture as Columns x Rows frames, left to right, top to bottom; Frames of them play from FirstFrame. */
struct FL2SubUv
{
	int32 Columns = 1;
	int32 Rows = 1;
	int32 Frames = 1;
	int32 FirstFrame = 0;
	EL2SubUvMode Mode = EL2SubUvMode::Loop;
	float Fps = 0.f;
};

/** Camera-facing sprites spawned at a steady rate. Ranges are (min, max); curves are keyed on a
 *  particle's normalized age (0..1), times rising. */
struct FL2SpriteEmitter
{
	FString Name;
	FString TexturePng; // workspace-relative
	EL2SpriteBlend Blend = EL2SpriteBlend::Additive;
	TOptional<FL2SubUv> SubUv;
	float RatePerS = 0.f;
	FVector2f LifetimeS = FVector2f::ZeroVector;
	FVector LocationCm = FVector::ZeroVector; // the spawn box's centre
	FVector BoxCm = FVector::ZeroVector;      // its half extents
	FVector VelocityMinCmS = FVector::ZeroVector;
	FVector VelocityMaxCmS = FVector::ZeroVector;
	FVector AccelerationCmS2 = FVector::ZeroVector;
	FVector2f SizeCm = FVector2f::ZeroVector; // square sprites: the starting width
	TArray<FVector2f> SizeOverLife;           // (t, scale of SizeCm)
	TArray<TPair<float, FLinearColor>> ColorOverLife; // (t, linear colour times the texture; may exceed 1)
	FVector2f RotationDeg = FVector2f::ZeroVector;
	FVector2f SpinDegS = FVector2f::ZeroVector;
};

struct FL2Effect
{
	FString Name; // FX_...: the system is NS_<Name>
	FString Source;
	TArray<FL2SpriteEmitter> Emitters;
	float WarmupS = 0.f; // simulated before the effect is first drawn
	TArray<FString> Notes;
};

/** Parses and checks an effect: every field, its type and its range. */
L2IMPORTCORE_API TValueOrError<FL2Effect, FString> ParseEffect(const FString& Json);

/** Reads and parses `Path`; errors name the file. */
L2IMPORTCORE_API TValueOrError<FL2Effect, FString> LoadEffect(const FString& Path);
