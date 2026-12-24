# Dum Spiro Spero

[![coverage](https://elenafri.github.io/dum-spiro-spero/coverage-badge.svg)](https://github.com/ElenaFri/dum-spiro-spero/actions/workflows/ci.yml)

This is a graphical application for drawing spirograph patterns: a wheel rolls inside or outside a fixed circle while a pen, held in the wheel, traces the curve.

![Spirographe](dum-spiro-spero.png)

Powered by [libcurv2d](https://github.com/ElenaFri/libcurv2d), its underlying C library, it runs natively and in the browser through WebAssembly. The interface is in French.

## Features

- Hypotrochoids (wheel inside, *Roule à l'intérieur*) and epitrochoids (wheel outside, *Roule à l'extérieur*).
- Fixed circle (*Grand cercle*, 20–200 teeth) and wheel (*Roue*, 5–100 teeth), in whole teeth as on a real spirograph: every curve closes exactly.
- Pen position (*Position du stylo*), 10–99 % of the wheel's radius: the pen is always inside the wheel, and far enough from its centre to draw more than a circle.
- A wheel rolling inside is always smaller than the circle. Each card shows the range currently allowed.
- Each value can be typed (click the number, then *Enter*), rolled up or down on its drum, stepped by tapping the number above or below, or with the mouse wheel. It never goes past its limits.
- The pictograms show the circle and the wheel to scale; hovering their card makes the wheel roll.
- A switch moves the wheel inside or outside the circle.
- The controls are small solid objects lit like the scene: toothed wheels, numbers on a drum, buttons that go down when pushed. They are computed (`src/relief.c`), not pictures, so they stay sharp at every size.
- Responsive: on a phone the panel turns compact, under the drawing in portrait and on its left in landscape (down to 280 px of height, where the allowed ranges are no longer written). Values are adjusted by touch (tap or drag); typing needs a keyboard.
- The curve is drawn in blue pen on a sheet of paper lying on a wooden table; before and after a drawing the pen rests beside the sheet (photographs, all CC0: see `assets/images/CREDITS.md`).
- A right hand comes to take the pen, draws the line with it, puts it back and leaves; it stays while the drawing is paused. The line starts once the pen has reached the paper. The hand is not a picture: it is a 3D model (see `assets/models/CREDITS.md`, CC0), posed after photographs of a real one, lit like the rest and to scale with the pen and the sheet (`src/hand.c`, `src/mesh.c`). The model is drawn into pictures once, which are then moved and turned: writing costs next to nothing, and only the fingers opening and closing round the pen redraws the hand. Without a GPU (SDL's software renderer), the forearm keeps its angle while writing.
- Animated drawing with *Dessiner*, *Arrêter* / *Reprendre* and a live speed slider. The speed follows the length of the curve until you set it yourself. Shape settings are locked while the pen is moving.

## Technology

- **C17** (application and graphical interface)
- **libcurv2d** (parametric curve generation and evaluation)
- **SDL2**, **SDL2_ttf** and **SDL2_image** (window, input, 2D rendering, text and pictures)
- **Emscripten / WebAssembly** (browser deployment)

The bundled font, Open Sans (`assets/fonts/`), is distributed under the SIL Open Font License 1.1.

## Building

The application uses CMake (>= 3.16; >= 3.20 for the `ctest --test-dir` commands below) with a C17 compiler. `libcurv2d` is expected as a sibling checkout (it is referenced in place, never copied); override its location with `-DDSS_CURV2D_SOURCE_DIR=/path/to/libcurv2d`.

### Native build (Linux)

Requires the SDL2, SDL2_ttf and SDL2_image development files:

```sh
sudo zypper install sdl2-compat-devel SDL2_ttf-devel SDL2_image-devel    # openSUSE Tumbleweed
sudo apt-get install libsdl2-dev libsdl2-ttf-dev libsdl2-image-dev       # Debian / Ubuntu
```

Then:

```sh
cmake -S . -B build-native -DCMAKE_BUILD_TYPE=Release
cmake --build build-native
./build-native/dum-spiro-spero
```

The window closes on its close button or the `Escape` key. Set `DSS_AUTOQUIT_MS` (milliseconds) to make the application exit by itself.

#### Without root (openSUSE)

The development packages can be unpacked into the gitignored `extern/` directory and linked against the SDL2 runtime libraries already installed. The package versions below are examples: use the current ones, matching your runtime libraries.

```sh
mkdir -p extern/sdl2-native
cd extern/sdl2-native
repo=https://download.opensuse.org/tumbleweed/repo/oss/x86_64
curl -fLO $repo/sdl2-compat-devel-2.32.76-1.1.x86_64.rpm
curl -fLO $repo/SDL2_ttf-devel-2.24.0-4.6.x86_64.rpm
curl -fLO $repo/SDL2_image-devel-2.8.12-2.1.x86_64.rpm
for rpm in *.rpm; do rpm2cpio "$rpm" | cpio -idm; done
ln -sfn /usr/lib64/libSDL2-2.0.so.0 usr/lib64/libSDL2-2.0.so.0
ln -sfn /usr/lib64/libSDL2-2.0.so.0 usr/lib64/libSDL2-2.0.so.0.3200.76
ln -sfn /usr/lib64/libSDL2_ttf-2.0.so.0 usr/lib64/libSDL2_ttf-2.0.so.0.2400.0
ln -sfn /usr/lib64/libSDL2_image-2.0.so.0 usr/lib64/libSDL2_image-2.0.so.0
ln -sfn /usr/lib64/libSDL2_image-2.0.so.0 usr/lib64/libSDL2_image-2.0.so.0.800.12
# The SDL2_ttf and SDL2_image CMake configs hardcode /usr: use the prefix.
sed -i -E 's#^set\((exec_prefix|bindir|includedir|libdir) "/usr#set(\1 "${prefix}#' \
    usr/lib64/cmake/SDL2_ttf/sdl2_ttf-config.cmake \
    usr/lib64/cmake/SDL2_image/sdl2_image-config.cmake
# SDL2_image lists libraries only needed for static linking: drop them.
sed -i 's#^set(_sdl2image_extra_static_libraries .*)$#set(_sdl2image_extra_static_libraries "")#' \
    usr/lib64/cmake/SDL2_image/sdl2_image-config.cmake
cd ../..
cmake -S . -B build-native -DCMAKE_PREFIX_PATH="$PWD/extern/sdl2-native/usr"
cmake --build build-native
```

### WebAssembly build (Emscripten)

Requires the Emscripten SDK (`emcmake` on `PATH`; CI uses 7.0.5). SDL2, SDL2_ttf and SDL2_image come from the Emscripten ports, downloaded and compiled on first build:

```sh
emcmake cmake -S . -B build-wasm -DCMAKE_BUILD_TYPE=Release
cmake --build build-wasm
python3 -m http.server -d build-wasm 8000
```

Then open <http://localhost:8000/dum-spiro-spero.html>. The build produces the `.html`, `.js`, `.wasm` and `.data` (font and pictures) files, plus the favicon.

## The hand model

`assets/models/` is committed: building needs nothing more. To change the grip or the skin, edit `tools/make_hand_model.py` and run it again (Python 3 with numpy and Pillow; the sources, about 11 MB, are downloaded once into `build/hand-model/`):

```sh
python3 tools/make_hand_model.py
```

The pictures of the pen are committed too; `tools/make_pen.py` makes them again from a CC0 photograph (Pillow, about 0.3 MB downloaded once into `build/pen/`).

## Tests

The test suite (native only) runs headlessly with SDL's dummy video driver:

- unit tests per module: `test_spiro` (trace, closing period, sampled points), `test_relief` (outlines, lighting, gear teeth), `test_mesh` (outlines, light, which surface is in front, shadow, loading the model), `test_hand` (order of the movements, who holds the pen, the hand on screen, what passes over the pen, writing without redrawing the hand), `test_scene` (rendered pixels: wood, paper, ink, the ink kept from a frame to the next), `test_ui` (dials, slider, buttons), `test_font` (text cache);
- integration tests: `test_app` drives the application with synthetic SDL events (layout, limits, drawing workflow, speed, locking, quit paths);
- smoke test: the real executable, which exits by itself.

```sh
ctest --test-dir build-native --output-on-failure
```

The project targets 90% line coverage of `src/`. CI measures it with gcovr; locally, with lcov:

```sh
# add -DCMAKE_PREFIX_PATH=... if you use the local prefix
cmake -S . -B build-cov -DCMAKE_BUILD_TYPE=Debug -DDSS_ENABLE_COVERAGE=ON
cmake --build build-cov
ctest --test-dir build-cov
lcov --capture --directory build-cov -o cov.info --quiet
lcov -e cov.info '*/dum-spiro-spero/src/*' -o src.info --quiet
lcov --summary src.info
```
