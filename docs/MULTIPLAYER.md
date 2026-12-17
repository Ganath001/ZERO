# Playing online with friends

Zero Strike plays online as a **listen server**: one person hosts (their game is the server) and up
to three friends join. Sessions use **Steam's free test app (id 480, "Spacewar")**, so nobody pays
anything and nobody needs a VPN. Without Steam running the game finds games on the same LAN instead.

## Everyone needs
- The Steam client running and signed in (any free account).
- The same build of the game (send friends the same zip).

## How to play
1. Host: open the menu (Esc), under **PLAY ONLINE** press **HOST**. The map reloads and you're in.
2. Friends: press **JOIN FRIEND**. It finds a Zero Strike game and joins it. Or, in the Steam
   friends list, right-click the host and **Join game**, or accept an invite the host sends with
   Shift+Tab.
3. **LEAVE GAME** in the menu (or picking a solo mode) goes back to a solo game.

LAN or direct: open the console (~) and type `open 192.168.1.20` (the host's address, port 7777).

## The mode (first version)
- Free-for-all on Stillpoint: no bots, every player for themselves.
- Everything in the buy menu (B) is free. Respawn after 3 s at the spawn spot farthest from others.
- Head shots do double damage; shield soaks damage first.
- Hold **Tab** for the scoreboard; kills show top right.
- Not online yet: body swap (X), smoke and flash grenades, Competitive rounds and the bomb, bots.

## How it works (for code)
- `ZSNet.h/.cpp` `UZSNet` (game instance subsystem): Host / Join / Leave, Steam invites, status
  line, kill feed. Session setting `ZSGAME=ZEROSTRIKE` filters out other games on app 480.
- `AZSMode::Find` returns the game mode on the host and a local copy on a guest (guests have no
  game mode); every machine builds the level itself (`AZSMode::BuildWorld`), nothing of the
  level is replicated. `EZSPlay::Online` is the mode; `AZSMode::StartOnline` removes the bots.
- `ZSRunnerNet.cpp`: replication of HP / Shield / Kills / Deaths, `ServerFire` (host checks fire
  rate, distance and walls, "favour the shooter"), death and respawn, remote bodies (full
  mannequin in red, legs animated from velocity).
- `UZSMovement`: walk and aim travel with each move as custom compressed flags, so host and guest
  agree on speed (no rubber-banding when walking). Dash is sent to the host too.
- Config: `Config/DefaultEngine.ini` (Steam + SteamSockets, net rates), plugins in
  `ZeroStrike.uproject`, modules in `ZeroStrike.Build.cs`.

## Packaging a build for friends
Package **Development** (not Shipping: a Shipping build refuses to start outside Steam unless the
game has its own Steam app id). The engine writes `steam_appid.txt` (480) next to the exe on start.
