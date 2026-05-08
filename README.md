# tally-obs

An OBS Studio plugin that draws a colored border around projector
windows showing the live (Program) or Preview scene — a tally light
on the projector itself.

This replaces [norihiro/obs-tally](https://github.com/norihiro/obs-tally)
which is no longer available. Behaviour is intentionally similar:

- **Red** border on any windowed or fullscreen projector that is
  showing the current Program scene.
- **Green** border on any projector showing the Preview scene
  (Studio Mode only).
- The dedicated **Program** and **Preview** projectors are also
  bordered.
- Multiview projectors are left alone.

Colors and thickness are configurable from `Tools → Tally Border
Settings...`.

## How it works

The plugin scans top-level Qt windows for OBS's `OBSProjector` class
and attaches a frameless, click-through, always-on-top overlay window
that mirrors each projector's geometry and paints a hollow rectangle
in the appropriate color. State is recomputed on the OBS frontend
events `PREVIEW_SCENE_CHANGED`, `SCENE_CHANGED`,
`STUDIO_MODE_ENABLED/DISABLED` and `TRANSITION_STOPPED`.

Projector → scene matching is done by parsing the projector's
window title (last `" - <name>"` segment, plus `(Program)` /
`(Preview)` suffix detection). The default heuristics target the
English locale; non-English users may need to adjust source until a
locale override is exposed in settings.

## Building (macOS)

Requirements:

- macOS 11 or newer
- Xcode Command Line Tools
- [Homebrew](https://brew.sh)
- An installed copy of OBS Studio at `/Applications/OBS.app`

Install build dependencies, the OBS source headers, and a Qt that
matches your installed OBS (Qt 6.8.3 for OBS 32):

```sh
brew install cmake simde
git clone --depth=1 https://github.com/obsproject/obs-studio.git external/obs-studio

# Qt that matches OBS exactly. Building against Homebrew's qt@6 (Qt 6.11)
# will compile but the resulting plugin will fail to load with "Symbol not
# found: QPainter::doSetPen" because OBS bundles older Qt at runtime.
mkdir -p external/obs-deps-qt6
curl -fsSL https://github.com/obsproject/obs-deps/releases/download/2025-08-23/macos-deps-qt6-2025-08-23-arm64.tar.xz \
    | tar -xJ -C external/obs-deps-qt6
```

Configure and build:

```sh
./build.sh
```

The resulting bundle `tally-obs.plugin` is copied to
`~/Library/Application Support/obs-studio/plugins/`. Restart OBS to
load it.

## Building (Linux)

```sh
cmake -S . -B build
cmake --build build -j
sudo cmake --install build
```

`libobs-dev` and `obs-studio-dev` (or distro equivalents) plus Qt 6
development packages are required.

## Building (Windows)

Not yet packaged. The CMake project should configure against an OBS
dev install if `libobs_DIR` and `obs-frontend-api_DIR` point at the
right CMake config files; PRs welcome.

## License

GPL-2.0-or-later. See [LICENSE](./LICENSE).
