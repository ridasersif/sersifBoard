# Compilation and Testing — Sersif Board

**Copyright © 2026 Rida Sersif — Developed by Rida Sersif in 2026 (Sersif Académie, GNU GPLv2+)**

This document provides platform-independent instructions for compiling and testing **Sersif Board** locally. For platform-specific prerequisites and packaging steps, see:

- [LinuxBuild.md](./LinuxBuild.md)
- [MacBuild.md](./MacBuild.md)
- [WindowsBuild.md](./WindowsBuild.md)
- [WindowsBuildArm.md](./WindowsBuildArm.md)

## Get Sources

Clone the Sersif Board repository and enter the source directory:

```sh
git clone <sersif-board-repository-url> sersif-board
cd sersif-board
```

## Compile

For local development and testing, configure and install into a local subdirectory inside `build/`:

```sh
mkdir build
cd build

cmake .. -DCMAKE_INSTALL_PREFIX=install -DCMAKE_BUILD_TYPE=RelWithDebInfo -G Ninja

cmake --build .
cmake --build . --target install
```

- You can use `cmake-gui ..` to inspect or adjust CMake options graphically.
- Running the `install` target is recommended so that generated resources, themes, icons, and translations are placed in their expected runtime directories.

## Run

From the `build/` directory:

```sh
./install/bin/SersifBoard
```

(On Windows MSYS2 UCRT64, run `./install/bin/SersifBoard.exe` or `./SersifBoard.exe`.)

## Test

Unit tests and GTK integration tests can be enabled with `-DENABLE_GTEST=ON`. This requires GoogleTest from your system package manager or `-DDOWNLOAD_GTEST=ON` to fetch and build it automatically:

```sh
mkdir build-test
cd build-test

cmake .. -DENABLE_GTEST=ON -G Ninja

# Build unit tests
cmake --build . --target test-units

# Run the test suite
ctest --output-on-failure
```
