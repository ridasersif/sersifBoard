# Linux Build — Sersif Board

**Copyright © 2026 Rida Sersif — Developed by Rida Sersif in 2026 (Sersif Académie, GNU GPLv2+)**

## Introduction

**Sersif Board** is written in **C++20** and requires a C++20-capable compiler (at least GCC 11 or Clang 15 is recommended).

Lua is used for plugins; if Lua is not installed, plugin support will be disabled automatically at configure time.

### Install Dependencies

CMake >= 3.18 and `ninja` are required (`cpptrace` uses C++20 features that require the Ninja generator).

#### Arch Linux
```sh
sudo pacman -S cmake ninja gtk3 base-devel libxml2 portaudio libsndfile \
  poppler-glib texlive-bin texlive-pictures libzip lua \
  gtksourceview4 help2man qpdf
```

#### Fedora
```sh
sudo dnf install gcc-c++ cmake ninja-build gtk3-devel libxml2-devel portaudio-devel libsndfile-devel \
  poppler-glib-devel texlive-scheme-basic 'tex(standalone.cls)' gettext libzip-devel \
  librsvg2-devel lua-devel gtksourceview4-devel help2man qpdf-devel
```

#### CentOS / RHEL
```sh
sudo dnf install gcc-c++ cmake ninja-build gtk3-devel libxml2-devel cppunit-devel portaudio-devel libsndfile-devel \
  poppler-glib-devel texlive-scheme-basic 'tex(standalone.cls)' gettext libzip-devel \
  librsvg2-devel gtksourceview4-devel qpdf-devel
```

#### Ubuntu / Debian and Raspberry Pi OS
```sh
sudo apt-get install cmake ninja-build libgtk-3-dev libpoppler-glib-dev portaudio19-dev libsndfile-dev \
  texlive libxml2-dev liblua5.4-dev libzip-dev librsvg2-dev gettext \
  libgtksourceview-4-dev help2man libqpdf-dev
```

#### openSUSE
```sh
sudo zypper install gcc-c++ cmake ninja gtk3-devel portaudio-devel libsndfile-devel \
  texlive libxml2-devel libpoppler-glib-devel libzip-devel librsvg-devel lua-devel \
  gtksourceview4-devel lsb-release help2man qpdf-devel
```

#### Solus
```sh
sudo eopkg it -c system.devel
sudo eopkg it cmake ninja libgtk-3-devel libxml2-devel poppler-devel libzip-devel \
  portaudio-devel libsndfile-devel alsa-lib-devel lua-devel \
  librsvg-devel gettext libgtksourceview-devel qpdf-devel
```

## Building and Testing

See [Compile.md](./Compile.md).

## Building Code Documentation

Developer documentation can be generated using Doxygen and Graphviz:

```sh
sudo apt install doxygen graphviz
```

Run `doxygen` in the repository root directory. Output is generated under `doc/html` and `doc/latex`. You can preview the HTML docs locally via `python3 -m http.server 8000`.

## Packaging and Installation

### `.deb` Packages

```sh
cmake .. -DCPACK_GENERATOR="DEB" -G Ninja
cmake --build . --target package
```

### AppImage

Generate a `.tar.gz` archive first and then run `linux-setup/build_appimage.sh`:

```sh
cmake .. -DCPACK_GENERATOR="TGZ" -G Ninja
cmake --build . --target package
../linux-setup/build_appimage.sh
```

The `build_appimage.sh` script downloads `linuxdeploy`, stages the archive, libraries, themes, and resources into `appimage_staging`, and produces a portable Sersif Board AppImage.

### Installation from Source

For clean upgrades and uninstallation, prefer building a `.deb` package or AppImage above. If you need a direct install from source, specify `CMAKE_INSTALL_PREFIX`:

User-local installation:

```sh
cmake .. -DCMAKE_INSTALL_PREFIX="$HOME/.local" -G Ninja
cmake --build . --target install
./cmake/postinst configure
```

System-wide installation:

```sh
cmake .. -DCMAKE_INSTALL_PREFIX=/usr -G Ninja
sudo cmake --build . --target install
./cmake/postinst configure
```
