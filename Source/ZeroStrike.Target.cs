using UnrealBuildTool;
public class ZeroStrikeTarget : TargetRules {
 public ZeroStrikeTarget(TargetInfo Target) : base(Target) {
  Type = TargetType.Game;
  DefaultBuildSettings = BuildSettingsVersion.Latest;
  ExtraModuleNames.Add("ZeroStrike");
 }
}
