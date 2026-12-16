// One normalized object → its UE assets: private textures, material instances, static meshes.
#pragma once

#include "CoreMinimal.h"
#include "L2ImportReport.h"

class FL2MasterMaterials;

class L2IMPORTASSETS_API FL2ObjectImporter
{
public:
	/** `Workspace`: the pipeline workspace (absolute). `ContentRoot`: where "/Game" maps to ("/Game" in
	 *  production; a /Temp root in tests). Masters come from `Masters`, which must outlive the importer. */
	FL2ObjectImporter(FString InWorkspace, FString InContentRoot, FL2MasterMaterials& InMasters);

	/** Imports the object at `ObjectJsonRel` (workspace-relative). Order: textures, material instances,
	 *  meshes; the first error stops the object. `OutPackages` gets every package the import touched,
	 *  also on failure: save them only when the result is Ok (a failed object must not reach disk), and
	 *  release them either way (L2ImportRun clears RF_Standalone so GC frees them). */
	FL2ObjectResult Import(const FString& ObjectJsonRel, TArray<UPackage*>& OutPackages);

private:
	FString Workspace;
	FString ContentRoot;
	FL2MasterMaterials& Masters;
};
