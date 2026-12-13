# Sersif Board — Development Notes

**Copyright © 2026 Rida Sersif — Developed by Rida Sersif in 2026 (Sersif Académie)**

This document outlines local build, formatting, and testing conventions for the private single-author development of **Sersif Board**.

## Local Build Setup

Follow the platform build guide for your operating system to compile and test Sersif Board locally:

* [Compilation & Testing Overview](readme/Compile.md)
* [Windows (MSYS2 UCRT64)](readme/WindowsBuild.md)
* [Linux](readme/LinuxBuild.md)
* [macOS](readme/MacBuild.md)

Enable and run the test suite (`-DENABLE_GTEST=ON`, `ctest --output-on-failure`) after making changes.

## Code Conventions & Guidelines

* **Modern C++20**: Sersif Board is written primarily in C++20 alongside GTK3/GLib C interfaces. Prefer modern C++ idioms (`const` by default, smart pointers instead of raw `new`/`delete`, `std::optional` over nullable raw pointers, and RAII wrappers for GTK/GLib reference-counted objects).
* **Consistent Formatting**: Format modified C++ source files with `clang-format` using the repository's `.clang-format` configuration, and check static hygiene with `clang-tidy` when available.
* **Clarity & Documentation**:
  * Choose descriptive identifiers and keep functions focused and readable.
  * Document non-obvious design decisions, invariants, and format requirements (especially around the `.srb` document and `.srbt` template formats).

## Authorship & Copyright

**Sersif Board** is proprietary, closed-source software authored and copyrighted solely by **Rida Sersif (2026)** — **Sersif Académie** (**All Rights Reserved**, private use). See [LICENSE](./LICENSE), [AUTHORS](./AUTHORS), and [copyright.txt](./copyright.txt) for details.
