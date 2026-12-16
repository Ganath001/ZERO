#pragma once
#include "CoreMinimal.h"

class AZSMode;

// Automated screenshots for checking the look without anyone at the keyboard.
//
//   UnrealEditor.exe ZeroStrike.uproject -game -ZSPlay=2 -ZSShots="x,y,z,yaw,pitch;..." -ZSQuit
//
// -ZSPlay=1|2|3 skips the menu (Competitive, Free Roam, Range). -ZSShots moves the player to
// each spot (cm, degrees), waits for the image to settle and saves Saved/Screenshots/ZS_<n>.png.
// With no position list it takes one shot from the spawn. -ZSQuit closes the game after the
// last shot. -ZSShotDelay=<seconds> sets the settle time (default 4).
namespace ZSCapture {
 // Called from AZSMode::BeginSession and every AZSMode::Tick.
 void Begin(AZSMode* Mode);
 void Tick(AZSMode* Mode,float Dt);
}
