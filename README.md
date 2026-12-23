# Dum Spiro Spero

[![coverage](https://elenafri.github.io/dum-spiro-spero/coverage-badge.svg)](https://github.com/ElenaFri/dum-spiro-spero/actions/workflows/ci.yml)

This is a graphical application for exploring and visualizing mathematical curves and geometric patterns.

Powered by [libcurv2d](https://github.com/ElenaFri/libcurv2d), its underlying C library, the application aims to bring parametric geometry to the browser through WebAssembly.

## Features

The application is designed to support:

- Interactive generation and visualization of parametric curves.
- Spirograph patterns, including hypotrochoids and epitrochoids.
- Adjustable geometric parameters.
- Real-time 2D rendering using SDL2.

## Technology

- **C17** (application and graphical interface)
- **libcurv2d** (parametric curve generation and evaluation)
- **SDL2** (window management, input handling and 2D rendering)
- **Emscripten / WebAssembly** (browser deployment)

The application targets both native desktop environments and web browsers, using a shared C codebase.

## Building

The application uses CMake (>= 3.16) with a C17 compiler. The mathematical engine `libcurv2d` is expected as a sibling checkout (it is referenced in place, never copied); override its location with `-DDSS_CURV2D_SOURCE_DIR=/path/to/libcurv2d`.

### Native build (Linux)

Requires the SDL2 development files (headers, `libSDL2.so`, CMake config).

* On openSUSE Tumbleweed the SDL2 development files are provided by `sdl2-compat-devel`:

  ```sh
  sudo zypper install sdl2-compat-devel
  ```

  Then:

  ```sh
  cmake -S . -B build-native -DCMAKE_BUILD_TYPE=Release
  cmake --build build-native
  ./build-native/dum-spiro-spero
  ```

* If you cannot install system packages, a local prefix is sufficient. The gitignored `extern/` directory currently holds an extracted `sdl2-compat-devel` RPM (matching the SDL2 2.32.76 runtime already installed on this machine). To rebuild it:

  ```sh
  mkdir -p extern/sdl2-native/usr
  cd extern/sdl2-native
  curl -LO https://download.opensuse.org/tumbleweed/repo/oss/x86_64/sdl2-compat-devel-<version>.x86_64.rpm
  rpm2cpio sdl2-compat-devel-*.rpm | cpio -idm
  # Link against the system SDL2 runtime (adjust the versioned name to match):
  ln -sfn /usr/lib64/libSDL2-2.0.so.0 usr/lib64/libSDL2-2.0.so.0.3200.76
  ```

  Then configure with the prefix:

  ```sh
  cmake -S . -B build-native -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_PREFIX_PATH="$PWD/extern/sdl2-native/usr"
  cmake --build build-native
  ./build-native/dum-spiro-spero
  ```

The window closes on the window-manager close button or the `Escape` key. For smoke tests, set `DSS_AUTOQUIT_MS` (milliseconds) to make the application exit by itself.

### WebAssembly build (Emscripten)

Requires the Emscripten SDK (`emcmake` on `PATH`). SDL2 is provided by the Emscripten ports system (`-sUSE_SDL=2`); it is downloaded and compiled automatically on first build:

```sh
emcmake cmake -S . -B build-wasm -DCMAKE_BUILD_TYPE=Release
cmake --build build-wasm
```

This produces `build-wasm/dum-spiro-spero.html` (plus `.js`/`.wasm`), served by the minimal shell in `web/shell.html`. Serve it over HTTP, e.g.:

```sh
python3 -m http.server -d build-wasm 8000
```

## Tests

The test suite (native only) runs headlessly with SDL's dummy video driver:

- Unit tests per module - `test_sprio` (state machine, closing period, degenerate cases), `test_ui` (slider mapping and drags, button activation), `test_font` (measure/cache/draw);
- Integration tests - `test_app` drives the application with synthetic SDL events (layout invariants, Dessiner/Arr\u00eater workflow, parameter sync, quit paths);
- Smoke test - the real executable, which exits by itself after a short delay (`DSS_AUTOQUIT_MS`).

```sh
ctest --test-dir build-native --output-on-failure
```

Coverage is measured over `src/` only (gcovr, `--filter src`); the project
targets 90% line coverage. To measure it locally:

```sh
ctest --test-dir build-cov
lcov --capture --directory build-cov -o cov.info --quiet
lcov -e cov.info '*/src/*' -o src.info --quiet
lcov --summary src.info
```
