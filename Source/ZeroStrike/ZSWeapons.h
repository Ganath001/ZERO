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

// One box of a gun's placeholder shape, in cm, gun pointing along +X, up +Z.
// Used for the cube view models in hand (AZSRunner) and the outlines in the buy menu.
struct FZSGunPart {float X,Y,Z, L,W,H; float Pitch; uint8 Tone;};  // Tone 0 body, 1 dark, 2 accent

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
  {TEXT("GOLD STRIKER"),   TEXT("RIFLE"),   2900, true,  30,  28, .105f, 1, 3.6f, 7.f,  48},  // the mythic rifle (replaced the AK-9 Vermillion)
  {TEXT("NEEDLE"),         TEXT("SNIPER"),  1100, true,  10,  75, .60f,  2, 5.f, 10.f,  34},  // light bolt sniper
  {TEXT("LONGSHOT"),       TEXT("SNIPER"),  4500, true,   5, 100, .85f,  2, 7.f, 12.f,  22},
 };
 inline constexpr int32 Sidewinder=0, Vermillion=4;

 // Placeholder shapes by class.
 inline constexpr FZSGunPart PistolShape[]={{0,0,0,20,3.2f,3.8f,0,0},{-1,0,-3,17,3,2.4f,0,1},{-6,0,-8,4.5f,3,10,-14,1},{8,0,2.2f,2,1,1,0,2}};
 inline constexpr FZSGunPart SmgShape[]={{0,0,0,28,4,6.5f,0,0},{18,0,1,12,2.2f,2.2f,0,1},{5,0,-9,4,3,12,0,1},{-6,0,-7,4,3,9,-12,1},{-19,0,0,10,2,4,0,2},{2,0,4,10,1.6f,1.6f,0,2}};
 inline constexpr FZSGunPart RifleShape[]={{0,0,0,36,4.5f,7,0,0},{30,0,1,26,2.4f,2.4f,0,1},{18,0,0,18,5,6,0,2},{6,0,-10,5,3.5f,14,-14,1},{-8,0,-8,4,3,10,-12,1},{-25,0,-1,18,4,7,0,0},{0,0,4.8f,8,1.8f,2.4f,0,1}};
 // AK-9: curved magazine, red accents on the handguard and stock (buy-menu outline only).
 inline constexpr FZSGunPart AkShape[]={{0,0,0,36,4.5f,7,0,0},{30,0,1,26,2.4f,2.4f,0,1},{18,0,0,18,5,6,0,2},{6,0,-9,5,3.5f,9,-10,1},{9,0,-16,5,3.5f,8,-28,1},{-8,0,-8,4,3,10,-12,1},{-25,0,-1,18,4,7,0,2},{0,0,4.8f,8,1.8f,2.4f,0,1}};
 inline constexpr FZSGunPart SniperShape[]={{0,0,0,40,4.5f,7,0,0},{40,0,1,40,2.2f,2.2f,0,1},{2,0,7.5f,28,4.2f,4.2f,0,1},{-12,0,7.5f,2,5,5,0,2},{16,0,7.5f,2,5,5,0,2},{4,0,-8,5,3,8,0,1},{-8,0,-8,4,3,10,-12,1},{-28,0,-1,22,4.5f,8,0,0}};
 inline TArrayView<const FZSGunPart> Shape(int32 Id){
  switch(Id){
   case 0: case 1: return PistolShape;
   case 2: return SmgShape;
   case 3: return RifleShape;
   case 4: return AkShape;
   default: return SniperShape;
  }
 }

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
