using System.IO;
using UnrealBuildTool;

public class L2ImportWorld : ModuleRules
{
	public L2ImportWorld(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		bUseUnity = false; // Import tests and implementation files have file-local helpers with shared names.
		CppStandard = CppStandardVersion.Cpp20;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "L2ImportCore", "Landscape" });
		PrivateDependencyModuleNames.AddRange(new string[] { "UnrealEd", "MaterialEditor", "Foliage", "RHI", "L2ImportAssets", "Json", "MeshDescription", "StaticMeshDescription", "ImageWrapper", "RenderCore", "Niagara", "NiagaraCore", "NiagaraShader", "NiagaraEditor" });
		// Niagara's lightweight (stateless) emitters are declared under Internal/, which UBT only exposes to engine
		// modules; their classes are exported (NIAGARA_API), so the fire and effect builders include them directly.
		PrivateIncludePaths.Add(Path.Combine(EngineDirectory, "Plugins/FX/Niagara/Source/Niagara/Internal"));
		PrivateIncludePaths.Add(Path.Combine(EngineDirectory, "Plugins/FX/Niagara/Source/NiagaraShader/Internal"));
	}
}
