# Citron Spoofer

A lightweight, standalone device-id spoofer for Minecraft Bedrock (Windows). Free and open source
(GPL-3.0). Native C++ with Dear ImGui on D3D11, the same skin as the Citron client.

While Minecraft is running it attaches from the outside (**no injection**) and rewrites every copy of
your device id in the game's memory with a fresh one. Bedrock derives the id at runtime and caches
hundreds of copies, and the login reads one of those, so a single write is not enough: the sweep
replaces all of them, in both ASCII and UTF-16. A spoof takes effect on your next **reconnect**.

## Using it

1. Launch Minecraft, then open Citron Spoofer. The status pill turns green (Connected) once it attaches.
2. Press **Spoof now**, or the `Ctrl + Shift + R` hotkey. The status line reports how many copies were
   rewritten, which is the proof it worked.
3. **Reconnect to the server** for it to take effect.
4. **Manual** lets you type or paste a specific id and apply that instead.

Auto keeps **one id for the session**: once a spoof is applied it re-pins the same id if the game
re-derives the original. It does not roll a new id on its own, because a device id that changes every
few seconds is itself a flag. A new id comes from an explicit Spoof now.

If it cannot attach, run it as administrator.

### It does not detect server joins

There is no packet hook, so a server join is not observable from outside the process. Tools that do
detect joins read RakNet packets by injecting into Minecraft, which this one deliberately does not do.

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
`include/citron/font_data.h` after a font change, and `tools/gen_gear.py` regenerates the settings
gear outline from its SVG path.

### Headless checks

- `CitronSpoofer.exe --scene=<state> --shot=out.bmp` renders one UI state to a BMP without Minecraft
  (states: `auto`, `autoApplied`, `hover`, `manual`, `manualApplied`, `zero`, `hidden`, `waiting`,
  `unsupported`, `settings`).
- `CitronSpoofer.exe --probe` attaches to a running Minecraft and writes a read-only report
  (`%LOCALAPPDATA%\CitronSpoofer\spoofer-probe.json`): version, the id it found, and how many copies
  are in memory. `--probe=spoof` also performs one test spoof and reports before/after counts.
- `CitronSpoofer.exe --find=<32hex>[,<32hex>...]` counts each id's copies as ASCII, upper case, UTF-16
  and dashed across every readable region. This is the way to answer "did the spoof actually land":
  if your real id reports 0 ASCII copies, it is gone from the game.

## License

GPL-3.0. See [LICENSE](LICENSE). Fonts are OFL (see `assets/fonts/`).
