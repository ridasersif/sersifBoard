# Contributing to Sersif Board

**Copyright © 2026 Rida Sersif — Developed by Rida Sersif in 2026 (Sersif Académie, GNU GPLv2+)**

Thank you for your interest in contributing to **Sersif Board**! Whether you are fixing bugs, improving classroom ergonomics, adding themes or icons, refining documentation, or contributing translations, your help is appreciated.

## Ways to Contribute

* **Bug Reports & Crash Reports**: Report reproducible issues using the templates in `.github/ISSUE_TEMPLATE/`.
* **Feature Suggestions**: Share pedagogical or studio workflow improvements via the Feature Request template.
* **Code Improvements**: Submit clean, well-tested pull requests for C++20 core features, UI/GTK styling, `.srb` format tooling, or Lua plugins.
* **Documentation & Translations**: Improve documentation in `README.md` / `readme/` or contribute localization updates in `po/`.

## Getting Started

1. Clone the **Sersif Board** repository and create a dedicated feature or bugfix branch.
2. Follow the platform build guide for your operating system to verify that you can compile and run Sersif Board locally:
   * [Compilation & Testing Overview](readme/Compile.md)
   * [Windows (MSYS2 UCRT64)](readme/WindowsBuild.md)
   * [Linux](readme/LinuxBuild.md)
   * [macOS](readme/MacBuild.md)
3. Enable and run the test suite (`-DENABLE_GTEST=ON`, `ctest --output-on-failure`) before opening a pull request.

## Code Conventions & Guidelines

* **Modern C++20**: Sersif Board is written primarily in C++20 alongside GTK3/GLib C interfaces. Prefer modern C++ idioms (`const` by default, smart pointers instead of raw `new`/`delete`, `std::optional` over nullable raw pointers, and RAII wrappers for GTK/GLib reference-counted objects).
* **Consistent Formatting**: Format modified C++ source files with `clang-format` using the repository's `.clang-format` configuration, and check static hygiene with `clang-tidy` when available.
* **Clarity & Documentation**:
  * Choose descriptive identifiers and keep functions focused and readable.
  * Document non-obvious design decisions, invariants, and compatibility requirements (especially around `.srb` and legacy `.xopp`/`.xoj` interoperability).
* **Atomic, Focused Changes**:
  * Keep each pull request focused on a single concern (e.g., a specific bugfix, UI improvement, or feature).
  * Break larger changes into clean, self-contained commits that compile and pass tests independently.
  * For documentation-only changes that do not require a build, you may prepend `[skip ci]` to the commit title.

## Submitting Pull Requests

1. Push your feature or bugfix branch to your fork.
2. Open a pull request describing:
   * What changed and why.
   * How the change was built and tested (OS, build flags, and `ctest` results).
   * Screenshots or short clips for UI, theme, icon, or PDF Dock changes.
3. Address review feedback and verify that all builds and tests pass cleanly.

## License & Legal Attribution

**Sersif Board** is developed by **Rida Sersif (2026)** and licensed under the **GNU General Public License v2.0 or later (GNU GPLv2+)** — see [LICENSE](./LICENSE). By contributing to Sersif Board, you agree that your contributions are licensed under the GNU GPLv2+ (or compatible open-source license where specifically noted in [copyright.txt](./copyright.txt)). All upstream GPLv2+ copyright notices and contributor attributions in [AUTHORS](./AUTHORS), [copyright.txt](./copyright.txt), and [debian/copyright](./debian/copyright) must remain intact.
