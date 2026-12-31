using UnrealBuildTool;
using System.Collections.Generic;

public class GenesisBenchmarkEditorTarget : TargetRules
{
    public GenesisBenchmarkEditorTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.V7;
        IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
        ExtraModuleNames.Add("GenesisBenchmark");
    }
}
