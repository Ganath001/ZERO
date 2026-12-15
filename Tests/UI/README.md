# HUD preview without Unreal

`ZSHudPro.cpp` compiled against tiny stand-in headers (`stub/`) that record every rectangle,
line, triangle and text the HUD draws; `rast.py` paints them to a PNG. It checks that the code
is valid C++20 and shows the layout, but the stand-ins are not Unreal: fonts, exact text widths
and colours in the real game will differ a little.

```
g++ -std=c++20 -w -ITests/UI/stub -ISource/ZeroStrike Tests/UI/harness.cpp -o /tmp/hud
/tmp/hud 0 > /tmp/s0.txt && python3 Tests/UI/rast.py /tmp/s0.txt /tmp/hud0.png [background.png]
```
Scenes: 0 live fight, 1 practice, 2 buy phase, 3 victory, 4 low health + blackout + reload,
7 Range, 8 Free Roam. The main menu is Slate (ZSMenu.cpp) and is not drawn by this harness.
