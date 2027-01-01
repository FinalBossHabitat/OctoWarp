# OctoWarp

A native C++20 and Qt 6 desktop editor for Scratch 3 projects, laid out like TurboWarp. It does not embed a browser.

![OctoWarp showing Lagoon](docs/preview.png)

## Download

Get the newest version from [Releases](https://github.com/FinalBossHabitat/OctoWarp/releases/latest):

- **Windows:** unpack `OctoWarp-Windows.zip` and start `octowarp.exe` in it.
- **macOS (Apple silicon):** unpack `OctoWarp-macOS.zip` and open `OctoWarp.app`. It is not signed by Apple, so the first time, right-click it and choose Open. It does not update itself.
- **Linux (x86-64):** make `OctoWarp-Linux-x86_64.AppImage` executable and start it. It needs glibc 2.39 or newer, such as Ubuntu 24.04, Fedora 40, Debian 13 or a current Arch.

OctoWarp looks for a new version when it starts and offers to install it with one click. Settings > "Tell me about new versions" turns that off, and "Look for updates..." looks right away. To do so it asks GitHub for the newest release and sends nothing about you.

## Build and run

Install CMake 3.20+, pkg-config, Qt 6.5+ development packages for Widgets, Concurrent, Network, SVG, QML and OpenGL, and the development files of libzip, SDL3, libsndfile, libvpx and Opus. Python 3 is used for tests and benchmarking. Text to Speech uses `espeak-ng` when it is installed.

```sh
cmake -S . -B build -G Ninja
cmake --build build
./build/octowarp
./build/octowarp examples/Lagoon.sb3
```

Common headers are precompiled (`-DOCTOWARP_PRECOMPILE=OFF` turns that off), and `ccache` is used when it is installed. Without Ninja, leave out `-G Ninja` and add `--parallel` to the second command.

### Windows

Every push builds a Windows version on GitHub. Download `OctoWarp-Windows` from the run under Actions. To build it yourself, use MSYS2 UCRT64 with the packages listed in `.github/workflows/build.yml`, then run `packaging/package-windows.sh`.

## Folders

- `src/`: the program. `base` has languages and addon settings, `ui` shared widgets, `project` the file format, `drawing` vector graphics, `runtime` everything that runs a project, `blocks` the script area, `stage` the stage, `costumes` the costume editor and `editor` the main window with its dialogs.
- `resources/`: icons, addon defaults and the desktop entry.
- `packaging/`, `tests/`, `examples/` and `docs/`.

## What it does

- **Code:** drag, snap, nest, copy, comment and run blocks. Right-click a block to switch it to a similar one. Variables, lists, tables, messages and custom blocks, including `return`. Find bar, and a backpack that is off at first. The script list beside the script area shows every script of the sprite by kind and jumps to it. Every script stands on a tinted area with its comment above it, and scripts and blocks with others inside can be folded. A Variables tab shows every value.
- **Core blocks beyond Scratch:** temporary variables (Variables), stretch (Looks), extra maths (Operators) and Clones+ (Control). They save under the names the TurboWarp extensions use, with the addresses TurboWarp loads them from.
- **Tables:** rows and columns of values with their own blocks, stage monitors, a grid editor, loops over rows and columns, column maths, and CSV and JSON import and export.
- **Running:** the core Scratch blocks plus Pen, Music, Text to Speech, Makey Makey and the TurboWarp blocks. Clones, monitors, turbo mode, pause, custom frame rate, playback at 0.1 to 20 times the speed, 30, 60, 120, 144 or any other number of pictures per second at the same speed (both with the button above the stage), interpolation, custom stage size and removable limits. An addon outlines the block that every script is at.
- **Costumes:** draw or upload. Vector and bitmap editing, HD upload that keeps every pixel, a brush that draws shapes, an outline pen that joins lines, polygons, stars, point-by-point reshaping, gradients, smoothing, combining shapes, text styles, snapping, onion skinning and a canvas of any color. The buttons beside the canvas optimize, resize and recolor costumes, change fonts, set line widths and blend modes, and turn lines and text into shapes. "Big window" moves the costumes into a window of their own, so that you can draw large while the code and the stage stay visible; it shows the costumes of the selected sprite, and closing it puts them back. Pictures copied in other programs can be pasted, and right-click > "replace with a file" changes a costume or a sound but keeps its name.
- **Colors and fonts:** pick colors as HSB, RGB, OKHSL or hex, with opacity. Uploaded fonts are saved in the project and shared by all costumes. The fonts of Scratch and TurboWarp (Sans Serif, Serif, Handwriting, Marker, Curly, Pixel, Scratch) are built in and look the same on every computer. When a project uses another font that this computer does not have, OctoWarp tries the same font under its other names, then offers to add it from a file or from Google Fonts.
- **Sounds:** upload or record with a microphone, trim and change the volume. Opens WAV, MP3, OGG and FLAC. New and edited sounds are saved as MP3.
- **Layers:** a tree of the groups and shapes of a vector costume. Select, rename, hide, and drag to reorder or regroup.
- **Stage:** drawn by the graphics card, with a fallback to the processor. The full screen button fills the window with it. Addons show the frames per second, the mouse position and the number of clones beside the stop button, in the colors of TurboWarp. Drag the divider next to it to change its size; double-click it for the real size.
- **Videos:** the camera button in the menu bar films the stage with its sound, and saves a WebM file.
- **Search:** a field above the sprites, costumes, backdrops and sounds, when there are 8 or more.
- **Gamepad:** play with a controller. Its buttons press the keys that the project uses, and the gamepad button in the menu bar, which is there while one is connected, changes them. The choice is saved in the project the way TurboWarp does it.
- **Pictures of blocks:** right-click a script, or the script area for all of them, to save a PNG.
- **Settings > Size, scrolling and graphics:** size of the interface (fits the screen at first), scrolling speed, graphics card, smooth edges, sharp pen lines, soft bitmaps and smoother movement.
- **Addons:** on or off in the Addons window. Four modes choose how much there is: compact, simple (like Scratch), standard (like TurboWarp with its addons) and everything (with what only OctoWarp has). Newcomers start with the simple one. "Arrange" in the menu bar changes the window by hand: click a button to hide it or show it again, drag it to change the order, and drag the stage, the script list or the parts of the costume editor to another side. The defaults come from `resources/addons.json`, a TurboWarp addon settings file, and other settings files can be imported.
- **Languages:** English and Korean.
- **Open from the web:** File > Open from a web address takes the address of an `.sb3` file (also GitHub, Dropbox and Google Drive pages), or the address or number of a shared Scratch project. `octowarp https://...` does the same.
- **Versions and working together:** see below.
- **After a crash:** a copy of unsaved work is kept every minute. When OctoWarp was not closed properly, it offers to open that copy at the next start.
- **Projects:** sprite import and export, undo for edits, restore points, light and dark themes.
- **Built-in extensions:** native versions of Animated Text, Clipping & Blending, Tint, Sprite VFX, JSON, Local Storage, Files, Text Loader, Asset Manager and the blocks of RNG Unlimited.
- **Web downloads:** off by default. Turn them on in Advanced Settings; each new site is asked about first.
- **Custom extensions:** other JavaScript files run in an engine without file access. They can download only through the same permission.

## Versions and working together

File > Versions and working together needs the program Git. It saves the project as a folder with one text file per sprite and one line per block, so Git and GitHub can show what changed.

- **Save a version** keeps the project as it is now. Any earlier version can be loaded again.
- **Send and receive** exchanges versions with the others through a Git repository, for example a private one on GitHub. Signing in is left to Git.
- **Join a project** copies the project of somebody else.

Changes to different sprites, scripts, variables, costumes and sounds are combined automatically, and so are changes to different blocks of one script when it stays whole. When both changed the same thing, you choose. Nobody sees the changes of the others before they are sent; there is no live editing.

```sh
octowarp --convert project.sb3 folder        # and back: --convert folder project.sb3
octowarp --merge base mine theirs result.sb3 # files or folders; lists conflicts, where mine counts
```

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
python3 tests/benchmark.py build/octowarp
QT_QPA_PLATFORM=offscreen build/octowarp --run project.sb3 300
```

`--run` presses the green flag, runs up to the given number of frames and prints every variable, list and table. The benchmark opens a generated project with 101 targets and 64 MiB of unused data, and compares that with reading every file in the archive.

## License

[MIT](LICENSE). The libraries in the downloads, such as Qt, keep their own licenses.

The fonts in `resources/fonts` come from [scratch-render-fonts](https://github.com/TurboWarp/scratch-render-fonts) and keep their licenses too. Grand9K Pixel (© Grand Chaos Productions) is under [CC BY-SA 3.0](https://creativecommons.org/licenses/by-sa/3.0/); the others are under the [SIL Open Font License](resources/fonts/OFL.txt): Source Serif Pro (© Adobe), Handlee (© Admix Designs), Knewave (© Tyler Finck), Griffy (© Font Diner), Scratch Savers (© Pablo Impallari, Rodrigo Fuenzalida, Igino Marini, valadaptive) and OctoWarp Sans, which is Noto Sans Medium (© Google) under another name.
