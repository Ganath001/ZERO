using UnrealBuildTool;
public class ZeroStrike : ModuleRules {
 public ZeroStrike(ReadOnlyTargetRules Target) : base(Target) {
  PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
  PublicDependencyModuleNames.AddRange(new string[]{"Core","CoreUObject","Engine","InputCore","Slate","SlateCore","RenderCore","ProceduralMeshComponent","AssetRegistry"});
 }
}
