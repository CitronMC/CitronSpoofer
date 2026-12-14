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

Auto rolls a **new id on every server join**, and re-pins that id if the game re-derives the original
while you are playing. Attaching to a game already in progress is deliberately not treated as a join,
so it never rewrites anything the moment it starts: the first write comes from a join or from Spoof
now.

If it cannot attach, run it as administrator.

### How it detects a server join

Without injecting there is no packet hook, so it watches the `ServerAddress` string that Bedrock's
client data carries in memory. That field exists around the login handshake and is cleared once you
are in, so it going from empty to a host is a join, and rejoining the same server works for the same
reason. Tools that detect joins by reading RakNet packets do it by injecting into Minecraft, which
this one deliberately does not do.

## Updates

Download it from [citron.lol](https://citron.lol). With **Auto update** on (in Settings, on by
default) it checks citron.lol at startup, downloads a newer build if there is one, checks it against
the sha256 the site publishes, and swaps it in beside the running copy. **Restart**, or simply the next
launch, runs it. With the switch off it never checks on its own, and **Check now** still works. It
only ever downloads from citron.lol, and only the file the manifest there names.

A copy you build yourself starts with Auto update **off**, because an update is the official build
and installing it replaces yours. Turn it on in Settings if that is what you want.

## Building

MinGW-w64 (g++ 13+), C++20:

```bash
./build_mingw.sh          # -> build/CitronSpoofer.exe
./build_mingw.sh tests    # the update manifest tests
```

or with MSVC via CMake:

```bash
cmake -B build-msvc -G Ninja
cmake --build build-msvc
```

The UI faces are compiled in, so the exe runs on its own. `tools/embed_fonts.py` regenerates
`include/citron/font_data.h` after a font change, and `tools/gen_gear.py` and `tools/gen_icons.py`
regenerate the settings gear and the other icons from their SVG paths.

### Publishing a release

For maintainers. Bump `kVersion` and `kVersionName` in `include/citron/version.h` (and the version
in `citron.rc`), then make the official build, which is the only kind `tools/publish.py` accepts:

```bash
SPOOF_OFFICIAL=1 ./build_mingw.sh
```

Then stage the exe and its manifest into a checkout of the citron.lol website repository (private)
and deploy the site from its `main`:

```bash
python tools/publish.py --site-dir <website checkout>/apps/website/public
```

Installed copies only take a release whose `kVersion` is higher than their own.

### Headless checks

- `CitronSpoofer.exe --scene=<state> --shot=out.bmp` renders one UI state to a BMP without Minecraft
  (states: `auto`, `autoApplied`, `hover`, `manual`, `manualApplied`, `zero`, `hidden`, `waiting`,
  `unsupported`, `settings`, plus `updateAvailable`, `updateDownloading`, `updateReady` and
  `updateFailed`, which open settings with the update line forced into that stage).
- `CitronSpoofer.exe --probe` attaches to a running Minecraft and writes a read-only report
  (`%LOCALAPPDATA%\CitronSpoofer\spoofer-probe.json`): version, the id it found, and how many copies
  are in memory. `--probe=spoof` also performs one test spoof and reports before/after counts.
- `CitronSpoofer.exe --find=<32hex>[,<32hex>...]` counts each id's copies as ASCII, upper case, UTF-16
  and dashed across every readable region. This is the way to answer "did the spoof actually land":
  your real id has to read 0 in **every** column, not just ASCII, since a UTF-16 copy is a real leak.
  A non-hex argument is searched literally, which is how to check a JSON key exists at all.
- `CitronSpoofer.exe --servers` dumps every `ServerAddress` occurrence with its address and value,
  empty ones included, for seeing exactly what the join watcher is looking at.

## License

GPL-3.0. See [LICENSE](LICENSE). Fonts are OFL (see `assets/fonts/`).
