using UnrealBuildTool;

public class GenesisBenchmark : ModuleRules
{
    public GenesisBenchmark(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "InputCore", "RenderCore", "RHI", "ProceduralMeshComponent", "GenesisSimulation" });
        if (Target.Platform == UnrealTargetPlatform.Win64)
        {
            PublicSystemLibraries.Add("hid.lib");
            PublicSystemLibraries.Add("setupapi.lib");
        }
    }
}
