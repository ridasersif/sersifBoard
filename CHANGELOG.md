# Changelog

## Sersif Board V1.0.0 (2026)

**Copyright © 2026 Rida Sersif — Developed by Rida Sersif (2026)**

* **Initial Official Release (`V1.0.0`)**:
  * Established semantic version `1.0.0` (`V1.0.0`) across `CMakeLists.txt`, Windows/macOS/Linux metadata, AppData, and release artifacts.
  * Designed the About dialog, high-DPI Windows NSIS installer wizard (`SersifBoard-setup.exe`), and multilingual GitHub Pages documentation portal (`docs/`) with cohesive **Éclipse Dark Pro** branding.
* **Native `.srb` Document & `.srbt` Template Formats**:
  * Dedicated native `.srb` gzipped XML document format (`<sersifboard>` root tag, MIME `application/x-srb`) for boards, workspace drafts, autosaves (`.autosave.srb`), and crash recovery (`emergencysave.srb`).
  * Attached `.srb.bg.pdf` background PDF support and reusable `.srbt` standalone page templates (`application/x-srbt`).
* **6 Built-In Studio Themes, Emoji Studio Icons & Split PDF Dock**:
  * Live-switchable studio themes (**Eclipse**, **Light**, **Ocean**, **Forest**, **Sand**, **Lavender**) across headerbars, toolbars, sidebars, and modal dialogs.
  * High-legibility emoji-style studio icons (`sersif-*` / `srb-*`), curated `sersif-board.gpl` color palette, and Split PDF Dock with interactive cropping and smooth crop transfer animation to the canvas.
* **Studio Architecture & Multilingual UI**:
  * Modernized studio headerbar, multi-tab workspace, project explorer sidebar, page configuration modal, settings modal, and complete localization in Arabic (RTL), French, English, and Spanish.
* **Built-In GitHub Releases Updater**:
  * Background startup and manual **Help → Check for Updates...** support powered by official GitHub Releases (`v1.0.0`+).
