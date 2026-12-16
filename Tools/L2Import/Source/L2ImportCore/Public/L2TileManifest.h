// A map tile's actors as S3 normalize_world wrote them: 20_normalized/World/Tiles/<XX_YY>/tile.json
// (schema: pipeline/schemas/tile-manifest.schema.json). UE units: cm, degrees. Only what the UE side
// places is read in full: the placements and the BSP. The terrain reaches UE through the Landscape
// region (L2LandscapeRegion.h), so its block is accepted unread.
#pragma once

#include "CoreMinimal.h"
#include "Templates/ValueOrError.h"

/** One StaticMeshActor of the map, ready to spawn: the object's mesh at LocationCm, rotated, scaled
 *  (negative = mirrored). The UE2 PrePivot is already in the location. */
struct FL2Placement
{
	FString Actor; // the actor's export name in the map ("StaticMeshActor555")
	FString ObjectJson; // workspace-relative: the Phase 2 object that holds the mesh
	FString Mesh; // the mesh's UE name in that object (SM_...)
	FString SourceMesh; // the actor's StaticMesh reference ("package.name")
	FVector LocationCm = FVector::ZeroVector;
	FRotator Rotation = FRotator::ZeroRotator; // tile.json's rotation_deg: pitch, yaw, roll
	FVector Scale = FVector::OneVector;
	int32 SkinOverrides = 0; // per-slot material overrides (not applied: none in B01)
	bool bHidden = false;
	bool bCollideActors = true;
	bool bBlockActors = true;
	bool bBlockPlayers = true;
	bool bReplaced = false; // not placed: an effect (FL2TileEffect of the same actor) draws it instead
};

/** A particle effect placed in the world: the effect.json's Niagara system, uniformly scaled. */
struct FL2TileEffect
{
	FString Actor;      // the map actor it stands for (a flame mesh or an Emitter)
	FString EffectJson; // 20_normalized/World/Effects/<FX_name>/effect.json
	FVector LocationCm = FVector::ZeroVector;
	FRotator Rotation = FRotator::ZeroRotator;
	float Scale = 1.f;
};

struct FL2TileBsp
{
	FString ObjectJson; // 20_normalized/World/Tiles/<XX_YY>/BSP/object.json
	FVector LocationCm = FVector::ZeroVector; // where the BSP mesh's origin goes
};

enum class EL2LightEffect : uint8
{
	Steady,
	Flicker, // UE2 LT_Flicker, LT_Strobe, LT_Blink, LE_TorchWaver, LE_FireWaver
	Pulse,   // UE2 LT_Pulse, LT_SubtlePulse
};

/** A UE2 Light as S3 converted it (tile.json lights[]). */
struct FL2TileLight
{
	FString Actor;
	bool bSpot = false;
	FVector LocationCm = FVector::ZeroVector;
	FRotator Rotation = FRotator::ZeroRotator; // a spot shines along its X
	FLinearColor Color = FLinearColor::White; // brightest channel 1
	float IntensityCd = 0.f;
	float RadiusCm = 0.f;
	float ConeDeg = 0.f; // spot: outer cone half-angle
	EL2LightEffect Effect = EL2LightEffect::Steady;
	TOptional<int32> OnHour, OffHour; // L2 LightOnTime / LightOffTime (unset: always lit)
	bool bFire = false; // not a map light: normalize_world added it at a flame with none near
};

/** L2's NMovableSunLight: the direction it shines. */
struct FL2TileSun
{
	FString Actor;
	FRotator Rotation = FRotator::ZeroRotator;
	FLinearColor Color = FLinearColor::White;
	float Brightness = 0.f; // UE2 LightBrightness, 0..255
};

/** The land zone's distance fog. */
struct FL2TileFog
{
	FString Zone;
	TOptional<FLinearColor> Color; // unset: the map stores none
	float StartCm = 0.f;
	float EndCm = 0.f;
};

struct FL2TileManifest
{
	FString Tile; // XX_YY
	FString Map; // the map package ("17_25_Classic")
	double ScaleCmPerUnit = 0.0;
	TArray<FL2Placement> Placements;
	int32 Unresolved = 0; // actors S3 found no mesh for: never placed
	TOptional<FL2TileBsp> Bsp;
	TArray<FL2TileLight> Lights;
	int32 UnlitLights = 0; // LT_None lights: no light, never placed
	TOptional<FL2TileSun> Sun;
	TOptional<FL2TileFog> Fog;
	int32 Emitters = 0; // UE2 Emitter actors as recorded (an effect of each, when convertible, is in Effects)
	TArray<FL2TileEffect> Effects;
};

/** Parses and checks a tile manifest: every field the UE side uses, its types and its ranges. */
L2IMPORTCORE_API TValueOrError<FL2TileManifest, FString> ParseTileManifest(const FString& Json);

/** Reads and parses `Path`; errors name the file. */
L2IMPORTCORE_API TValueOrError<FL2TileManifest, FString> LoadTileManifest(const FString& Path);
