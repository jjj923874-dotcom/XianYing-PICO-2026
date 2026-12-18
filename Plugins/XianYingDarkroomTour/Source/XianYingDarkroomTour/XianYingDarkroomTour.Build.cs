using UnrealBuildTool;

public class XianYingDarkroomTour : ModuleRules
{
    public XianYingDarkroomTour(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine" });
        PrivateDependencyModuleNames.AddRange(new[] { "EnhancedInput", "HeadMountedDisplay", "InputCore", "LevelSequence", "MovieScene", "Niagara", "UMG", "Slate", "SlateCore", "RenderCore", "ProceduralMeshComponent" });
    }
}
