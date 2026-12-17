#pragma once
#include "CoreMinimal.h"

// Weapon and hit sounds. Every sound is synthesised in code (ZSAudioSynth.h), rendered once
// into memory the first time it's used, and replayed through a procedural sound wave, so the
// game needs no audio assets. Call these from the game thread.
namespace ZSAudio {
 // The player's own shot for weapon slot 0..2 (ZSWeapons::List), heard in the head (2D).
 void Shot(const UObject* Ctx,int32 Slot);
 // Trigger click when firing an empty magazine.
 void Dry(const UObject* Ctx);
 // Reload sequence for the slot, timed to ZSWeapons::ReloadSeconds. Stops any reload playing.
 void Reload(const UObject* Ctx,int32 Slot);
 // Cuts a reload short (weapon switched mid-reload).
 void StopReload();
 // Weapon raised after switching.
 void Equip(const UObject* Ctx);
 // Hit confirmation for the shooter: tick, headshot dink, or kill confirm.
 void Hit(const UObject* Ctx,bool bHeadshot,bool bKill);
 // Push-off scuff when jumping.
 void Jump(const UObject* Ctx);
 // Landing thud; FallSpeed is the downward speed at impact in cm/s (quiet below ~300).
 void Land(const UObject* Ctx,float FallSpeed);
 // One footstep of the player's run, quiet and in the head (2D). Volume 0..1.
 void Footstep(const UObject* Ctx,float Volume);
 // A sentinel's shot at a world position: 3D, falls off with distance, muffled behind walls.
 void BotStep(const UObject* Ctx,const FVector& At,float Speed);
 void BotReload(const UObject* Ctx,const FVector& At);
 void EnemyShot(const UObject* Ctx,const FVector& At);
 // Bomb (ZSBomb.h): the planted bomb's beep and its blast are placed in the world; the armed,
 // defused and defuse-started cues are 2D.
 void BombBeep(const UObject* Ctx,const FVector& At);
 void BombPlanted(const UObject* Ctx);
 void BombDefused(const UObject* Ctx);
 void DefuseStart(const UObject* Ctx);
 void BombBlast(const UObject* Ctx,const FVector& At);
 // Body swap (ZSSplit.h). bOwn: the player's own (heard in the head); otherwise placed at At.
 void WarpOut(const UObject* Ctx,const FVector& At,bool bOwn);
 void WarpIn(const UObject* Ctx,const FVector& At,bool bOwn);
 void EchoThrow(const UObject* Ctx,const FVector& At,bool bOwn);
 void EchoReady(const UObject* Ctx,bool bOwn);
 // Always placed in the world.
 void EchoForm(const UObject* Ctx,const FVector& At);
 void EchoShatter(const UObject* Ctx,const FVector& At);
}
