#include "ZeroStrike.h"
#include "Modules/ModuleManager.h"

#include "Misc/PackageName.h"
#include "UObject/CoreRedirects.h"

// UE 5.9 shared template files can be installed directly below /Game/Mannequins.
// Their serialized skeleton, physics and material references still use /Game/Characters.
class FZeroStrikeModule final : public FDefaultGameModuleImpl {
public:
 virtual void StartupModule() override {
  FDefaultGameModuleImpl::StartupModule();
  if(!FPackageName::DoesPackageExist(TEXT("/Game/Characters/Mannequins/Meshes/SK_Mannequin")) &&
     FPackageName::DoesPackageExist(TEXT("/Game/Mannequins/Meshes/SK_Mannequin"))){
   TArray<FCoreRedirect> Paths;
   Paths.Emplace(ECoreRedirectFlags::Type_Package|ECoreRedirectFlags::Option_MatchPrefix,
    FString(TEXT("/Game/Characters/Mannequins/")),FString(TEXT("/Game/Mannequins/")));
   FCoreRedirects::AddRedirectList(Paths,TEXT("ZeroStrikeTemplatePaths"));
  }
 }
};
IMPLEMENT_PRIMARY_GAME_MODULE(FZeroStrikeModule, ZeroStrike, "ZeroStrike");
