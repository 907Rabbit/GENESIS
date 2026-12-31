using UnrealBuildTool;
using System.IO;

public class GenesisSimulation : ModuleRules
{
    public GenesisSimulation(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        bEnableExceptions = true;
        CppStandard = CppStandardVersion.Cpp20;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine" });
        string Root = Path.Combine(ModuleDirectory, "..", "..", "ThirdParty");
        PublicIncludePaths.Add(Path.Combine(Root, "GenesisCore", "include"));
        PublicIncludePaths.Add(Path.Combine(Root, "GenesisScheduler", "include"));
        PublicIncludePaths.Add(Path.Combine(Root, "GenesisR8", "include"));
        PublicIncludePaths.Add(Path.Combine(Root, "GenesisR8", "baseline"));
        bUseUnity = false;
    }
}
