#pragma once
#include "CoreMinimal.h"

// Weapon stats. A weapon's slot is its index here: keys 1, 2, 3 pick slots 0, 1, 2.
struct FZSWeapon {
 const TCHAR* Name;
 int32 Capacity;  // rounds per magazine
 int32 Damage;    // per hit, doubled on a headshot
 float Interval;  // seconds between shots
};

namespace ZSWeapons {
 inline constexpr int32 Count=3;
 inline constexpr float ReloadSeconds=1.25f;
 inline constexpr float Range=11000;  // cm
 inline const FZSWeapon List[Count]={
  {TEXT("SIDEWINDER"),12,34,.30f},
  {TEXT("AK-9 VERMILLION"),30,28,.105f},  // default primary rifle
  {TEXT("LONGSHOT"),5,100,.85f},
 };
}
