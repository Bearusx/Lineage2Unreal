using UnrealBuildTool;

public class L2ImportCommandlet : ModuleRules
{
	public L2ImportCommandlet(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		CppStandard = CppStandardVersion.Cpp20;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "L2ImportCore", "L2ImportAssets", "L2ImportWorld" });
		PrivateDependencyModuleNames.AddRange(new string[] { "UnrealEd", "Json" });
	}
}
