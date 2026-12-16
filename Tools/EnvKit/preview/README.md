# Shelter kit preview (not the game)

Renders Stillpoint with the shelter kit in three.js so the look can be checked without Unreal.
`scene.py` mirrors the shapes `ZSArena.cpp` builds (keep them in step by hand), `looks.py`
pre-tints the textures like `M_ZSKit`, `index.html` draws them with the ceiling lights.
These are previews, not game screenshots: Unreal's Lumen lighting will differ.

```
cd Tools/EnvKit/preview
npm i three@0.170 playwright
cp ../../../Content/Environment/Kit/Source/Textures/* tex/   # (mkdir tex first)
python3 scene.py && python3 looks.py
SH=4 node shoot.js spawn vault mid siteA siteB     # writes shot_<view>.png
```
