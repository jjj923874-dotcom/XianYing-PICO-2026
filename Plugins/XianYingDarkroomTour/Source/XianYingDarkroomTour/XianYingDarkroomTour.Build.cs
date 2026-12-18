using UnrealBuildTool;

public class XianYingDarkroomTour : ModuleRules
{
    public XianYingDarkroomTour(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine" });
        PrivateDependencyModuleNames.AddRange(new[] { "EnhancedInput", "HeadMountedDisplay", "InputCore", "RHI", "LevelSequence", "MovieScene", "Niagara", "ProceduralMeshComponent" });
    }
}
