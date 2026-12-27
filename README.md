# OctoWarp

A native C++20 and Qt 6 desktop editor for Scratch 3 projects, laid out like TurboWarp. It does not embed a browser.

![OctoWarp showing Lagoon](preview.png)

## Download

Get the newest version from [Releases](https://github.com/FinalBossHabitat/OctoWarp/releases/latest):

- **Windows:** unpack `OctoWarp-Windows.zip` and start `octowarp.exe` in it.
- **Linux (x86-64):** make `OctoWarp-Linux-x86_64.AppImage` executable and start it. It needs glibc 2.39 or newer, such as Ubuntu 24.04, Fedora 40, Debian 13 or a current Arch.

## Build and run

Install CMake 3.20+, pkg-config, Qt 6.5+ development packages for Widgets, Concurrent, Network, SVG, QML and OpenGL, and the development files of libzip, SDL3 and libsndfile. Python 3 is used for tests and benchmarking. Text to Speech uses `espeak-ng` when it is installed.

```sh
cmake -S . -B build
cmake --build build --parallel 6
./build/octowarp
./build/octowarp Lagoon.sb3
```

### Windows

Every push builds a Windows version on GitHub. Download `OctoWarp-Windows` from the run under Actions. To build it yourself, use MSYS2 UCRT64 with the packages listed in `.github/workflows/build.yml`, then run `package-windows.sh`.

## What it does

- **Code:** drag, snap, nest, copy, comment and run blocks. Right-click a block to switch it to a similar one. Variables, lists, tables, messages and custom blocks, including `return`. Find bar and backpack. A Variables tab shows every value.
- **Core blocks beyond Scratch:** temporary variables (Variables), stretch (Looks), extra maths (Operators) and Clones+ (Control). They save under the names the TurboWarp extensions use, with the addresses TurboWarp loads them from.
- **Tables:** rows and columns of values with their own blocks, stage monitors, a grid editor, loops over rows and columns, column maths, and CSV and JSON import and export.
- **Running:** the core Scratch blocks plus Pen, Music, Text to Speech, Makey Makey and the TurboWarp blocks. Clones, monitors, turbo mode, pause, custom frame rate, interpolation, custom stage size and removable limits.
- **Costumes:** draw or upload. Vector and bitmap editing, HD upload that keeps every pixel, a brush that draws shapes, an outline pen that joins lines, polygons, stars, ready-made shapes and arrows, point-by-point reshaping, gradients, smoothing, combining shapes, text styles, snapping, onion skinning and a canvas of any color. The buttons beside the canvas optimize, resize and recolor costumes, change fonts, set line widths and blend modes, and turn lines and text into shapes.
- **Colors and fonts:** pick colors as HSB, RGB, OKHSL or hex, with opacity. Uploaded fonts are saved in the project and shared by all costumes.
- **Sounds:** upload, trim and change the volume. Opens WAV, MP3, OGG and FLAC. New and edited sounds are saved as MP3.
- **Layers:** a tree of the groups and shapes of a vector costume. Select, rename, hide, and drag to reorder or regroup.
- **Stage:** drawn by the graphics card, with a fallback to the processor. Drag the divider next to it to change its size; double-click it for the real size.
- **Settings > Size, scrolling and graphics:** size of the interface (fits the screen at first), scrolling speed, graphics card, smooth edges, sharp pen lines, soft bitmaps and smoother movement.
- **Addons:** on or off in the Addons window. The defaults come from `addons.json`, a TurboWarp addon settings file, and other settings files can be imported.
- **Languages:** English and Korean.
- **Projects:** sprite import and export, undo for edits, restore points, light and dark themes.
- **Built-in extensions:** native versions of Animated Text, Clipping & Blending, Tint, Sprite VFX, JSON, Local Storage, Files, Text Loader and Asset Manager.
- **Web downloads:** off by default. Turn them on in Advanced Settings; each new site is asked about first.
- **Custom extensions:** other JavaScript files run in an engine without file access. They can download only through the same permission.

## Limits

- Tables exist only in OctoWarp. TurboWarp and Scratch cannot open a project that uses table blocks. A table holds up to 200,000 cells.
- Scratch 2 files (`.sb2`) are not opened.
- Video sensing, Translate and the hardware extensions other than Makey Makey are missing. Their blocks are kept in the file.
- Other extensions that need unsandboxed access only partly work. "Run without sandbox" lets them load, but the inner parts of TurboWarp are not there.
- There is no sprite, costume, backdrop or sound library.
- Cloud variables stay on this computer.
- There is no packager.

## Verification

```sh
ctest --test-dir build --output-on-failure
python3 benchmark.py build/octowarp
QT_QPA_PLATFORM=offscreen build/octowarp --run project.sb3 300
```

`--run` presses the green flag, runs up to the given number of frames and prints every variable, list and table. The benchmark opens a generated project with 101 targets and 64 MiB of unused data, and compares that with reading every file in the archive.
