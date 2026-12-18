#pragma once
#include "CoreMinimal.h"

// Local preview only. The server remains authoritative for live travel and doors.
namespace L2IslandRoute
{
bool Find(const FVector& Feet, const FVector& Goal, TArray<FVector>& Path);
}
