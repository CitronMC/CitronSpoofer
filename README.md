# Citron Spoofer

A lightweight, standalone device-id spoofer for Minecraft Bedrock (Windows). Free and open source
(GPL-3.0). Native C++ with Dear ImGui on D3D11, the same skin as the Citron client.

It does two things, one for the running game and one for the disk:

- **Memory spoof.** While Minecraft is running it attaches from the outside (no injection) and rewrites
  every copy of your device id in the game's memory with a fresh random one. Bedrock derives the id at
  runtime and caches many copies, and the login reads one of those, so the tool sweeps them all. This
  takes effect on the next **reconnect**.
- **Disk cleanup.** With Minecraft **closed** it removes the persistent identity and tracking files
  (`clientId.txt` and friends) from every data root on the machine, including each LeviLauncher version's
  own root, so the game regenerates a clean identity on the next launch. This takes effect on a full
  **restart**.

## Using it

1. Launch Minecraft, then open Citron Spoofer. The status pill turns green (Connected) once it attaches.
2. **Auto** is the default: leave it on and every server join gets a fresh id. Or press **Spoof now** /
   the `Ctrl + Shift + R` hotkey to spoof immediately.
3. **Manual** lets you type or paste a specific id and Apply it.
4. Reconnect to the server for a memory spoof to take effect.
5. To also clear the persistent id, close Minecraft, open the Disk panel, and delete the identity files,
   then start Minecraft again.

If the tool cannot attach, run it as administrator.

## Building

MinGW-w64 (g++ 13+), C++20:

```bash
./build_mingw.sh          # -> build/CitronSpoofer.exe
```

or with MSVC via CMake:

```bash
cmake -B build-msvc -G Ninja
cmake --build build-msvc
```

The UI faces are compiled in, so the exe runs on its own. `tools/embed_fonts.py` regenerates
`include/citron/font_data.h` after a font change.

### Headless checks

- `CitronSpoofer.exe --scene=<state> --shot=out.bmp` renders one UI state to a BMP without Minecraft
  (states: `auto`, `manual`, `manualApplied`, `zero`, `hidden`, `closed`, `roots`, `confirm`,
  `unsupported`, `settings`, `hover`).
- `CitronSpoofer.exe --probe` attaches to a running Minecraft and writes a read-only report
  (`%LOCALAPPDATA%\CitronSpoofer\spoofer-probe.json`): version, the id it found, and how many copies are
  in memory. `--probe=spoof` also performs one test spoof and reports the before/after counts.

## License

GPL-3.0. See [LICENSE](LICENSE). Fonts are OFL (see `assets/fonts/`).
