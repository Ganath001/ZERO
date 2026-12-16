using UnrealBuildTool;
public class ZeroStrike : ModuleRules {
 public ZeroStrike(ReadOnlyTargetRules Target) : base(Target) {
  PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
  // Each .cpp keeps its own file-local helpers (colours, button styles), so build them one by one.
  bUseUnity = false;
  PublicDependencyModuleNames.AddRange(new string[]{"Core","CoreUObject","Engine","InputCore","Slate","SlateCore","RenderCore","ProceduralMeshComponent","AssetRegistry","PhysicsCore"});
 }
}
