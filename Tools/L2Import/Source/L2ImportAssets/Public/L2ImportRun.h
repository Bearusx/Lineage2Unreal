// One import run: every object the given normalize indexes list, saved, with a report.
#pragma once

#include "CoreMinimal.h"
#include "L2ImportReport.h"
#include "Templates/ValueOrError.h"

struct FL2RunOptions
{
	FString Workspace;        // absolute
	TArray<FString> Indexes;  // absolute paths of 20_normalized/<Package>.index.json
	FString ContentRoot = TEXT("/Game");
	FString MastersFolder = TEXT("/Game/L2/Materials/Masters");
	int32 GcEvery = 25;       // objects between garbage collections
};

struct FL2RunArgs
{
	FL2RunOptions Options;
	FString ReportPath; // absolute
};

namespace L2ImportRun
{
/** `-workspace=<abs> -index=<abs>[,<abs>...] -report=<abs>`; values with spaces are quoted. */
L2IMPORTASSETS_API TValueOrError<FL2RunArgs, FString> ParseArgs(const FString& Params);

/** Imports each listed object once, in index order. An object that fails is reported and nothing of it
 *  is saved; the run goes on. Masters are saved at the end. Errors only for the run as a whole
 *  (no index, an unreadable or old index). */
L2IMPORTASSETS_API TValueOrError<FL2ImportReport, FString> Run(const FL2RunOptions& Options);
} // namespace L2ImportRun
