using UnrealBuildTool;

public class L2ImportAssets : ModuleRules
{
	public L2ImportAssets(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		bUseUnity = false; // Import tests and implementation files have file-local helpers with shared names.
		CppStandard = CppStandardVersion.Cpp20;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "L2ImportCore" });
		PrivateDependencyModuleNames.AddRange(new string[] { "UnrealEd", "MaterialEditor", "ImageWrapper", "MeshDescription", "StaticMeshDescription", "GLTFCore", "InterchangeCore", "Json" });
	}
}
