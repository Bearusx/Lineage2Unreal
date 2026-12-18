#pragma once
#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "L2ClipsCommandlet.generated.h"

UCLASS()
class UL2ClipsCommandlet : public UCommandlet
{
    GENERATED_BODY()
  public:
    UL2ClipsCommandlet();
    virtual int32 Main(const FString& Params) override;
};
