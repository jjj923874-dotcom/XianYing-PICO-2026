using UnrealBuildTool;

public class XianYingDarkroomTourEditor : ModuleRules
{
    public XianYingDarkroomTourEditor(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivateDependencyModuleNames.AddRange(new[] {
            "Core", "CoreUObject", "Engine", "UnrealEd", "AssetRegistry", "Niagara", "NiagaraCore", "NiagaraEditor", "MeshDescription", "StaticMeshDescription"
        });
    }
}
