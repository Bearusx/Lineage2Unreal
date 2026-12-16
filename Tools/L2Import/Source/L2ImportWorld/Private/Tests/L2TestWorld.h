// An editor world for one test, with its own world context; destroyed with the test's scope.
#pragma once

#include "CoreMinimal.h"
#include "Engine/Engine.h"
#include "Engine/World.h"

struct FL2TestWorld
{
	UWorld* World = nullptr;

	explicit FL2TestWorld(const TCHAR* Name)
	{
		World = UWorld::CreateWorld(EWorldType::Editor, false, Name);
		GEngine->CreateNewWorldContext(EWorldType::Editor).SetCurrentWorld(World);
	}
	~FL2TestWorld()
	{
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
	}
	FL2TestWorld(const FL2TestWorld&) = delete;
	FL2TestWorld& operator=(const FL2TestWorld&) = delete;
};
