// What one commandlet run imported (schemas/ue-import-report.schema.json v1).
#pragma once

#include "CoreMinimal.h"

struct FL2MeshBounds
{
	FString Mesh; // SM_ name
	FVector3f MinCm = FVector3f::ZeroVector;
	FVector3f MaxCm = FVector3f::ZeroVector;
	int32 Sections = 0;
};

struct FL2ObjectResult
{
	FString ObjectJson; // workspace-relative
	TArray<FString> Assets; // package paths saved
	TArray<FL2MeshBounds> Meshes;
	TArray<FString> Warnings;
	TArray<FString> Errors; // non-empty = the object failed and nothing of it was saved

	bool Ok() const { return Errors.IsEmpty(); }
};

struct L2IMPORTCORE_API FL2ImportReport
{
	TArray<FL2ObjectResult> Objects;
	double Seconds = 0.0;
	int64 PeakMemoryMiB = 0;

	int32 FailedCount() const;
	FString ToJson() const;
	/** Writes `<Path>.part`, then moves it over `Path`. On failure returns false with `Error` set. */
	bool WriteAtomic(const FString& Path, FString& Error) const;
};
