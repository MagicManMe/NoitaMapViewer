# Test data drop folder (for modded-material support)

Copy the files below from your gaming machine into the matching subfolders here.
This lets the parser be built + tested against the real Apotheosis format
**without Noita installed on this dev machine.** Nothing here is committed by
default (see .gitignore) — it's local test fixtures.

## 1. Enabled-mods config  ->  testdata/config/
The file that lists enabled mods + load order. Likely one of:
- `<LocalLow>/Nolla_Games_Noita/save00/mod_config.xml`
- `<LocalLow>/Nolla_Games_Noita/mod_config.xml`
Copy whichever exists (both is fine).

## 2. Apotheosis mod files  ->  testdata/mods/Apotheosis/
From the Apotheosis mod folder (Noita/mods/Apotheosis/ or the workshop copy):
- `init.lua`            (so I can see the ModMaterialsFileAdd(...) calls)
- `mod.xml`
- the materials XML file(s) init.lua registers (e.g. files/**/materials*.xml)
- a couple of the PNG textures those materials reference (whatever texture_file points at)
- a `dir_listing.txt` — output of listing the mod folder recursively, so I can
  see how texture_file paths map to real files. Generate with:
      (in the mod folder)  Get-ChildItem -Recurse -File | Resolve-Path -Relative > dir_listing.txt

## 3. A modded save chunk  ->  testdata/save00/world/
- 2-5 `.png_petri` files from a save that used Apotheosis materials
  (any world_*.png_petri that has modded terrain in it).
- If easy: also `world_pixel_scenes.bin` and `.stream_info` from that save's world/.

## 4. (optional) full data.wak path note
Not needed here if you already have one on the gaming machine, but if you want me
to test end-to-end, a small `data.wak` copy would let me run the whole pipeline.
