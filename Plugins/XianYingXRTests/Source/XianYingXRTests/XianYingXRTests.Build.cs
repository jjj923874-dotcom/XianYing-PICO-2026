using UnrealBuildTool;

public class XianYingXRTests : ModuleRules
{
    public XianYingXRTests(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivateDependencyModuleNames.AddRange(new[]
        {
            "Core", "CoreUObject", "Engine", "EnhancedInput", "HeadMountedDisplay",
            "InputDevice", "LiveLinkInterface", "OpenXRHandTracking", "XRBase"
        });
        if (Target.Platform == UnrealTargetPlatform.Android)
        {
            PrivateDependencyModuleNames.Add("AndroidPermission");
        }
    }
}
