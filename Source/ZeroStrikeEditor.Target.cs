using UnrealBuildTool;
public class ZeroStrikeEditorTarget : TargetRules {
 public ZeroStrikeEditorTarget(TargetInfo Target) : base(Target) {
  Type = TargetType.Editor;
  DefaultBuildSettings = BuildSettingsVersion.Latest;
  ExtraModuleNames.Add("ZeroStrike");
 }
}
