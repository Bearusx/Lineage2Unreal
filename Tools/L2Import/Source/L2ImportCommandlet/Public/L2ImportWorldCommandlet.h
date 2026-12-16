// `UnrealEditor-Cmd <project> -run=L2ImportWorld -workspace=<abs> -map=<package> -tile=<XX_YY>[,...]
//  -report=<abs> [-check] -RenderOffscreen` (L2WorldRun.h). Needs a renderer: the Landscape merges
//  its edit layers on the GPU.
#pragma once

#include "Commandlets/Commandlet.h"

#include "L2ImportWorldCommandlet.generated.h"

UCLASS()
class UL2ImportWorldCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UL2ImportWorldCommandlet();
	/** 0: every tile imported (or checked). 1: a tile failed (see the report). 2: bad arguments, the
	 *  map could not be opened, created or saved, or the report could not be written (no report). */
	virtual int32 Main(const FString& Params) override;
};
