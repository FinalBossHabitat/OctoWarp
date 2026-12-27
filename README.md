# OctoWarp

A native C++17 desktop editor for a subset of Scratch 3 projects. Open the included Lagoon example with New, or pass an SB3 file on the command line.

![OctoWarp showing Lagoon](preview.png)

## Build and run

Install CMake 3.20+, pkg-config, Qt 6.5+ development packages for Widgets, Concurrent and SVG, and libzip development files. Python 3 is used for tests and benchmarking.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
./build/octowarp
./build/octowarp example.sb3
```

## Editing

- Pick a target on the right. Drag any block to move its whole stack. Drag the dotted background to pan.
- Select a stack block and click a palette button to insert after it. Click the background first to start another stack. A flag event always begins a new stack.
- Double-click a block to edit literal inputs. Use Delete for simple blocks and Undo or Redo for changes.
- Preview starts with the selected block or the first green flag script of the selected target. Stop restores the project state.
- Save As writes a complete archive. Keep the original file accessible and unchanged until saving finishes. Use a separate output filename for valuable projects.

## Compatibility

Preview supports the 13 palette blocks with literal inputs. Other opcodes appear as simplified rows with nested blocks indented. Hover for block data. Execution pauses on unsupported instructions. There is no full VM, concurrent script scheduler, extension execution, sound playback, asset editor or sprite creation yet. Some primitives and comments are preserved only in the file. A successful save does not guarantee a project will behave identically in other editors.

Opening reads the ZIP directory and project.json on a worker. Only the selected target gets a block scene. Another worker renders current costumes, sharing images by asset filename. Large selected scripts can still delay the UI. Individual reads are limited to 128 MiB, SVG raster dimensions to 4096 per axis, and image loading stops after about 256 MiB of decoded images. Missing or unsupported images may appear blank. Saving uses temporary disk space for archive copies and reserializes JSON.

## Verification

```sh
ctest --test-dir build --output-on-failure
python3 benchmark.py build/octowarp
QT_QPA_PLATFORM=offscreen build/octowarp --bench example.sb3
```

The benchmark generates 101 targets, 500 blocks and 64 MiB of unused stored data. Five runs measure opening and parsing the manifest, additional offscreen window creation through one event pass, and a comparison loader that also reads every other ZIP entry. UI time excludes application startup and does not wait for image decoding. These warm-cache synthetic results isolate the benefit of skipping assets. Real files with large scripts or fewer assets may behave differently.
