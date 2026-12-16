#pragma once
#include "CoreMinimal.h"
class ANiagaraActor;
class UMaterial;
namespace L2FlameVolume
{
	UMaterial* Build(const FString& Folder, bool bMagic);
	void Attach(ANiagaraActor* Actor, UMaterial* Material, bool bMagic);
}
