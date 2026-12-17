# Playing online with friends

Zero Strike plays online as a **listen server**: one person hosts (their game is the server) and up
to three friends join. Sessions use **Steam's free test app (id 480, "Spacewar")**, so nobody pays
anything and nobody needs a VPN. Without Steam running the game finds games on the same LAN instead.

## Everyone needs
- The Steam client running and signed in (any free account).
- The same build of the game (send friends the same zip).

## How to play
1. Host: open the menu (Esc). Under **PLAY ONLINE** press **HOST COMPETITIVE**, **HOST TEAMS**
   or **HOST FFA**. The map reloads and you're in.
2. Friends: press **JOIN A FRIEND'S GAME**. It finds a Zero Strike game and joins it. Or, in the
   Steam friends list, right-click the host and **Join game**, or accept an invite the host sends
   with **INVITE FRIENDS** in the menu (or Shift+Tab).
3. Competitive and Teams games open in the **lobby**: everyone picks **JOIN BLUE** or **JOIN
   RED** and presses **READY**; the host can switch the mode (Competitive / Teams) and the bots'
   difficulty (Easy / Normal / Hard), then presses **START MATCH** (it doesn't have to wait for
   everyone to be ready). Free-for-all starts straight away.
4. **SWITCH TEAM** changes sides. **LEAVE** (or picking a solo mode) goes back to a solo game.
   If the host quits, everyone lands back in a solo game with a message.

LAN or direct: open the console (~) and type `open 192.168.1.20` (the host's address, port 7777).

## The modes
- **Competitive**: Blue vs Red, five a side, bots fill every slot a friend doesn't. Rounds with
  the bomb: 20 s buy phase behind the barriers (B to buy), then 100 s. Blue attacks rounds 1-6,
  Red after halftime. The carrier holds **E** inside site A or B for 4 s to plant (**G** drops
  it); defenders hold **E** at the bomb for 7 s to defuse. A round ends when a whole side is
  down, on time (defenders win), on the defuse or on the blast. First to 7. No respawns in a
  round: watch a teammate (click to switch). Money as offline: win 3000, loss 1900/2400/2900,
  kill 200, plant 300; back to 800 and pistols at halftime.
- **Teams**: the same sides and bots, team deathmatch to 40 kills, 3 s respawns, money per kill
  (300, +100 head shot, 250 on death), buying for 20 s after each spawn.
- **Free-for-all**: friends only, no bots, everything free, 3 s respawns.
- All modes: head shots double damage; shield soaks damage first; Tab for the scoreboard.
- Pings (Competitive and Teams): **middle mouse** marks ENEMY HERE where you aim. Hold **Z**,
  move the mouse toward a choice and let go: up ENEMY HERE, down right GO HERE, down left NEED
  HELP (at your feet). Only your team sees them, for 5 s, with a line in the kill feed.
- Body swap (**X**) and smoke / flash (**4** / **5**) work online as offline. Body 2 can be shot
  down by enemies; killed with body 2 standing, you warp into it (the host decides both).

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
