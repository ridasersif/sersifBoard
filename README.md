# <img src="ui/pixmaps/ma.sersifacademie.sersifboard.svg" align="left" width="100" height="100" alt="Sersif Board logo"> <br> Sersif Board

**Sersif Board V1.0.0** (`1.0.0`) is a fast, modern, cross-platform interactive whiteboard, scientific teaching studio, and PDF annotation suite developed by **Rida Sersif** in **2026** ([taalim.sersifacademie.ma](https://taalim.sersifacademie.ma/)).

**Copyright © 2026 Rida Sersif — Developed by Rida Sersif (2026)** · Licensed under the **GNU General Public License v2.0 or later (GNU GPLv2+)**.

- **Documentation Website:** [ridasersif.github.io/sersifBoard](https://ridasersif.github.io/sersifBoard/) ([local static site](docs/index.html))
- **Downloads & Releases:** [github.com/ridasersif/sersifBoard/releases](https://github.com/ridasersif/sersifBoard/releases)
- **Source Repository:** [github.com/ridasersif/sersifBoard](https://github.com/ridasersif/sersifBoard)

---

## Downloads & Supported Platforms (V1.0.0)

Pre-built installers and portable packages are published automatically via GitHub Actions on [GitHub Releases](https://github.com/ridasersif/sersifBoard/releases) (tag `v1.0.0`):

| Platform | Available Packages | Notes |
|---|---|---|
| **Windows** (x64) | **NSIS Installer** (`sersif-board-1.0.0-windows-setup-AMD64.exe`) & **Portable ZIP** (`sersif-board-1.0.0-windows-portable-AMD64.zip`) | Built with MSYS2 UCRT64; includes bundled GTK3 runtime & translations |
| **Windows** (ARM64) | **NSIS Installer** (`sersif-board-1.0.0-windows-setup-ARM64.exe`) & **Portable ZIP** (`sersif-board-1.0.0-windows-portable-ARM64.zip`) | Built with MSYS2 CLANGARM64; self-contained Windows ARM64 package |
| **Linux** (x86_64 / ARM64) | **`sersif-board-1.0.0-x86_64.AppImage`**, **`sersif-board-1.0.0-aarch64.AppImage`**, **`.deb`** (Debian/Ubuntu), **`.rpm`** (Fedora) | Portable AppImage + native system packages |
| **macOS** (Apple Silicon & Intel) | **`sersif-board-1.0.0-macOS-ARM64.dmg`** & **`sersif-board-1.0.0-macOS-X64.dmg`** (`SersifBoard.app`) | Self-contained macOS `.app` disk images |

> **Upgrading from pre-release `1.3.8+sersif`:** `V1.0.0` (`1.0.0`) is the official release baseline. Early testers running pre-release `1.3.8+sersif` should download and install `V1.0.0` directly from [GitHub Releases](https://github.com/ridasersif/sersifBoard/releases/tag/v1.0.0).

### Automatic & Manual In-App Updates

Sersif Board includes a built-in update checker powered by [GitHub Releases](https://github.com/ridasersif/sersifBoard/releases):

- **Startup Check:** Checks quietly in the background on startup (configurable in **Settings → Automatically check for updates on startup**). When a newer release is published, a non-blocking banner appears with a direct **Open Releases Page** action.
- **Manual Check:** Trigger an immediate check anytime from **Help → Check for Updates...** or from the **Check for Updates Now** button in Settings.

---

## Highlights & Studio Features

Engineered in C++20 with GTK3 for Windows, Linux, and macOS, **Sersif Board** combines responsive low-latency ink rendering with a studio-grade pedagogical workflow:

### Studio Experience
- **Native `.srb` File Format** — Dedicated gzipped XML document format (`<sersifboard>` root, MIME `application/x-srb`) with attached background PDF support (`.srb.bg.pdf`), workspace boards, session drafts, autosave, and full backward compatibility for opening and editing legacy `.xopp` and `.xoj` files.
- **6 Built-In Studio Themes** — Instant live theme switching across headerbars, toolbars, sidebars, and modals:
  1. **Eclipse** (Studio Dark)
  2. **Light** (Studio Light)
  3. **Ocean**
  4. **Forest**
  5. **Sand**
  6. **Lavender**
- **Emoji-Style Studio Icons** — Crisp, high-contrast custom emoji-style toolbar and action icons (`sersif-*` / `srb-*`) crafted for immediate legibility on classroom projectors, interactive displays, and pen tablets.
- **Split PDF Dock & Smooth Crop Transfer Animation** — Dock reference PDFs directly beside your whiteboard canvas, crop any diagram, exercise, or theorem region, and transfer it smoothly onto your active board with an animated flight/crop transfer.
- **Multi-Tab Workspace & Project Explorer** — Manage courses, chapters, and boards directly from the integrated sidebar alongside page previews, PDF bookmarks, and independent drawing layers.

### Drawing, Scientific & Teaching Tools
- **Pressure-Sensitive Stylus & Pen Tablet Support** — Works with Wacom, Huion, XP-Pen, and touch/pen displays, with configurable input stabilization and button-to-tool mapping.
- **Drawing & Geometry Instruments** — Pen, highlighter, laser pointer, configurable eraser modes, stroke styles (solid, dashed, dash-dotted, dotted), geometric shapes (line, arrow, circle, rectangle, spline), shape filling, resizing, rotation, grid snapping, plus interactive **set-square** and **compass** tools.
- **PDF Annotation & Text Interaction** — Annotate directly over PDFs, select/copy/highlight/underline/strikethrough PDF text, and follow internal or external PDF links.
- **LaTeX Formula Editor** — Built-in resizable LaTeX editor with syntax highlighting and customizable templates (requires a local TeX distribution).
- **Rich Backgrounds & Templates** — Ruled, graph, dotted, isometric, and chalkboard/studio backgrounds with custom page templates and `.gpl` color palettes (`sersif-board.gpl`).
- **Text, Images & Audio** — Add styled text and images, and record/play back audio synchronized with handwritten notes.
- **Export & Scripting** — Export boards to **PDF**, **SVG**, **PNG**, or legacy **`.xoj`** via GUI or CLI; extend workflows with **Lua** plugins.

### Supported UI Languages

Sersif Board provides **100% core UI translation coverage** across its primary studio languages alongside 35+ community localizations:

- **English** (US & British English `en_GB`)
- **Français** (`fr`)
- **Español** (`es`)
- **العربية / Arabic** (`ar`, with RTL layout support)
- Plus 35+ additional languages under `po/`

---

## Interface Previews

<table>
<tr>
<td>

### GNU/Linux

<img src="readme/main.png" width="100%" alt="Sersif Board on GNU/Linux" title="Sersif Board on GNU/Linux"/>

</td><td>

### Windows

<img src="readme/main-win.png" width="100%" alt="Sersif Board on Windows" title="Sersif Board on Windows"/>

</td></tr><tr><td>

### macOS

<img src="readme/main-mac.png" width="100%" alt="Sersif Board on macOS" title="Sersif Board on macOS"/>

</td><td>

### Page Backgrounds & Templates

<img src="readme/background.png" width="100%" alt="Page backgrounds in Sersif Board" title="Page backgrounds in Sersif Board"/>

</td></tr><tr><td>

### Layer Sidebar & Controls

<img src="readme/layer.png" width="100%" alt="Layers in Sersif Board" title="Layers in Sersif Board"/>

</td><td>

### Customizable Studio Toolbars

<img src="readme/toolbar.png" width="100%" alt="Custom toolbars in Sersif Board" title="Custom toolbars in Sersif Board"/>

</td></tr></table>

---

## Native `.srb` File Format & Legacy Compatibility

Sersif Board saves documents in its native **`.srb`** format (`application/x-srb`):

- **Structure**: A compact gzipped XML archive using the `<sersifboard>` root element to store pages, vector strokes, text, LaTeX formulas, embedded images, layers, and background definitions.
- **Attached PDF Backgrounds**: When attaching a PDF background, Sersif Board stores the companion PDF cleanly alongside the board as `<name>.srb.bg.pdf`.
- **Autosave & Recovery**: Automatic backups are written as `.autosave.srb` and emergency crash recovery files as `emergencysave.srb`.
- **Legacy `.xopp` & `.xoj` Compatibility**:
  - Sersif Board seamlessly reads legacy `.xopp` and `.xoj` files (including legacy `.xopp.bg.pdf` companion PDFs).
  - Saving an opened legacy `.xopp` file in place preserves its `<xournal>` root tag for interchange, while new files and *Save As* default to `.srb`.
  - Exporting to legacy `.xoj` remains supported (note that Sersif Board-specific extensions are omitted in `.xoj` exports).

---

## Building from Source

Sersif Board is written in **C++20** and built with **CMake** and **Ninja**.

### Quick Build (Platform-Independent)

```sh
mkdir build
cd build
cmake .. -DCMAKE_INSTALL_PREFIX=install -DCMAKE_BUILD_TYPE=RelWithDebInfo -G Ninja
cmake --build .
cmake --build . --target install
```

Run the installed binary from `build/`:

```sh
./install/bin/SersifBoard
```

To build and run the test suite:

```sh
cmake .. -DENABLE_GTEST=ON -G Ninja
cmake --build . --target test-units
ctest --output-on-failure
```

### Platform-Specific Build Guides

- [Compilation & Testing Overview](readme/Compile.md)
- [Windows (MSYS2 UCRT64)](readme/WindowsBuild.md)
- [Windows on ARM (MSYS2 CLANGARM64, experimental)](readme/WindowsBuildArm.md)
- [Linux (Debian/Ubuntu, Arch, Fedora, openSUSE, Solus)](readme/LinuxBuild.md)
- [macOS (Homebrew & `.app` Bundle)](readme/MacBuild.md)
- [Release & Versioning Process](readme/Releases.md)

---

## Contributing

Contributions, bug reports, translations, and feature proposals for **Sersif Board** are welcome! Please read [CONTRIBUTING.md](./CONTRIBUTING.md) for development setup, C++20 coding conventions, and pull request guidelines.

---

## Authorship, License & Legal Attribution

- **Sersif Board** — **Copyright © 2026 Rida Sersif** ([taalim.sersifacademie.ma](https://taalim.sersifacademie.ma/)). Developed by **Rida Sersif** in **2026**.
- **License**: Sersif Board is free and open-source software licensed under the **GNU General Public License, version 2 or (at your option) any later version (GNU GPLv2+)**. See the verbatim license text in [LICENSE](./LICENSE).
- **Upstream Open-Source Attribution**: Sersif Board is built upon the open-source **Xournal++** codebase (and portions of **Xournal**), both distributed under the GNU GPLv2+. In full compliance with the GNU GPLv2+, all upstream copyright notices, contributor credits, and third-party asset licenses are preserved in [AUTHORS](./AUTHORS), [copyright.txt](./copyright.txt), and [debian/copyright](./debian/copyright).
