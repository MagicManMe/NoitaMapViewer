# NoitaMapViewer — project context

A viewer/editor for Noita save worlds. It reads the save's chunk files directly
off disk and renders the world with SFML — no in-game mods needed. It can also
paint materials and delete chunks, writing changes back to the save.

## Build (important gotchas)

- **Dependencies come from [vcpkg](https://github.com/microsoft/vcpkg)** (SFML +
  libpng), built from source. Clone + bootstrap vcpkg once on each machine.
- **SFML is pinned to 2.6.x in `vcpkg.json` — do NOT bump to SFML 3.** The code
  uses the SFML 2 API (`window.pollEvent(event)` out-param, `sf::VideoMode(x,y)`,
  `sf::Event::MouseWheelMoved`), which SFML 3 removed. A 3.x port would be a
  separate, larger job.
- SFML's `audio` + `network` features are disabled in `vcpkg.json` (the app only
  uses `<SFML/Graphics.hpp>`); this also avoids an openal-soft/fmt build that was
  breaking vcpkg.
- Toolchain: MinGW GCC (CLion's bundled toolchain works) + Ninja.
- **`CMakePresets.json` provides the `vcpkg-mingw` preset.** Its
  `CMAKE_TOOLCHAIN_FILE` currently points at a specific vcpkg checkout — **on a
  new machine, update that path** (or change it to
  `$env{VCPKG_ROOT}/scripts/buildsystems/vcpkg.cmake` and set `VCPKG_ROOT`).
  First configure builds the deps from source (~1 min), then caches them.

Build from the CLI:
```bash
cmake --preset vcpkg-mingw
cmake --build cmake-build-debug
```

## Running

- Needs Noita's **`data.wak`** (packed vanilla assets). On first run it prompts
  via a file dialog and caches the path to `.wakpath` (git-ignored, local).
- Needs **`data/NoitaPixel.ttf`** in the working directory for on-screen text —
  it ships in the release zip, NOT this repo. Missing it isn't fatal (text is
  just blank); `/data` is git-ignored.
- Auto-locates `save00` on Windows; pass a `save00/` path as argv[1] otherwise.
- The save must **not** be open in Noita (autosaves can't be processed). A save
  with no world yet (no `world/.stream_info`) currently hard-exits.

## Architecture

Header-only, single `main.cpp` with an immediate-mode SFML render loop. State
lives in `main()` locals + a `std::vector<Chunk*>`. Three modes: View / Edit
(paint) / Delete, switched with Shift+V/E/R (see the in-app keybind overlay).

- `chunks.h` — `Chunk` struct; parse/save the compressed chunk binary; render a
  chunk to a texture (`ReloadChunkImage`).
- `materials.h` — material definitions (name → color/texture) and lookup.
- `mods.h` — modded-material discovery (see below).
- `wak.h` / `file_access.h` — the `.wak` archive, `get_file()`, fastlz + AES.
- `biomes.h`, `streaminfo.h`, `edit.h` — biome backgrounds, world metadata +
  streamed backgrounds, brush editing.
- `pngutils.h`, `aes.cpp`, `fastlz.c` — PNG I/O, decryption, decompression.

## Modded material support

Lets modded terrain (e.g. Apotheosis) render instead of the magenta
`MISSING_RESOURCE` checkerboard. Flow, in `main()`: `LoadMats` (vanilla) →
`LoadModMaterials` (mods) → `FinalizeMaterials` (resolve + textures).

- **`mods.h`**: `ParseModConfig` reads `save00/mod_config.xml` (enabled mods, in
  document = load order); each mod is resolved to a local `<gameRoot>/mods/<name>`
  or Steam workshop `steamapps/workshop/content/881100/<id>` folder; its
  `init.lua` is scanned for `ModMaterialsFileAdd("...")`, and those XMLs go
  through the same `ParseMaterialsXml` pipeline as vanilla.
- **`materials.h`**: `xml_attr` (whitespace-tolerant) + `ParseMaterialsXml`
  handle `<CellData>` and `<CellDataChild _parent=...>`; `ResolveInheritance`
  gives a child its nearest ancestor's graphics. A `name → index` map is built
  in `FinalizeMaterials` so **later (mod) definitions override vanilla**.
- **`wak.h`**: `gameRoot` is **two levels up from `data.wak`**
  (`Noita/data/data.wak` → `Noita/`), since mods live in `Noita/mods/`.
  `get_file()` falls back to disk under `gameRoot`, honoring `modRedirects`
  (`mods/<name>/` → the mod's real folder) so workshop-mod textures resolve.

Known limitations: only each mod's `init.lua` is scanned (not files it
`dofile`s); a chunk referencing a material from no loaded mod still renders
magenta.

## Tests

Two extra CMake targets (build like the app):

- **`mat_parse_test`** — unit test for the parser + inheritance against fixtures
  in `testdata/` (git-ignored; copy real mod files there — see
  `testdata/README.md`).
- **`mod_integration_test`** — end-to-end against a real Noita install (wak +
  workshop mods). Skips cleanly if Noita isn't found; override paths via argv.

Run from the project root so the fixture paths resolve.
