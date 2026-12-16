using UnrealBuildTool;

public class L2ImportAssets : ModuleRules
{
	public L2ImportAssets(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		CppStandard = CppStandardVersion.Cpp20;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "L2ImportCore" });
		PrivateDependencyModuleNames.AddRange(new string[] { "UnrealEd", "MaterialEditor", "ImageWrapper", "MeshDescription", "StaticMeshDescription", "GLTFCore", "InterchangeCore", "Json" });
	}
}
