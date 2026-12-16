#pragma once
#include "CoreMinimal.h"

// Every gun in the game, with its price in the buy menu. The player carries two at once: a
// sidearm (key 1) and a primary (key 2). A weapon's id is its index in ZSWeapons::List.
struct FZSWeapon {
 const TCHAR* Name;
 const TCHAR* Class;  // buy-menu column: SIDEARM, SMG, RIFLE, SNIPER
 int32 Price;
 bool Primary;        // false: sidearm slot (key 1), true: primary slot (key 2)
 int32 Capacity;      // rounds per magazine
 int32 Damage;        // per hit, doubled on a headshot
 float Interval;      // seconds between shots
 uint8 Sound;         // ZSAudio sound set: 0 pistol, 1 rifle, 2 sniper
 float RunSpread;     // degrees of inaccuracy at full running speed
 float AirSpread;     // degrees of inaccuracy in the air
 float AimFov;        // field of view while right mouse is held
};

// Shields soak damage before health does.
struct FZSShield {
 const TCHAR* Name;
 int32 Price;
 int32 Amount;
};

namespace ZSWeapons {
 inline constexpr float ReloadSeconds=1.25f;
 inline constexpr float Range=11000;  // cm
 inline constexpr int32 Count=7;
 inline const FZSWeapon List[Count]={
  //  name                  class           price primary mag dmg  interval sound run   air   aim fov
  {TEXT("SIDEWINDER"),     TEXT("SIDEARM"),    0, false, 12,  34, .30f,  0, 2.2f, 5.f,  62},  // free starter pistol
  {TEXT("HORNET"),         TEXT("SIDEARM"),  500, false,  7,  55, .40f,  0, 2.8f, 6.f,  58},  // heavy pistol
  {TEXT("WASP"),           TEXT("SMG"),     1600, true,  25,  22, .07f,  1, 1.6f, 4.f,  62},  // accurate on the move
  {TEXT("RANGER"),         TEXT("RIFLE"),   2400, true,  25,  26, .10f,  1, 3.2f, 7.f,  54},
  {TEXT("AK-9 VERMILLION"),TEXT("RIFLE"),   2900, true,  30,  28, .105f, 1, 3.6f, 7.f,  48},  // the mythic rifle
  {TEXT("NEEDLE"),         TEXT("SNIPER"),  1100, true,  10,  75, .60f,  2, 5.f, 10.f,  34},  // light bolt sniper
  {TEXT("LONGSHOT"),       TEXT("SNIPER"),  4500, true,   5, 100, .85f,  2, 7.f, 12.f,  22},
 };
 inline constexpr int32 Sidewinder=0, Vermillion=4;

 inline constexpr int32 ShieldCount=2;
 inline const FZSShield Shields[ShieldCount]={
  {TEXT("LIGHT SHIELD"),  400, 25},
  {TEXT("HEAVY SHIELD"), 1000, 50},
 };
 inline constexpr int32 MaxShield=50;

 // Buy-menu items: weapon ids first, then the shields.
 inline constexpr int32 ItemCount=Count+ShieldCount;
 inline int32 Price(int32 Item){return Item<Count?List[Item].Price:Shields[Item-Count].Price;}
 inline const TCHAR* ItemName(int32 Item){return Item<Count?List[Item].Name:Shields[Item-Count].Name;}
}
