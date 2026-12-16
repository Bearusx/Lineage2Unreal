#pragma once
#include "CoreMinimal.h"
class ANiagaraActor;
class UMaterial;
namespace L2FlameVolume
{
	UMaterial* Build(const FString& Folder, bool bBrazier);
	void Attach(ANiagaraActor* Actor, UMaterial* Material, bool bBrazier);
}
