# Zero Strike solo playtest

Run ZeroSolo.exe locally on Windows x64. It uses Win32 and OpenGL and needs no engine, assets or network. The Windows preview uses the Stillpoint wall runs, site centers, spawn points, cover and lighting locations from main at 9557e818. It shares FZSDrill with the Unreal project. The two renderers, bot movement and controls are separate implementations.

Press Enter, B to spend 400 credits on 50 armor, then F to start early. The shop closes automatically at 25 seconds. Win three rounds. Clear five bots or hold E for three uninterrupted seconds inside the orange or turquoise ring and survive 12 more seconds. The active link continues through overtime. Each round starts with fresh health and no armor. Credits carry between rounds.

WASD move, mouse look, left click fire, right click zoom, R reload, 1/2/3 switch, Shift run, Ctrl crouch, Space jump, Q dash. In the Windows preview, +/- changes sensitivity, [ and ] adjust FOV, V toggles camera motion, M mutes, Esc pauses, Enter resumes and Alt+F4 exits. The radar intentionally reveals bots for solo practice.

## Rebuild

From Playtest on Windows with VS 2026 Community C++ tools, run build.cmd RulesTest then build.cmd ZeroSolo. Run ZeroSolo.exe --test to check the simulation and --render to write a preview.bmp test frame. Run ZeroSolo.exe without options to play.

## Unreal

Open ZeroStrike.uproject with UE 5.9, build the Development Editor target and press Play. Enter leaves practice. The editor uses the shared round rules and Claude's Stillpoint geometry. The preview-only radar, sounds and pause menu are independent. No network match or human defender mode yet.

The gameplay branch starts at the split-module commit 67e53cd. The integration includes the map merged on main at 9557e818. Stillpoint.h is the corresponding Windows geometry snapshot. The game mode discovers SpawnBarrier actors after arena construction. It freezes movement during shopping and toggles the visual gates. It recognizes the Stillpoint spawn coordinates in e374ea5. Tagged ZS.SiteA and ZS.SiteB actors override the defaults. Use one floor-level marker per site. Zones have a 300 cm radius. This is a single-player link drill, not a multiplayer plant/defuse system.

