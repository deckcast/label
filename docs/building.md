# Building and testing

## Requirements

- CMake 3.25 or later
- A C++20 compiler: MSVC 2022, clang 16 or later, or GCC 12 or later
- Ninja
- vcpkg, with the environment variable `VCPKG_ROOT` set to its folder
- Git, to get the core submodule

Label uses the same requirements as core. Read [building.md in core](https://github.com/deckcast/core/blob/main/docs/building.md) for the details of each platform.

## Get the source

Core is a Git submodule in `external/core`. Clone with the submodule:

```
git clone --recurse-submodules https://github.com/deckcast/label.git
```

In a clone without the submodule, run `git submodule update --init`.

## Build with vcpkg

Use the preset for your platform. The presets have the same names as the presets of core:

| Platform | Preset |
| --- | --- |
| Windows, 64-bit, MSVC, Ninja (supports ccache) | `windows-msvc-ninja` |
| Windows, 32-bit, MSVC, Ninja (supports ccache) | `windows-msvc-x86-ninja` |
| Windows, 64-bit, clang-cl, Ninja (supports ccache) | `windows-clang-ninja` |
| Windows, Visual Studio generator | `windows-msvc`, `windows-msvc-x86`, `windows-clang` |
| Linux, GCC or clang | `linux-gcc`, `linux-clang` |
| macOS, Apple clang | `macos-clang` |
| Linux, GCC, Release, benchmarks only | `linux-bench` |

Do these steps:

1. Configure: `cmake --preset <preset>`
2. Build: `cmake --build --preset <preset>`
3. Test: `ctest --preset <preset>`

The program is `build/<preset>/app/deckcast-label`.

`vcpkg.json` has only the third-party libraries of the core libraries that Label uses: TagLib, SQLite (with FTS5), pugixml, FreeType, HarfBuzz, stb and nlohmann-json, and GoogleTest and Google Benchmark for the tests. `vcpkg-configuration.json` adds the overlay ports of core (`external/core/ports`). Keep `builtin-baseline` the same as in core.

## Build without vcpkg

The `dev` preset downloads missing libraries with CMake `FetchContent`, as in core. On Debian and Ubuntu, install these packages first:

```
sudo apt-get install ninja-build pkg-config zlib1g-dev libx11-dev \
  libwayland-dev wayland-protocols libxkbcommon-dev
```

Then:

```
cmake --preset dev
cmake --build --preset dev
ctest --preset dev
```

## How Label uses core

The top `CMakeLists.txt` adds `external/core` with `add_subdirectory(... EXCLUDE_FROM_ALL)`. Only the core libraries that Label links are built. Label sets these core options:

| Option | Value | Cause |
| --- | --- | --- |
| `DC_LIBRARIES` | `tags;library;exchange;ui;app` (`tags;library;exchange` when `LABEL_BUILD_APP` is OFF) | Core builds only `dc_base`, `dc_formats`, `dc_tags`, `dc_db`, `dc_library`, `dc_exchange`, `dc_ui` and `dc_app`, and finds only their third-party libraries |
| `DC_BUILD_TESTS`, `DC_BUILD_BENCHMARKS`, `DC_BUILD_EXAMPLES` | OFF | Core tests itself in its own CI |
| `DC_WITH_FFMPEG` | OFF | Label does not decode audio yet |
| `DC_BUILD_UI` | Same as `LABEL_BUILD_APP` | The program needs `dc_ui` |

To use a newer core, move the submodule to a commit on the `main` branch of core, and run the tests.

## Options

| Option | Default | Effect |
| --- | --- | --- |
| `LABEL_BUILD_TESTS` | ON | Builds the test executables |
| `LABEL_BUILD_BENCHMARKS` | OFF (the presets set ON) | Builds the Google Benchmark executables |
| `LABEL_BUILD_APP` | ON | Builds `label_app` and the program. OFF builds only `label_model` |
| `DC_FETCH_DEPS` | OFF | Downloads missing libraries with `FetchContent` |
| `DC_WARNINGS_AS_ERRORS` | OFF (the presets set ON) | Treats warnings as errors, in Label and in core |

## Tests

| Executable | Tests |
| --- | --- |
| `label_model_tests` | Fields, format strings, conversions, pictures and the session. The session tests write WAV files in the temporary folder |
| `label_app_tests` | The file list model, the main view, and two golden images of the main view |

All tests have the CTest label `unit` and run in CI.

The golden images are in `libs/app/tests/golden`. After an intended change of the view, make new images: run `label_app_tests` with the environment variable `LABEL_UPDATE_GOLDEN=1`. Look at the new PNG files before you commit them. When a golden test fails, the test writes the image and a difference image to `golden-failures/` in the build folder. CI keeps that folder as an artifact.

## Benchmarks

`label_model_bench` measures the hot paths of the model:

| Benchmark | Measures |
| --- | --- |
| `BM_ScanFolder` | `Session::add` on a folder of 500 files, with 1 thread and with all threads |
| `BM_MergeSelection` | `Session::merged` for all panel fields over 500 selected files |
| `BM_EditAndUndo` | One edit of 500 files and its undo |
| `BM_TemplateEvaluate`, `BM_TemplateCompile` | Format strings |
| `BM_FileNamePattern` | A file-name pattern with folders |

Measure with a Release build:

```
cmake --preset linux-bench
cmake --build --preset linux-bench
build/linux-bench/libs/model/label_model_bench
```

New hot-path code comes with a benchmark in the same pull request. Read [benchmarks.md in core](https://github.com/deckcast/core/blob/main/docs/benchmarks.md) for the rules.

## CI

`.github/workflows/ci.yml` calls the shared program CI of [deckcast/.github](https://github.com/deckcast/.github) and adds the 32-bit Linux build. The cache rules are the same in all the repositories:

| Cache | Contents | Saved by |
| --- | --- | --- |
| vcpkg tool | The cloned and bootstrapped vcpkg | Each job, when it is not there |
| vcpkg packages | Built packages and downloads, for each triplet, `vcpkg.json`, `vcpkg-configuration.json` and the overlay ports of core | One job for each triplet; a "partial" entry when the job fails or is cancelled |
| ccache | Object files for each job, on all platforms. The Windows jobs use the `-ninja` presets | Pushes to `main`, also when a job fails |
| FetchContent | The `-src` and `-subbuild` folders | Pushes to `main` |
| Benchmark baseline | The results of `main` | Pushes to `main` |

A new push to a pull request cancels the older run. A change to only `docs/`, Markdown files or `LICENSE` does not start CI.

The benchmark job runs on each pull request and compares the results with the baseline of `main`. A slowdown of more than 15% gives a warning in the job summary.
