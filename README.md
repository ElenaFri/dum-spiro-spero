# Dum Spiro Spero

[![coverage](https://elenafri.github.io/dum-spiro-spero/coverage-badge.svg)](https://github.com/ElenaFri/dum-spiro-spero/actions/workflows/ci.yml)

A graphical application for drawing spirograph patterns: a wheel rolls inside or outside a fixed circle while a pen, held in the wheel, traces the curve.

![Spirographe](dum-spiro-spero.png)

Built on [libcurv2d](https://github.com/ElenaFri/libcurv2d); runs natively and in the browser through WebAssembly. The interface is in French.

## Features

- Hypotrochoids and epitrochoids, set in whole teeth as on a real spirograph, so every curve closes exactly.
- Each value can be typed, rolled on its drum, stepped or mouse-wheeled, and never goes past its limits.
- Animated drawing whose speed follows the curve's length until you set it; shape settings lock while the pen moves.
- The controls and the writing hand are computed (`src/relief.c`, `src/hand.c`, `src/mesh.c`), not pictures, so they stay sharp at any size and the hand writes without being redrawn each frame; the table, paper and pen are CC0 photographs (`assets/images/CREDITS.md`).
- Responsive: the panel turns compact on phones, below the drawing in portrait and on its left in landscape.

## Technology

- **C17** — application and interface
- **libcurv2d** — parametric curve generation and evaluation
- **SDL2 / SDL2_ttf / SDL2_image** — window, input, 2D rendering, text and pictures
- **Emscripten / WebAssembly** — browser build

Bundled font: Open Sans (`assets/fonts/`), under the SIL Open Font License 1.1.

## Building

CMake (>= 3.16; >= 3.20 for the `ctest --test-dir` commands) and a C17 compiler. Clone `libcurv2d` beside this repository (or point to an existing checkout with `-DDSS_CURV2D_SOURCE_DIR=/path/to/libcurv2d`):

```sh
git clone https://github.com/ElenaFri/libcurv2d.git
git clone https://github.com/ElenaFri/dum-spiro-spero.git
cd dum-spiro-spero
```

### Native (Linux)

```sh
sudo apt-get install libsdl2-dev libsdl2-ttf-dev libsdl2-image-dev     # Debian / Ubuntu
sudo zypper install sdl2-compat-devel SDL2_ttf-devel SDL2_image-devel   # openSUSE

cmake -S . -B build-native
cmake --build build-native
./build-native/dum-spiro-spero
```

### WebAssembly (Emscripten)

Requires the Emscripten SDK (`emcmake` on `PATH`; CI uses 7.0.5). SDL2, SDL2_ttf and SDL2_image come from the Emscripten ports, downloaded and compiled on first build.

```sh
emcmake cmake -S . -B build-wasm -DCMAKE_BUILD_TYPE=Release
cmake --build build-wasm
python3 -m http.server -d build-wasm 8000
```

Then open <http://localhost:8000/dum-spiro-spero.html>.

## Assets

`assets/models/` (a CC0 hand model, see `assets/models/CREDITS.md`) and the pen pictures are committed, so building needs nothing more. Regenerate them with `tools/make_hand_model.py` and `tools/make_pen.py` (Python 3 with numpy and Pillow; the sources are downloaded once into `build/`).

## Tests

The suite (native only) runs headlessly with SDL's dummy video driver — unit tests per module, an integration test driving the app with synthetic events, and a smoke test of the real executable:

```sh
ctest --test-dir build-native --output-on-failure
```

Coverage target: >90 % of `src/` (CI uses gcovr; locally, lcov):

```sh
# add -DCMAKE_PREFIX_PATH=... if you use the local prefix
cmake -S . -B build-cov -DCMAKE_BUILD_TYPE=Debug -DDSS_ENABLE_COVERAGE=ON
cmake --build build-cov
ctest --test-dir build-cov
lcov --capture --directory build-cov -o cov.info --quiet
lcov -e cov.info '*/dum-spiro-spero/src/*' -o src.info --quiet
lcov --summary src.info
```
