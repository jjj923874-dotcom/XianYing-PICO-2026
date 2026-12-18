using UnrealBuildTool;

public class XianYing : ModuleRules
{
    public XianYing(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new string[] { "Core","CoreUObject","Engine","InputCore","HeadMountedDisplay","XRBase","ProceduralMeshComponent","XianYingDarkroomTour" });
    }
}
