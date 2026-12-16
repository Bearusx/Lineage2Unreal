// `UnrealEditor-Cmd <project> -run=L2Import -workspace=<abs> -index=<abs>[,...] -report=<abs>`
#pragma once

#include "Commandlets/Commandlet.h"

#include "L2ImportCommandlet.generated.h"

UCLASS()
class UL2ImportCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UL2ImportCommandlet();
	/** 0: every object imported. 1: an object failed (see the report). 2: bad arguments or index, or
	 *  the report could not be written. */
	virtual int32 Main(const FString& Params) override;
};
