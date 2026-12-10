(() => {
  const THEME_KEY = "color-scheme";
  const LANG_KEY = "sersif-lang";
  const SUPPORTED_LANGS = new Set(["en", "fr", "ar"]);
  const RELEASES_BASE = "https://github.com/ridasersif/sersifBoard/releases";

  const I18N = {
    en: {
      "common.skip": "Skip to main content",
      "nav.ariaLabel": "Primary",
      "nav.menu": "Menu",
      "nav.overview": "Overview",
      "nav.gettingStarted": "Getting Started",
      "nav.building": "Building & License",
      "nav.releases": "Releases",
      "lang.groupAria": "Language switcher",
      "theme.toggleAria": "Toggle color theme",
      "theme.dark": "Dark theme",
      "theme.light": "Light theme",
      "footer.copyright":
        '<strong>Sersif Board V1.0.0</strong> — Copyright © 2026 Rida Sersif (<a href="https://taalim.sersifacademie.ma/">Sersif Académie</a>).',
      "footer.license":
        'Licensed under GNU GPLv2+. Built upon the open-source Xournal++ and Xournal projects (<code>AUTHORS</code>, <code>copyright.txt</code>, <code>LICENSE</code>).',
      "footer.repo": "GitHub Repository",
      "footer.issues": "Report Issue",

      "index.title": "Sersif Board V1.0.0 — Interactive Whiteboard & Scientific Teaching Studio",
      "index.description":
        "Sersif Board V1.0.0 is a fast, modern, cross-platform interactive whiteboard, scientific teaching studio, and PDF annotation suite developed by Rida Sersif (2026).",
      "index.hero.badge": "Version V1.0.0 (1.0.0) · GNU GPLv2+",
      "index.hero.heading": "Interactive Whiteboard & Scientific Teaching Studio",
      "index.hero.lead":
        'Engineered in C++20 and GTK3 for Windows, Linux, and macOS, <strong>Sersif Board</strong> delivers low-latency stylus ink, split PDF docking, native <code>.srb</code> boards, and six studio themes built for classrooms and live lectures.',
      "index.hero.ctaDownload": "Download V1.0.0",
      "index.hero.ctaReleases": "GitHub Releases (v1.0.0)",
      "index.hero.ctaGuide": "Getting Started Guide",
      "index.hero.credit":
        "Created and developed by <strong>Rida Sersif</strong> (2026) · <strong>Sersif Académie</strong> · Built upon Xournal++ &amp; Xournal.",
      "index.hero.imgAlt":
        "Sersif Board main studio workspace showing drawing tools, sidebar previews, and canvas",

      "index.highlights.heading": "What’s New in V1.0.0",
      "index.highlights.intro":
        "Sersif Board V1.0.0 establishes the stable 1.0.0 release baseline with modernized installers, full multilingual support, and studio-grade whiteboard tools.",
      "index.releaseBar.pill": "Release V1.0.0 · Tag v1.0.0",
      "index.releaseBar.pillLive": "Live Release Verified ·",
      "index.releaseBar.text":
        'Official builds are published on <a href="https://github.com/ridasersif/sersifBoard/releases/tag/v1.0.0">GitHub Releases (<code>v1.0.0</code>)</a> and <a href="https://github.com/ridasersif/sersifBoard/releases/latest">Latest Release</a>.',
      "index.releaseBar.latestBtn": "View Latest Release",
      "index.highlights.c1Title": "Clean V1.0.0 Release Baseline",
      "index.highlights.c1Body":
        'Unified semantic version <code>1.0.0</code> across CMake, desktop metadata, macOS bundle, Linux packages, and Windows file properties, attributed to <strong>Rida Sersif (2026)</strong>.',
      "index.highlights.c2Title": "Modernized High-DPI Windows Setup",
      "index.highlights.c2Body":
        'Redesigned NSIS wizard with <code>ManifestDPIAware</code> crispness, Éclipse Dark Pro &amp; electric blue branding, English/French/Arabic installer UI, and zero-install Portable ZIPs.',
      "index.highlights.c3Title": "Multilingual Portal & 100% Core UI",
      "index.highlights.c3Body":
        "Complete localization in <strong>English</strong>, <strong>Français</strong>, <strong>العربية</strong> (with native RTL layout), and <strong>Español</strong> across the desktop app and web portal.",

      "index.downloads.heading": "Cross-Platform V1.0.0 Downloads",
      "index.downloads.intro":
        'Automated GitHub Actions workflows build and publish native packages on <a href="https://github.com/ridasersif/sersifBoard/releases/tag/v1.0.0" data-release-page-link>GitHub Releases</a> for Windows, Linux, and macOS.',
      "index.downloads.winTitle": "Windows (x64 & ARM64)",
      "index.downloads.winDesc":
        'Choose the guided <strong>NSIS Installer</strong> with <code>.srb</code> file associations or the zero-install <strong>Portable ZIP</strong> with bundled GTK3 runtime.',
      "index.downloads.winX64Setup": "Windows x64 — NSIS Setup",
      "index.downloads.winX64Portable": "Windows x64 — Portable ZIP",
      "index.downloads.winArmSetup": "Windows ARM64 — NSIS Setup",
      "index.downloads.winArmPortable": "Windows ARM64 — Portable ZIP",
      "index.downloads.winGuide": "Windows installation steps",
      "index.downloads.linuxTitle": "Linux (x86_64 & ARM64)",
      "index.downloads.linuxDesc":
        'Universal <strong>AppImage</strong> bundles alongside native Debian/Ubuntu <code>.deb</code> and Fedora <code>.rpm</code> packages with desktop MIME integration.',
      "index.downloads.linuxAppX64": "Linux x86_64 — AppImage",
      "index.downloads.linuxAppArm": "Linux ARM64 — AppImage",
      "index.downloads.linuxDeb": "Debian / Ubuntu — .deb Package",
      "index.downloads.linuxRpm": "Fedora — .rpm Package",
      "index.downloads.linuxGuide": "Linux installation steps",
      "index.downloads.macTitle": "macOS (Apple Silicon & Intel)",
      "index.downloads.macDesc":
        'Self-contained <code>.dmg</code> disk images bundling <code>SersifBoard.app</code> with pressure-sensitive stylus support and HiDPI Retina rendering.',
      "index.downloads.macArm": "macOS Apple Silicon (M1–M4)",
      "index.downloads.macX64": "macOS Intel (x64)",
      "index.downloads.macGuide": "macOS installation steps",
      "index.downloads.btnDownload": "Download",
      "index.downloads.btnRelease": "Get on Releases",
      "index.downloads.noteAria": "Upgrade note",
      "index.downloads.upgradeNote":
        '<strong>Pre-V1.0.0 tester note:</strong> If you previously tested an unreleased <code>1.3.8+sersif</code> preview build, please install <code>V1.0.0</code> directly from <a href="https://github.com/ridasersif/sersifBoard/releases/tag/v1.0.0" data-release-page-link>GitHub Releases</a>, as <code>1.0.0</code> establishes the clean official release baseline.',

      "index.features.heading": "Studio Capabilities",
      "index.features.intro":
        "Designed for teachers, researchers, and students who need crisp handwriting, mathematical tools, and seamless PDF workflows without sluggish web wrappers.",
      "index.features.f1Title": "Native <code>.srb</code> Format",
      "index.features.f1Body":
        'Compact gzipped XML format (<code>&lt;sersifboard&gt;</code>, MIME <code>application/x-srb</code>) with companion <code>.srb.bg.pdf</code> backgrounds, autosave, and full compatibility with <code>.xopp</code> and <code>.xoj</code> files.',
      "index.features.f2Title": "6 Built-In Studio Themes",
      "index.features.f2Body":
        "Switch live between six cohesive color palettes styled across headerbars, toolbars, sidebars, and modals:",
      "index.features.f3Title": "Split PDF Dock & Crop Transfer",
      "index.features.f3Body":
        "Dock reference PDFs side-by-side next to your board, crop any exercise or diagram region, and send it smoothly onto the active canvas.",
      "index.features.f4Title": "Scientific Tools & Lua Plugins",
      "index.features.f4Body":
        "Interactive set-square and compass instruments, geometric shapes, coordinate grids, built-in LaTeX formula editor, audio-synchronized notes, and extensible Lua scripting.",
      "index.features.f5Title": "Automatic Update Checks",
      "index.features.f5Body":
        "Optional startup background checks and on-demand manual checks via <strong>Help → Check for Updates...</strong> notify you with a direct link whenever a new GitHub Release is published.",
      "index.features.f6Title": "Emoji Studio Icons & 100% Localization",
      "index.features.f6Body":
        'Crisp emoji-style studio icons alongside complete 100% UI translations in <strong>English</strong> (<code>en</code>/<code>en_GB</code>), <strong>Français</strong> (<code>fr</code>), <strong>Español</strong> (<code>es</code>), and <strong>العربية</strong> (<code>ar</code>).',

      "themes.eclipse": "Eclipse",
      "themes.light": "Light",
      "themes.ocean": "Ocean",
      "themes.forest": "Forest",
      "themes.sand": "Sand",
      "themes.lavender": "Lavender",

      "index.gallery.heading": "Interface Previews",
      "index.gallery.intro":
        "Explore Sersif Board across desktop platforms, customizable toolbars, layer controls, and scientific backgrounds.",
      "index.gallery.g1Alt": "Sersif Board running on Windows with studio toolbar and canvas",
      "index.gallery.g1Cap": "Sersif Board on Windows with native GTK3 studio styling.",
      "index.gallery.g2Alt": "Sersif Board running on macOS with document view",
      "index.gallery.g2Cap": "Sersif Board on macOS supporting Retina displays and stylus tablets.",
      "index.gallery.g3Alt":
        "Background paper template selector showing ruled, graph, and dotted layouts",
      "index.gallery.g3Cap": "Ruled, graph, dotted, isometric, and custom page backgrounds.",
      "index.gallery.g4Alt":
        "Layer management sidebar controlling visibility and active drawing layer",
      "index.gallery.g4Cap":
        "Independent drawing layers for solutions, overlays, and PDF annotations.",
      "index.gallery.g5Alt":
        "Customizable studio toolbar layout and color palette controls",
      "index.gallery.g5Cap":
        "Customizable emoji-style studio toolbars crafted for classroom clarity.",

      "guide.title": "Getting Started & Installation Guide | Sersif Board V1.0.0",
      "guide.description":
        "Step-by-step installation of Sersif Board V1.0.0 on Windows, Linux, and macOS, automatic update configuration, .srb format details, and studio shortcuts.",
      "guide.badge": "User Documentation · V1.0.0",
      "guide.heading": "Getting Started with Sersif Board",
      "guide.lead":
        'Install Sersif Board <code>V1.0.0</code> step by step on Windows, Linux, or macOS, configure automatic updates, and master the <code>.srb</code> file format and split PDF workflow.',
      "guide.s1Heading": "1. Step-by-Step Installation by Platform",
      "guide.winTitle": "Windows (NSIS Installer & Portable ZIP)",
      "guide.winOptA": "Option A — NSIS Setup Installer (Recommended)",
      "guide.winA1":
        'Download <code>sersif-board-1.0.0-windows-setup-AMD64.exe</code> (or <code>ARM64.exe</code>) from <a href="https://github.com/ridasersif/sersifBoard/releases/tag/v1.0.0" data-release-page-link>GitHub Releases</a>.',
      "guide.winA2":
        "Double-click the installer and pick your wizard language (<strong>English</strong>, <strong>Français</strong>, or <strong>العربية</strong>).",
      "guide.winA3":
        'Choose per-user or all-users install mode, keep <code>.srb</code> / <code>.xopp</code> file associations selected, and finish the setup.',
      "guide.winA4":
        "Launch <strong>Sersif Board</strong> from the Start Menu or Desktop shortcut.",
      "guide.winOptB": "Option B — Zero-Install Portable ZIP",
      "guide.winB1":
        'Download <code>sersif-board-1.0.0-windows-portable-AMD64.zip</code> (or <code>ARM64.zip</code>).',
      "guide.winB2":
        'Extract the archive to any folder or USB drive and run <code>bin\\SersifBoard.exe</code> directly without modifying Windows registry keys.',
      "guide.linuxTitle": "Linux (AppImage, DEB, RPM)",
      "guide.linux1":
        '<strong>Universal AppImage (x86_64 / ARM64):</strong> Download <code>sersif-board-1.0.0-x86_64.AppImage</code> (or <code>aarch64.AppImage</code>), make it executable, and run it:',
      "guide.linux2":
        '<strong>Debian / Ubuntu (<code>.deb</code>):</strong> Install the downloaded package with automatic dependency resolution:',
      "guide.linux3": '<strong>Fedora (<code>.rpm</code>):</strong> Install via DNF:',
      "guide.macTitle": "macOS (DMG Disk Image)",
      "guide.mac1":
        'Download <code>sersif-board-1.0.0-macOS-ARM64.dmg</code> for Apple Silicon (M1–M4) or <code>sersif-board-1.0.0-macOS-X64.dmg</code> for Intel Macs.',
      "guide.mac2":
        'Double-click the <code>.dmg</code> file and drag <code>SersifBoard.app</code> into your <strong>Applications</strong> folder.',
      "guide.mac3":
        "On first launch, if macOS Gatekeeper warns about an unsigned community build, open <strong>System Settings → Privacy &amp; Security → Open Anyway</strong>, or run:",

      "guide.s2Heading": "2. Automatic & Manual Update Checking",
      "guide.s2Intro":
        'Sersif Board queries the GitHub Releases endpoint for <code>ridasersif/sersifBoard</code> over HTTPS without blocking the drawing canvas:',
      "guide.s2Li1":
        "<strong>Startup check:</strong> Enabled by default. When a newer stable release is found, a non-intrusive banner appears at the top of the workspace with an <strong>Open Releases Page</strong> button.",
      "guide.s2Li2":
        "<strong>Manual check:</strong> Choose <strong>Help → Check for Updates...</strong> from the menu bar, or open <strong>Settings</strong> and click <strong>Check for Updates Now</strong>.",
      "guide.s2Li3":
        "<strong>Privacy &amp; control:</strong> Uncheck <em>Automatically check for updates on startup</em> in Settings at any time to disable background startup checks.",
      "guide.s2Li4":
        '<strong>Pre-V1.0.0 upgrade note:</strong> Testers running an earlier <code>1.3.8+sersif</code> preview build should download and install <code>V1.0.0</code> directly, since <code>1.0.0</code> starts the clean official release numbering.',

      "guide.s3Heading": "3. Native <code>.srb</code> Format & Legacy Compatibility",
      "guide.srbCaption": "Supported Document & Companion File Extensions",
      "guide.srbCol1": "Extension",
      "guide.srbCol2": "Role",
      "guide.srbCol3": "Compatibility Notes",
      "guide.srbR1Role": 'Native Sersif Board document (<code>application/x-srb</code>)',
      "guide.srbR1Note":
        'Gzipped XML archive using <code>&lt;sersifboard&gt;</code> root element; default for new boards and <em>Save As</em>.',
      "guide.srbR2Role": "Attached PDF background",
      "guide.srbR2Note":
        "Stored automatically alongside the board when annotating a copy of a source PDF.",
      "guide.srbR3Role": "Autosave & crash recovery",
      "guide.srbR3Note":
        "Written automatically so work is preserved across unexpected interruptions.",
      "guide.srbR4Role": "Legacy Xournal++ / Xournal files",
      "guide.srbR4Note":
        'Opened seamlessly; saving an existing <code>.xopp</code> file in place preserves its <code>&lt;xournal&gt;</code> root tag for interchange.',

      "guide.s4Heading": "4. Essential Studio Workflows & Shortcuts",
      "guide.scCaption": "Common Actions and Keyboard Shortcuts",
      "guide.scCol1": "Action",
      "guide.scCol2": "Shortcut",
      "guide.scCol3": "Purpose",
      "guide.scR1Action": "New / Open / Save",
      "guide.scR1Purpose":
        'Create, open, and save <code>.srb</code> boards (use <kbd>Cmd</kbd> on macOS).',
      "guide.scR2Action": "Undo / Redo",
      "guide.scR2Purpose": "Step backward or forward through strokes, edits, and deletions.",
      "guide.scR3Action": "Pen / Eraser / Highlighter",
      "guide.scR3Key": "Toolbar or Stylus buttons",
      "guide.scR3Purpose":
        "Configure pen tablet barrel buttons in Settings for instant eraser or selection switching.",
      "guide.scR4Action": "Split PDF Dock",
      "guide.scR4Key": "Workspace PDF Dock panel",
      "guide.scR4Purpose":
        "Keep an exam or textbook open beside the board and crop regions straight onto your canvas.",
      "guide.scR5Action": "Switch Studio Theme",
      "guide.scR5Key": "Settings → Appearance & UI",
      "guide.scR5Purpose": "Choose Eclipse, Light, Ocean, Forest, Sand, or Lavender with live preview.",

      "build.title": "Building from Source & Licensing | Sersif Board V1.0.0",
      "build.description":
        "Compile Sersif Board V1.0.0 from C++20 source with CMake and Ninja, run GoogleTest suites, and review Rida Sersif (2026) and GNU GPLv2+ attribution.",
      "build.badge": "Developer Guide · V1.0.0",
      "build.heading": "Building from Source & Licensing",
      "build.lead":
        'Sersif Board <code>V1.0.0</code> is written in <strong>C++20</strong> using GTK3, Poppler, QPDF, Lua, PortAudio, and CMake + Ninja.',
      "build.s1Heading": "1. Build & Install Locally",
      "build.s1Intro":
        'Configure, build, and install into a local directory inside <code>build/</code> so themes, icons, and <code>.mo</code> translation catalogs resolve properly:',
      "build.s1Cap": "Standard CMake and Ninja build commands:",
      "build.s2Heading": "2. Running Unit & Integration Tests",
      "build.s2Intro":
        'Enable GoogleTest with <code>-DENABLE_GTEST=ON</code> to compile and run the unit and GTK integration test suites (including offline update-check, <code>.srb</code> serialization, and binary size checks):',
      "build.s2Cap": "Building and executing CTest:",
      "build.s3Heading": "3. Platform-Specific Guides",
      "build.winTitle": "Windows (MSYS2 UCRT64 & NSIS)",
      "build.winBody":
        'Use the <strong>MSYS2 UCRT64</strong> shell with <code>mingw-w64-ucrt-x86_64-*</code> GTK3, Poppler, QPDF, Lua, Ninja, and NSIS packages, then run <code>./windows-setup/package.sh</code> to produce <code>SersifBoard-setup.exe</code>. See <code>readme/WindowsBuild.md</code>.',
      "build.linuxTitle": "Linux Distributions",
      "build.linuxBody":
        'Install GTK3, Poppler-GLib, LibQPDF, LibZip, GtkSourceView 4, LibCurl, PortAudio, and Gettext via your distribution package manager. See <code>readme/LinuxBuild.md</code>.',
      "build.macTitle": "macOS",
      "build.macBody":
        'Build with Homebrew or JHBuild dependencies and package <code>SersifBoard.app</code> into a distributable <code>.dmg</code>. See <code>readme/MacBuild.md</code>.',
      "build.s4Heading": "4. Authorship, GNU GPLv2+ License & Upstream Attribution",
      "build.s4P1":
        '<strong>Sersif Board V1.0.0</strong> is Copyright © 2026 <strong>Rida Sersif</strong> (<a href="https://taalim.sersifacademie.ma/">Sersif Académie</a>), created and maintained by Rida Sersif and distributed under the <strong>GNU General Public License, version 2 or later (GNU GPLv2+)</strong>.',
      "build.s4P2":
        'Sersif Board is built upon the open-source <strong>Xournal++</strong> codebase and portions of <strong>Xournal</strong>, both licensed under GNU GPLv2+. All upstream copyright notices, contributor credits, and third-party asset licenses are preserved verbatim in <code>LICENSE</code>, <code>AUTHORS</code>, <code>copyright.txt</code>, and <code>debian/copyright</code> in the <a href="https://github.com/ridasersif/sersifBoard">GitHub repository</a>.'
    },

    fr: {
      "common.skip": "Aller au contenu principal",
      "nav.ariaLabel": "Navigation principale",
      "nav.menu": "Menu",
      "nav.overview": "Présentation",
      "nav.gettingStarted": "Démarrer",
      "nav.building": "Compilation et licence",
      "nav.releases": "Versions",
      "lang.groupAria": "Sélecteur de langue",
      "theme.toggleAria": "Changer le thème de couleur",
      "theme.dark": "Thème sombre",
      "theme.light": "Thème clair",
      "footer.copyright":
        '<strong>Sersif Board V1.0.0</strong> — Copyright © 2026 Rida Sersif (<a href="https://taalim.sersifacademie.ma/">Sersif Académie</a>).',
      "footer.license":
        'Distribué sous licence GNU GPLv2+. Basé sur les projets libres Xournal++ et Xournal (<code>AUTHORS</code>, <code>copyright.txt</code>, <code>LICENSE</code>).',
      "footer.repo": "Dépôt GitHub",
      "footer.issues": "Signaler un problème",

      "index.title": "Sersif Board V1.0.0 — Tableau blanc interactif et studio d’enseignement scientifique",
      "index.description":
        "Sersif Board V1.0.0 est un tableau blanc interactif rapide et multiplateforme, un studio d’enseignement scientifique et une suite d’annotation PDF développés par Rida Sersif (2026).",
      "index.hero.badge": "Version V1.0.0 (1.0.0) · GNU GPLv2+",
      "index.hero.heading": "Tableau blanc interactif et studio d’enseignement scientifique",
      "index.hero.lead":
        'Conçu en C++20 et GTK3 pour Windows, Linux et macOS, <strong>Sersif Board</strong> offre une encre de stylet à faible latence, un volet PDF partagé, des tableaux natifs <code>.srb</code> et six thèmes de studio pensés pour la classe et les cours en direct.',
      "index.hero.ctaDownload": "Télécharger V1.0.0",
      "index.hero.ctaReleases": "GitHub Releases (v1.0.0)",
      "index.hero.ctaGuide": "Guide d’installation",
      "index.hero.credit":
        "Créé et développé par <strong>Rida Sersif</strong> (2026) · <strong>Sersif Académie</strong> · Basé sur Xournal++ et Xournal.",
      "index.hero.imgAlt":
        "Espace de travail principal de Sersif Board affichant les outils de dessin, l’aperçu latéral et le canevas",

      "index.highlights.heading": "Nouveautés de la version V1.0.0",
      "index.highlights.intro":
        "Sersif Board V1.0.0 établit la base stable 1.0.0 avec des installateurs modernisés, une interface multilingue complète et des outils pédagogiques de haute précision.",
      "index.releaseBar.pill": "Version V1.0.0 · Tag v1.0.0",
      "index.releaseBar.pillLive": "Version publiée vérifiée ·",
      "index.releaseBar.text":
        'Les paquets officiels sont publiés sur <a href="https://github.com/ridasersif/sersifBoard/releases/tag/v1.0.0">GitHub Releases (<code>v1.0.0</code>)</a> et <a href="https://github.com/ridasersif/sersifBoard/releases/latest">Dernière version</a>.',
      "index.releaseBar.latestBtn": "Voir la dernière version",
      "index.highlights.c1Title": "Socle sémantique propre V1.0.0",
      "index.highlights.c1Body":
        'Version sémantique unifiée <code>1.0.0</code> dans CMake, les métadonnées bureau, le bundle macOS, les paquets Linux et les propriétés Windows, attribuée à <strong>Rida Sersif (2026)</strong>.',
      "index.highlights.c2Title": "Installateur Windows haute résolution",
      "index.highlights.c2Body":
        'Assistant NSIS modernisé compatible <code>ManifestDPIAware</code>, identité Éclipse Dark Pro et bleu électrique, interface en français, anglais et arabe, ainsi que des archives portables sans installation.',
      "index.highlights.c3Title": "Portail multilingue et interface traduite à 100 %",
      "index.highlights.c3Body":
        "Traduction intégrale en <strong>français</strong>, <strong>anglais</strong>, <strong>arabe</strong> (avec mise en page RTL native) et <strong>espagnol</strong> dans l’application et sur ce portail.",

      "index.downloads.heading": "Téléchargements multiplateformes V1.0.0",
      "index.downloads.intro":
        'Les workflows GitHub Actions compilent et publient automatiquement les paquets natifs sur <a href="https://github.com/ridasersif/sersifBoard/releases/tag/v1.0.0" data-release-page-link>GitHub Releases</a> pour Windows, Linux et macOS.',
      "index.downloads.winTitle": "Windows (x64 et ARM64)",
      "index.downloads.winDesc":
        'Choisissez l’<strong>installateur NSIS</strong> avec association des fichiers <code>.srb</code> ou l’archive <strong>Portable ZIP</strong> prête à l’emploi avec GTK3 intégré.',
      "index.downloads.winX64Setup": "Windows x64 — Installateur NSIS",
      "index.downloads.winX64Portable": "Windows x64 — ZIP Portable",
      "index.downloads.winArmSetup": "Windows ARM64 — Installateur NSIS",
      "index.downloads.winArmPortable": "Windows ARM64 — ZIP Portable",
      "index.downloads.winGuide": "Étapes d’installation Windows",
      "index.downloads.linuxTitle": "Linux (x86_64 et ARM64)",
      "index.downloads.linuxDesc":
        'Paquets universels <strong>AppImage</strong> ainsi que paquets natifs Debian/Ubuntu <code>.deb</code> et Fedora <code>.rpm</code> avec intégration bureau complète.',
      "index.downloads.linuxAppX64": "Linux x86_64 — AppImage",
      "index.downloads.linuxAppArm": "Linux ARM64 — AppImage",
      "index.downloads.linuxDeb": "Debian / Ubuntu — Paquet .deb",
      "index.downloads.linuxRpm": "Fedora — Paquet .rpm",
      "index.downloads.linuxGuide": "Étapes d’installation Linux",
      "index.downloads.macTitle": "macOS (Apple Silicon et Intel)",
      "index.downloads.macDesc":
        'Images disque autonomes <code>.dmg</code> contenant <code>SersifBoard.app</code> avec prise en charge de la pression du stylet et rendu Retina HiDPI.',
      "index.downloads.macArm": "macOS Apple Silicon (M1–M4)",
      "index.downloads.macX64": "macOS Intel (x64)",
      "index.downloads.macGuide": "Étapes d’installation macOS",
      "index.downloads.btnDownload": "Télécharger",
      "index.downloads.btnRelease": "Voir sur Releases",
      "index.downloads.noteAria": "Note de mise à jour",
      "index.downloads.upgradeNote":
        '<strong>Note aux testeurs pré-V1.0.0 :</strong> Si vous avez testé une préversion <code>1.3.8+sersif</code>, veuillez installer directement <code>V1.0.0</code> depuis <a href="https://github.com/ridasersif/sersifBoard/releases/tag/v1.0.0" data-release-page-link>GitHub Releases</a>, car <code>1.0.0</code> inaugure la numérotation officielle.',

      "index.features.heading": "Capacités du studio",
      "index.features.intro":
        "Conçu pour les enseignants, chercheurs et étudiants qui exigent une écriture fluide, des instruments scientifiques et un flux PDF rapide sans surcouche web lente.",
      "index.features.f1Title": "Format natif <code>.srb</code>",
      "index.features.f1Body":
        'Format XML compressé (<code>&lt;sersifboard&gt;</code>, MIME <code>application/x-srb</code>) avec arrière-plans <code>.srb.bg.pdf</code>, sauvegarde automatique et compatibilité <code>.xopp</code> / <code>.xoj</code>.',
      "index.features.f2Title": "6 thèmes de studio intégrés",
      "index.features.f2Body":
        "Basculez en direct entre six palettes harmonisées appliquées aux barres d’outils, panneaux latéraux et fenêtres :",
      "index.features.f3Title": "Volet PDF partagé et recadrage animé",
      "index.features.f3Body":
        "Affichez un PDF de référence côte à côte avec votre tableau, recadrez un exercice ou un schéma et transférez-le directement sur le canevas.",
      "index.features.f4Title": "Outils scientifiques et greffons Lua",
      "index.features.f4Body":
        "Équerre et compas interactifs, formes géométriques, repères gradués, éditeur de formules LaTeX, notes synchronisées à l’audio et scripts Lua extensibles.",
      "index.features.f5Title": "Vérification automatique des mises à jour",
      "index.features.f5Body":
        "Contrôle discret au démarrage et vérification manuelle via <strong>Aide → Rechercher des mises à jour...</strong> avec lien direct vers chaque nouvelle version GitHub.",
      "index.features.f6Title": "Icônes studio nettes et traduction à 100 %",
      "index.features.f6Body":
        'Icônes de style emoji haute lisibilité et traduction complète à 100 % en <strong>anglais</strong> (<code>en</code>/<code>en_GB</code>), <strong>français</strong> (<code>fr</code>), <strong>espagnol</strong> (<code>es</code>) et <strong>arabe</strong> (<code>ar</code>).',

      "themes.eclipse": "Éclipse",
      "themes.light": "Clair",
      "themes.ocean": "Océan",
      "themes.forest": "Forêt",
      "themes.sand": "Sable",
      "themes.lavender": "Lavande",

      "index.gallery.heading": "Aperçus de l’interface",
      "index.gallery.intro":
        "Découvrez Sersif Board sur les systèmes de bureau, ses barres d’outils personnalisables, la gestion des calques et les papiers scientifiques.",
      "index.gallery.g1Alt": "Sersif Board sous Windows avec barre d’outils studio et canevas",
      "index.gallery.g1Cap": "Sersif Board sous Windows avec style GTK3 natif.",
      "index.gallery.g2Alt": "Sersif Board sous macOS avec vue document",
      "index.gallery.g2Cap": "Sersif Board sous macOS avec prise en charge Retina et tablettes à stylet.",
      "index.gallery.g3Alt": "Sélecteur de modèles de papier ligné, quadrillé et pointillé",
      "index.gallery.g3Cap": "Arrière-plans lignés, millimétrés, pointillés, isométriques et personnalisés.",
      "index.gallery.g4Alt": "Panneau latéral de gestion des calques",
      "index.gallery.g4Cap": "Calques indépendants pour corrigés, superpositions et annotations PDF.",
      "index.gallery.g5Alt": "Personnalisation de la barre d’outils et de la palette de couleurs",
      "index.gallery.g5Cap": "Barres d’outils emoji personnalisables pensées pour la lisibilité en classe.",

      "guide.title": "Démarrer et guide d’installation | Sersif Board V1.0.0",
      "guide.description":
        "Installation pas à pas de Sersif Board V1.0.0 sur Windows, Linux et macOS, mises à jour automatiques, format .srb et raccourcis clavier.",
      "guide.badge": "Documentation utilisateur · V1.0.0",
      "guide.heading": "Démarrer avec Sersif Board",
      "guide.lead":
        'Installez Sersif Board <code>V1.0.0</code> étape par étape sur Windows, Linux ou macOS, configurez les mises à jour et maîtrisez le format <code>.srb</code> ainsi que le volet PDF partagé.',
      "guide.s1Heading": "1. Installation pas à pas par plateforme",
      "guide.winTitle": "Windows (Installateur NSIS et ZIP Portable)",
      "guide.winOptA": "Option A — Installateur NSIS (recommandé)",
      "guide.winA1":
        'Téléchargez <code>sersif-board-1.0.0-windows-setup-AMD64.exe</code> (ou <code>ARM64.exe</code>) depuis <a href="https://github.com/ridasersif/sersifBoard/releases/tag/v1.0.0" data-release-page-link>GitHub Releases</a>.',
      "guide.winA2":
        "Double-cliquez sur l’installateur et choisissez la langue de l’assistant (<strong>English</strong>, <strong>Français</strong> ou <strong>العربية</strong>).",
      "guide.winA3":
        'Choisissez l’installation utilisateur ou système, conservez les associations <code>.srb</code> / <code>.xopp</code> cochées et terminez l’assistant.',
      "guide.winA4":
        "Lancez <strong>Sersif Board</strong> depuis le menu Démarrer ou le raccourci du Bureau.",
      "guide.winOptB": "Option B — Archive ZIP Portable sans installation",
      "guide.winB1":
        'Téléchargez <code>sersif-board-1.0.0-windows-portable-AMD64.zip</code> (ou <code>ARM64.zip</code>).',
      "guide.winB2":
        'Extrayez l’archive dans un dossier ou sur une clé USB et lancez <code>bin\\SersifBoard.exe</code> directement sans modifier le registre Windows.',
      "guide.linuxTitle": "Linux (AppImage, DEB, RPM)",
      "guide.linux1":
        '<strong>AppImage universel (x86_64 / ARM64) :</strong> Téléchargez <code>sersif-board-1.0.0-x86_64.AppImage</code> (ou <code>aarch64.AppImage</code>), rendez-le exécutable et lancez-le :',
      "guide.linux2":
        '<strong>Debian / Ubuntu (<code>.deb</code>) :</strong> Installez le paquet téléchargé avec résolution automatique des dépendances :',
      "guide.linux3": '<strong>Fedora (<code>.rpm</code>) :</strong> Installez via DNF :',
      "guide.macTitle": "macOS (Image disque DMG)",
      "guide.mac1":
        'Téléchargez <code>sersif-board-1.0.0-macOS-ARM64.dmg</code> pour Apple Silicon (M1–M4) ou <code>sersif-board-1.0.0-macOS-X64.dmg</code> pour Mac Intel.',
      "guide.mac2":
        'Ouvrez le fichier <code>.dmg</code> et glissez <code>SersifBoard.app</code> dans votre dossier <strong>Applications</strong>.',
      "guide.mac3":
        "Au premier lancement, si Gatekeeper affiche un avertissement pour une version non signée, ouvrez <strong>Réglages Système → Confidentialité et sécurité → Ouvrir quand même</strong>, ou exécutez :",

      "guide.s2Heading": "2. Mises à jour automatiques et manuelles",
      "guide.s2Intro":
        'Sersif Board interroge l’API GitHub Releases de <code>ridasersif/sersifBoard</code> en HTTPS sans jamais bloquer la zone de dessin :',
      "guide.s2Li1":
        "<strong>Vérification au démarrage :</strong> Activée par défaut. Lorsqu’une nouvelle version stable est disponible, une bannière discrète s’affiche avec le bouton <strong>Ouvrir la page des versions</strong>.",
      "guide.s2Li2":
        "<strong>Vérification manuelle :</strong> Ouvrez <strong>Aide → Rechercher des mises à jour...</strong> ou cliquez sur <strong>Vérifier maintenant</strong> dans les <strong>Paramètres</strong>.",
      "guide.s2Li3":
        "<strong>Confidentialité :</strong> Décochez à tout moment <em>Rechercher automatiquement les mises à jour au démarrage</em> dans les Paramètres.",
      "guide.s2Li4":
        '<strong>Note pré-V1.0.0 :</strong> Les testeurs utilisant une préversion <code>1.3.8+sersif</code> doivent installer <code>V1.0.0</code> directement, car <code>1.0.0</code> démarre la numérotation officielle.',

      "guide.s3Heading": "3. Format natif <code>.srb</code> et compatibilité",
      "guide.srbCaption": "Extensions de documents et fichiers compagnons pris en charge",
      "guide.srbCol1": "Extension",
      "guide.srbCol2": "Rôle",
      "guide.srbCol3": "Notes de compatibilité",
      "guide.srbR1Role": 'Document natif Sersif Board (<code>application/x-srb</code>)',
      "guide.srbR1Note":
        'Archive XML compressée gzip avec racine <code>&lt;sersifboard&gt;</code> ; format par défaut des nouveaux tableaux.',
      "guide.srbR2Role": "Arrière-plan PDF attaché",
      "guide.srbR2Note":
        "Enregistré automatiquement à côté du tableau lors de l’annotation d’une copie d’un PDF source.",
      "guide.srbR3Role": "Sauvegarde automatique et récupération",
      "guide.srbR3Note":
        "Généré automatiquement afin de préserver votre travail en cas d’interruption imprévue.",
      "guide.srbR4Role": "Fichiers Xournal++ / Xournal",
      "guide.srbR4Note":
        'Ouverts sans perte ; l’enregistrement sur place d’un fichier <code>.xopp</code> conserve sa balise racine <code>&lt;xournal&gt;</code>.',

      "guide.s4Heading": "4. Flux de travail et raccourcis essentiels",
      "guide.scCaption": "Actions courantes et raccourcis clavier",
      "guide.scCol1": "Action",
      "guide.scCol2": "Raccourci",
      "guide.scCol3": "Objectif",
      "guide.scR1Action": "Nouveau / Ouvrir / Enregistrer",
      "guide.scR1Purpose":
        'Créer, ouvrir et enregistrer des tableaux <code>.srb</code> (utilisez <kbd>Cmd</kbd> sur macOS).',
      "guide.scR2Action": "Annuler / Rétablir",
      "guide.scR2Purpose": "Revenir en arrière ou rétablir les tracés, modifications et suppressions.",
      "guide.scR3Action": "Stylo / Gomme / Surligneur",
      "guide.scR3Key": "Barre d’outils ou boutons du stylet",
      "guide.scR3Purpose":
        "Configurez les boutons du stylet dans les Paramètres pour basculer instantanément vers la gomme ou la sélection.",
      "guide.scR4Action": "Volet PDF partagé",
      "guide.scR4Key": "Panneau PDF Dock",
      "guide.scR4Purpose":
        "Gardez un sujet d’examen ou un manuel ouvert à côté du tableau et recadrez des zones directement sur la page.",
      "guide.scR5Action": "Changer de thème",
      "guide.scR5Key": "Paramètres → Apparence",
      "guide.scR5Purpose":
        "Choisissez Éclipse, Clair, Océan, Forêt, Sable ou Lavande avec aperçu en direct.",

      "build.title": "Compilation depuis les sources et licence | Sersif Board V1.0.0",
      "build.description":
        "Compiler Sersif Board V1.0.0 en C++20 avec CMake et Ninja, exécuter les tests GoogleTest et consulter les mentions Rida Sersif (2026) et GNU GPLv2+.",
      "build.badge": "Guide développeur · V1.0.0",
      "build.heading": "Compilation depuis les sources et licence",
      "build.lead":
        'Sersif Board <code>V1.0.0</code> est écrit en <strong>C++20</strong> avec GTK3, Poppler, QPDF, Lua, PortAudio et CMake + Ninja.',
      "build.s1Heading": "1. Compiler et installer localement",
      "build.s1Intro":
        'Configurez, compilez et installez dans un répertoire local <code>build/</code> afin que les thèmes, icônes et catalogues de traduction <code>.mo</code> soient chargés correctement :',
      "build.s1Cap": "Commandes standard CMake et Ninja :",
      "build.s2Heading": "2. Exécuter les tests unitaires et d’intégration",
      "build.s2Intro":
        'Activez GoogleTest avec <code>-DENABLE_GTEST=ON</code> pour compiler et lancer la suite de tests (vérification de mise à jour hors ligne, sérialisation <code>.srb</code> et taille binaire) :',
      "build.s2Cap": "Compilation et exécution de CTest :",
      "build.s3Heading": "3. Guides par système d’exploitation",
      "build.winTitle": "Windows (MSYS2 UCRT64 et NSIS)",
      "build.winBody":
        'Utilisez le terminal <strong>MSYS2 UCRT64</strong> avec les paquets <code>mingw-w64-ucrt-x86_64-*</code> (GTK3, Poppler, QPDF, Lua, Ninja et NSIS), puis lancez <code>./windows-setup/package.sh</code> pour générer <code>SersifBoard-setup.exe</code>. Voir <code>readme/WindowsBuild.md</code>.',
      "build.linuxTitle": "Distributions Linux",
      "build.linuxBody":
        'Installez GTK3, Poppler-GLib, LibQPDF, LibZip, GtkSourceView 4, LibCurl, PortAudio et Gettext via votre gestionnaire de paquets. Voir <code>readme/LinuxBuild.md</code>.',
      "build.macTitle": "macOS",
      "build.macBody":
        'Compilez avec Homebrew ou JHBuild et empaquetez <code>SersifBoard.app</code> dans une image disque <code>.dmg</code>. Voir <code>readme/MacBuild.md</code>.',
      "build.s4Heading": "4. Paternité, licence GNU GPLv2+ et attributions amont",
      "build.s4P1":
        '<strong>Sersif Board V1.0.0</strong> est Copyright © 2026 <strong>Rida Sersif</strong> (<a href="https://taalim.sersifacademie.ma/">Sersif Académie</a>), créé et maintenu par Rida Sersif sous licence <strong>GNU GPLv2 ou ultérieure (GNU GPLv2+)</strong>.',
      "build.s4P2":
        'Sersif Board s’appuie sur le code source libre de <strong>Xournal++</strong> et des composants de <strong>Xournal</strong>, tous deux sous licence GNU GPLv2+. L’ensemble des mentions légales et crédits d’origine est conservé intégralement dans <code>LICENSE</code>, <code>AUTHORS</code>, <code>copyright.txt</code> et <code>debian/copyright</code> sur le <a href="https://github.com/ridasersif/sersifBoard">dépôt GitHub</a>.'
    },

    ar: {
      "common.skip": "التخطي إلى المحتوى الرئيسي",
      "nav.ariaLabel": "التنقل الرئيسي",
      "nav.menu": "القائمة",
      "nav.overview": "نظرة عامة",
      "nav.gettingStarted": "دليل البدء والتثبيت",
      "nav.building": "البناء والترخيص",
      "nav.releases": "الإصدارات",
      "lang.groupAria": "مبدل اللغة",
      "theme.toggleAria": "تبديل سمة الألوان",
      "theme.dark": "الوضع الداكن",
      "theme.light": "الوضع الفاتح",
      "footer.copyright":
        '<strong>Sersif Board V1.0.0</strong> — جميع الحقوق محفوظة © 2026 <strong>رضى سرسيف (Rida Sersif)</strong> (<a href="https://taalim.sersifacademie.ma/">أكاديمية سرسيف</a>).',
      "footer.license":
        'مرخّص بموجب رخصة GNU GPLv2+. مبني على المشروعين مفتوحي المصدر Xournal++ وXournal (ملفات <code>AUTHORS</code> و<code>copyright.txt</code> و<code>LICENSE</code>).',
      "footer.repo": "مستودع GitHub",
      "footer.issues": "الإبلاغ عن مشكلة",

      "index.title": "Sersif Board V1.0.0 — السبورة التفاعلية واستوديو التدريس العلمي",
      "index.description":
        "Sersif Board V1.0.0 سبورة تفاعلية سريعة ومتعددة المنصات، واستوديو متكامل للتدريس العلمي والتعليق على ملفات PDF من تطوير رضى سرسيف (2026).",
      "index.hero.badge": "الإصدار V1.0.0 (1.0.0) · رخصة GNU GPLv2+",
      "index.hero.heading": "السبورة التفاعلية واستوديو التدريس العلمي",
      "index.hero.lead":
        'طُوّر برنامج <strong>Sersif Board</strong> بلغة C++20 ومكتبة GTK3 لأنظمة ويندوز ولينكس وماك، ليقدّم حبراً رقمياً منخفض الكمون، ولوحة PDF جانبية مدمجة، وصيغة <code>.srb</code> الأصلية، وست سمات بصرية مصممة للفصول الدراسية والمحاضرات المباشرة.',
      "index.hero.ctaDownload": "تحميل V1.0.0",
      "index.hero.ctaReleases": "إصدارات GitHub (v1.0.0)",
      "index.hero.ctaGuide": "دليل البدء والتثبيت",
      "index.hero.credit":
        "من ابتكار وتطوير <strong>رضى سرسيف (Rida Sersif)</strong> (2026) · <strong>Sersif Académie</strong> · مبني على Xournal++ وXournal.",
      "index.hero.imgAlt":
        "واجهة استوديو Sersif Board الرئيسية وتظهر فيها أدوات الرسم والشريط الجانبي ولوحة العمل",

      "index.highlights.heading": "أبرز مستجدات الإصدار V1.0.0",
      "index.highlights.intro":
        "يؤسس الإصدار V1.0.0 من Sersif Board للنسخة المستقرة 1.0.0 مع مثبتات حديثة ودعم كامل للغات الثلاث وأدوات سبورة علمية متقدمة.",
      "index.releaseBar.pill": "الإصدار V1.0.0 · الوسم v1.0.0",
      "index.releaseBar.pillLive": "تم التحقق من الإصدار المنشور ·",
      "index.releaseBar.text":
        'تُنشر الحزم الرسمية تلقائياً عبر <a href="https://github.com/ridasersif/sersifBoard/releases/tag/v1.0.0">صفحة إصدارات GitHub (<code>v1.0.0</code>)</a> ورابط <a href="https://github.com/ridasersif/sersifBoard/releases/latest">أحدث إصدار</a>.',
      "index.releaseBar.latestBtn": "عرض أحدث إصدار",
      "index.highlights.c1Title": "أساس إصدار نظيف V1.0.0",
      "index.highlights.c1Body":
        'ترقيم دلالي موحّد <code>1.0.0</code> عبر CMake وبيانات سطح المكتب وحزمة macOS وحزم لينكس وخصائص ملفات ويندوز، منسوب حصرياً إلى <strong>رضى سرسيف (2026)</strong>.',
      "index.highlights.c2Title": "مثبّت ويندوز حديث عالي الدقة (High-DPI)",
      "index.highlights.c2Body":
        'معالج تثبيت NSIS مطوّر بدعم <code>ManifestDPIAware</code> وهوية Éclipse Dark Pro والأزرق الكهربائي، بواجهة عربية وفرنسية وإنجليزية، مع نسخة محمولة ZIP لا تتطلب تثبيتاً.',
      "index.highlights.c3Title": "بوابة متعددة اللغات وواجهة معرّبة 100%",
      "index.highlights.c3Body":
        "تعريب كامل بنسبة 100% للغة <strong>العربية</strong> (مع تخطيط RTL أصيل) و<strong>الفرنسية</strong> و<strong>الإنجليزية</strong> و<strong>الإسبانية</strong> في التطبيق والبوابة.",

      "index.downloads.heading": "تحميل Sersif Board V1.0.0 لجميع الأنظمة",
      "index.downloads.intro":
        'تقوم مسارات GitHub Actions ببناء ونشر الحزم الأصلية عبر <a href="https://github.com/ridasersif/sersifBoard/releases/tag/v1.0.0" data-release-page-link>إصدارات GitHub</a> لأنظمة ويندوز ولينكس وماك.',
      "index.downloads.winTitle": "ويندوز (Windows x64 وARM64)",
      "index.downloads.winDesc":
        'اختر <strong>مثبّت NSIS</strong> مع ربط تلقائي لملفات <code>.srb</code>، أو <strong>النسخة المحمولة ZIP</strong> الجاهزة للتشغيل الفوري مع بيئة GTK3.',
      "index.downloads.winX64Setup": "ويندوز x64 — مثبّت NSIS",
      "index.downloads.winX64Portable": "ويندوز x64 — نسخة محمولة ZIP",
      "index.downloads.winArmSetup": "ويندوز ARM64 — مثبّت NSIS",
      "index.downloads.winArmPortable": "ويندوز ARM64 — نسخة محمولة ZIP",
      "index.downloads.winGuide": "خطوات التثبيت على ويندوز",
      "index.downloads.linuxTitle": "لينكس (Linux x86_64 وARM64)",
      "index.downloads.linuxDesc":
        'حزم <strong>AppImage</strong> الشاملة بالإضافة إلى حزم <code>.deb</code> لديبيان وأوبونتو وحزم <code>.rpm</code> لفيدورا مع تكامل كامل لسطح المكتب.',
      "index.downloads.linuxAppX64": "لينكس x86_64 — حزمة AppImage",
      "index.downloads.linuxAppArm": "لينكس ARM64 — حزمة AppImage",
      "index.downloads.linuxDeb": "ديبيان / أوبونتو — حزمة .deb",
      "index.downloads.linuxRpm": "فيدورا — حزمة .rpm",
      "index.downloads.linuxGuide": "خطوات التثبيت على لينكس",
      "index.downloads.macTitle": "ماك (macOS Apple Silicon وIntel)",
      "index.downloads.macDesc":
        'صور أقراص مستقلة <code>.dmg</code> تتضمن تطبيق <code>SersifBoard.app</code> مع دعم حساسية الضغط للقلم وشاشات Retina عالية الدقة.',
      "index.downloads.macArm": "ماك Apple Silicon (M1–M4)",
      "index.downloads.macX64": "ماك معالجات Intel (x64)",
      "index.downloads.macGuide": "خطوات التثبيت على ماك",
      "index.downloads.btnDownload": "تحميل مباشر",
      "index.downloads.btnRelease": "صفحة الإصدارات",
      "index.downloads.noteAria": "تنبيه الترقية",
      "index.downloads.upgradeNote":
        '<strong>تنبيه لمختبري النسخة التجريبية السابقة:</strong> إذا كنت قد جرّبت سابقاً نسخة تجريبية غير منشورة برقم <code>1.3.8+sersif</code>، يُرجى تثبيت الإصدار الرسمي <code>V1.0.0</code> مباشرة من <a href="https://github.com/ridasersif/sersifBoard/releases/tag/v1.0.0" data-release-page-link>إصدارات GitHub</a>، لأن <code>1.0.0</code> يبدأ الترقيم الرسمي المستقر.',

      "index.features.heading": "قدرات وإمكانات الاستوديو",
      "index.features.intro":
        "صُمّم للمعلمين والباحثين والطلبة الذين يحتاجون إلى خط يدوي دقيق، وأدوات هندسية ورياضية، ومعالجة سلسة لملفات PDF دون ثقل تطبيقات الويب.",
      "index.features.f1Title": "صيغة الملفات الأصلية <code>.srb</code>",
      "index.features.f1Body":
        'ملف XML مضغوط بفعالية (<code>&lt;sersifboard&gt;</code>، نوع MIME <code>application/x-srb</code>) مع خلفيات مرافقة <code>.srb.bg.pdf</code>، وحفظ تلقائي، وتوافق كامل مع ملفات <code>.xopp</code> و<code>.xoj</code>.',
      "index.features.f2Title": "6 سمات استوديو مدمجة",
      "index.features.f2Body":
        "بدّل فوراً بين ست لوحات ألوان متناسقة تشمل الأشرطة العلوية وأدوات الرسم والألواح الجانبية والنوافذ:",
      "index.features.f3Title": "لوحة PDF الجانبية والاقتصاص المباشر",
      "index.features.f3Body":
        "ثبّت ملف PDF مرجعياً بجانب السبورة، واقتطع أي تمرين أو شكل هندسي وانقله بسلاسة إلى لوحة الرسم النشطة.",
      "index.features.f4Title": "أدوات علمية وهندسية وإضافات Lua",
      "index.features.f4Body":
        "مثلث رسم (كوس) وفرجار تفاعليان، وأشكال هندسية، وشبكات إحداثيات، ومحرّر معادلات LaTeX مدمج، وملاحظات متزامنة مع الصوت، وإضافات برمجية بلغة Lua.",
      "index.features.f5Title": "التحقق التلقائي من التحديثات",
      "index.features.f5Body":
        "فحص اختياري في الخلفية عند بدء التشغيل وفحص يدوي عبر <strong>مساعدة ← التحقق من التحديثات...</strong> لتنبيهك برابط مباشر فور توفر إصدار جديد على GitHub.",
      "index.features.f6Title": "أيقونات استوديو واضحة وتعريب شامل 100%",
      "index.features.f6Body":
        'أيقونات واضحة بأسلوب إيموجي مخصصة لقاعات الدراسة إلى جانب ترجمة كاملة بنسبة 100% للغات <strong>العربية</strong> (<code>ar</code>) و<strong>الفرنسية</strong> (<code>fr</code>) و<strong>الإنجليزية</strong> (<code>en</code>/<code>en_GB</code>) و<strong>الإسبانية</strong> (<code>es</code>).',

      "themes.eclipse": "إكليبس (داكن)",
      "themes.light": "فاتح",
      "themes.ocean": "محيط",
      "themes.forest": "غابة",
      "themes.sand": "رمال",
      "themes.lavender": "خزامى",

      "index.gallery.heading": "لقطات من واجهة البرنامج",
      "index.gallery.intro":
        "استكشف Sersif Board عبر مختلف أنظمة سطح المكتب، مع أشرطة الأدوات القابلة للتخصيص وإدارة الطبقات وخلفيات الورق العلمية.",
      "index.gallery.g1Alt": "برنامج Sersif Board يعمل على نظام ويندوز مع شريط الأدوات ولوحة الرسم",
      "index.gallery.g1Cap": "Sersif Board على نظام ويندوز بتنسيق استوديو GTK3 الأصيل.",
      "index.gallery.g2Alt": "برنامج Sersif Board يعمل على نظام ماك مع عرض المستند",
      "index.gallery.g2Cap": "Sersif Board على نظام ماك مع دعم شاشات Retina والألواح الرقمية.",
      "index.gallery.g3Alt": "منتقي خلفيات الورق المسطّرة والمربعات والمنقّطة",
      "index.gallery.g3Cap": "خلفيات صفحات مسطّرة وميليمترية ومنقّطة ومتساوية القياس ومخصّصة.",
      "index.gallery.g4Alt": "الشريط الجانبي لإدارة الطبقات والتحكم في ظهورها",
      "index.gallery.g4Cap": "طبقات رسم مستقلة للحلول والتوضيحات والتعليقات فوق ملفات PDF.",
      "index.gallery.g5Alt": "تخطيط شريط أدوات الاستوديو القابل للتخصيص ولوحة الألوان",
      "index.gallery.g5Cap": "أشرطة أدوات قابلة للتخصيص مصممة لوضوح العرض داخل القسم.",

      "guide.title": "دليل البدء والتثبيت | Sersif Board V1.0.0",
      "guide.description":
        "شرح خطوة بخطوة لتثبيت Sersif Board V1.0.0 على ويندوز ولينكس وماك، وضبط التحديثات التلقائية، وصيغة .srb، واختصارات لوحة المفاتيح.",
      "guide.badge": "توثيق المستخدم · V1.0.0",
      "guide.heading": "البدء باستخدام Sersif Board",
      "guide.lead":
        'ثبّت برنامج Sersif Board <code>V1.0.0</code> خطوة بخطوة على ويندوز أو لينكس أو ماك، واضبط التحديثات التلقائية، وتعرّف على صيغة <code>.srb</code> ولوحة PDF الجانبية.',
      "guide.s1Heading": "1. خطوات التثبيت حسب نظام التشغيل",
      "guide.winTitle": "ويندوز (مثبّت NSIS والنسخة المحمولة ZIP)",
      "guide.winOptA": "الخيار أ — مثبّت NSIS (موصى به)",
      "guide.winA1":
        'حمّل الملف <code>sersif-board-1.0.0-windows-setup-AMD64.exe</code> (أو <code>ARM64.exe</code>) من <a href="https://github.com/ridasersif/sersifBoard/releases/tag/v1.0.0" data-release-page-link>إصدارات GitHub</a>.',
      "guide.winA2":
        "انقر نقراً مزدوجاً على المثبّت واختر لغة المعالج (<strong>العربية</strong> أو <strong>Français</strong> أو <strong>English</strong>).",
      "guide.winA3":
        'حدّد التثبيت للمستخدم الحالي أو لجميع المستخدمين، وأبقِ ربط صيغ <code>.srb</code> و<code>.xopp</code> مفعّلاً ثم أكمل التثبيت.',
      "guide.winA4":
        "شغّل <strong>Sersif Board</strong> من قائمة ابدأ أو اختصار سطح المكتب.",
      "guide.winOptB": "الخيار ب — النسخة المحمولة ZIP دون تثبيت",
      "guide.winB1":
        'حمّل الأرشيف <code>sersif-board-1.0.0-windows-portable-AMD64.zip</code> (أو <code>ARM64.zip</code>).',
      "guide.winB2":
        'فكّ ضغط الأرشيف في أي مجلد أو وحدة تخزين USB وشغّل <code>bin\\SersifBoard.exe</code> مباشرة دون تعديل سجل النظام.',
      "guide.linuxTitle": "لينكس (AppImage وDEB وRPM)",
      "guide.linux1":
        '<strong>حزمة AppImage الشاملة (x86_64 / ARM64):</strong> حمّل <code>sersif-board-1.0.0-x86_64.AppImage</code> (أو <code>aarch64.AppImage</code>)، ثم امنحه صلاحية التنفيذ وشغّله:',
      "guide.linux2":
        '<strong>ديبيان / أوبونتو (<code>.deb</code>):</strong> ثبّت الحزمة المحمّلة مع معالجة الاعتماديات تلقائياً:',
      "guide.linux3": '<strong>فيدورا (<code>.rpm</code>):</strong> ثبّت عبر أداة DNF:',
      "guide.macTitle": "ماك (صورة القرص DMG)",
      "guide.mac1":
        'حمّل <code>sersif-board-1.0.0-macOS-ARM64.dmg</code> لأجهزة Apple Silicon (M1–M4) أو <code>sersif-board-1.0.0-macOS-X64.dmg</code> لأجهزة Intel.',
      "guide.mac2":
        'افتح ملف <code>.dmg</code> واسحب تطبيق <code>SersifBoard.app</code> إلى مجلد <strong>Applications</strong>.',
      "guide.mac3":
        "عند التشغيل الأول، إذا عرض نظام Gatekeeper تنبيهاً حول حزمة غير موقّعة، افتح <strong>إعدادات النظام ← الخصوصية والأمان ← الفتح على أي حال</strong>، أو نفّذ الأمر التالي:",

      "guide.s2Heading": "2. التحقق التلقائي واليدوي من التحديثات",
      "guide.s2Intro":
        'يستعلم Sersif Board عن صفحة إصدارات GitHub لمستودع <code>ridasersif/sersifBoard</code> عبر HTTPS في الخلفية دون إعاقة لوحة الرسم:',
      "guide.s2Li1":
        "<strong>الفحص عند بدء التشغيل:</strong> مفعّل افتراضياً. عند توفر إصدار مستقر أحدث، يظهر شريط تنبيه لطيف أعلى مساحة العمل مع زر <strong>فتح صفحة الإصدارات</strong>.",
      "guide.s2Li2":
        "<strong>الفحص اليدوي:</strong> اختر <strong>مساعدة ← التحقق من التحديثات...</strong> من شريط القوائم، أو افتح <strong>الإعدادات</strong> واضغط <strong>التحقق الآن</strong>.",
      "guide.s2Li3":
        "<strong>الخصوصية والتحكم:</strong> يمكنك إلغاء تحديد خيار <em>التحقق تلقائياً من التحديثات عند البدء</em> من الإعدادات في أي وقت.",
      "guide.s2Li4":
        '<strong>ملاحظة الترقية من النسخ التجريبية:</strong> يُنصح مختبرو النسخة التجريبية السابقة <code>1.3.8+sersif</code> بتحميل <code>V1.0.0</code> وتثبيته مباشرة، لأن <code>1.0.0</code> يبدأ الترقيم الرسمي النظيف.',

      "guide.s3Heading": "3. صيغة الملفات الأصلية <code>.srb</code> والتوافق",
      "guide.srbCaption": "امتدادات المستندات والملفات المرافقة المدعومة",
      "guide.srbCol1": "الامتداد",
      "guide.srbCol2": "الدور",
      "guide.srbCol3": "ملاحظات التوافق",
      "guide.srbR1Role": 'مستند Sersif Board الأصلي (<code>application/x-srb</code>)',
      "guide.srbR1Note":
        'أرشيف XML مضغوط بـ gzip يستخدم العنصر الجذري <code>&lt;sersifboard&gt;</code>؛ الصيغة الافتراضية للسبورات الجديدة.',
      "guide.srbR2Role": "خلفية PDF مرفقة",
      "guide.srbR2Note":
        "يُحفظ تلقائياً بجانب ملف السبورة عند التعليق على نسخة من ملف PDF مصدري.",
      "guide.srbR3Role": "الحفظ التلقائي والاسترداد عند الأعطال",
      "guide.srbR3Note": "يُنشأ تلقائياً لضمان عدم ضياع عملك عند أي انقطاع مفاجئ.",
      "guide.srbR4Role": "ملفات Xournal++ / Xournal السابقة",
      "guide.srbR4Note":
        'تُفتح بسلاسة تامة؛ وعند حفظ ملف <code>.xopp</code> في مكانه يحافظ على وسم <code>&lt;xournal&gt;</code> الجذري للتبادل.',

      "guide.s4Heading": "4. إجراءات العمل الأساسية واختصارات لوحة المفاتيح",
      "guide.scCaption": "الإجراءات الشائعة واختصارات لوحة المفاتيح",
      "guide.scCol1": "الإجراء",
      "guide.scCol2": "الاختصار",
      "guide.scCol3": "الغرض",
      "guide.scR1Action": "جديد / فتح / حفظ",
      "guide.scR1Purpose":
        'إنشاء وفتح وحفظ سبورات <code>.srb</code> (استخدم <kbd>Cmd</kbd> على نظام ماك).',
      "guide.scR2Action": "تراجع / إعادة",
      "guide.scR2Purpose": "التراجع عن الخطوات أو إعادتها للخطوط والتعديلات والمحو.",
      "guide.scR3Action": "القلم / الممحاة / التمييز",
      "guide.scR3Key": "شريط الأدوات أو أزرار القلم",
      "guide.scR3Purpose":
        "خصّص أزرار القلم اللوحي من الإعدادات للتبديل الفوري إلى الممحاة أو التحديد.",
      "guide.scR4Action": "لوحة PDF الجانبية",
      "guide.scR4Key": "لوحة PDF Dock في مساحة العمل",
      "guide.scR4Purpose":
        "أبقِ ورقة الامتحان أو الكتاب مفتوحة بجانب السبورة واقتطع الأجزاء مباشرة نحو لوحتك.",
      "guide.scR5Action": "تبديل سمة الاستوديو",
      "guide.scR5Key": "الإعدادات ← المظهر والواجهة",
      "guide.scR5Purpose":
        "اختر من بين سمات إكليبس أو الفاتح أو المحيط أو الغابة أو الرمال أو الخزامى مع معاينة فورية.",

      "build.title": "البناء من المصدر والترخيص | Sersif Board V1.0.0",
      "build.description":
        "بناء Sersif Board V1.0.0 من الشيفرة المصدرية C++20 باستخدام CMake وNinja، وتشغيل اختبارات GoogleTest، ومراجعة حقوق رضى سرسيف (2026) ورخصة GNU GPLv2+.",
      "build.badge": "دليل المطورين · V1.0.0",
      "build.heading": "البناء من الشيفرة المصدرية والترخيص",
      "build.lead":
        'كُتب Sersif Board <code>V1.0.0</code> بلغة <strong>C++20</strong> بالاعتماد على GTK3 وPoppler وQPDF وLua وPortAudio ونظام البناء CMake + Ninja.',
      "build.s1Heading": "1. البناء والتثبيت محلياً",
      "build.s1Intro":
        'قم بتهيئة المشروع وبنائه وتثبيته محلياً داخل مجلد <code>build/</code> لضمان تحميل السمات والأيقونات وملفات الترجمة <code>.mo</code> بصورة سليمة:',
      "build.s1Cap": "أوامر البناء القياسية عبر CMake وNinja:",
      "build.s2Heading": "2. تشغيل اختبارات الوحدة والتكامل",
      "build.s2Intro":
        'فعّل حزمة GoogleTest عبر الخيار <code>-DENABLE_GTEST=ON</code> لبناء وتشغيل اختبارات الوحدة وتكامل GTK (بما في ذلك فحص التحديثات دون إنترنت، وتسلسل <code>.srb</code>، وحجم الملف التنفيذي):',
      "build.s2Cap": "بناء وتنفيذ اختبارات CTest:",
      "build.s3Heading": "3. أدلة البناء حسب النظام",
      "build.winTitle": "ويندوز (MSYS2 UCRT64 وNSIS)",
      "build.winBody":
        'استخدم طرفية <strong>MSYS2 UCRT64</strong> مع حزم <code>mingw-w64-ucrt-x86_64-*</code> (GTK3 وPoppler وQPDF وLua وNinja وNSIS)، ثم نفّذ <code>./windows-setup/package.sh</code> لإنتاج <code>SersifBoard-setup.exe</code>. راجع <code>readme/WindowsBuild.md</code>.',
      "build.linuxTitle": "توزيعات لينكس",
      "build.linuxBody":
        'ثبّت حزم التطوير لـ GTK3 وPoppler-GLib وLibQPDF وLibZip وGtkSourceView 4 وLibCurl وPortAudio وGettext عبر مدير حزم التوزيعة. راجع <code>readme/LinuxBuild.md</code>.',
      "build.macTitle": "ماك (macOS)",
      "build.macBody":
        'ابنِ الاعتماديات عبر Homebrew أو JHBuild وحزّم تطبيق <code>SersifBoard.app</code> داخل ملف <code>.dmg</code> قابل للتوزيع. راجع <code>readme/MacBuild.md</code>.',
      "build.s4Heading": "4. حقوق التأليف ورخصة GNU GPLv2+ والإسناد الأصلي",
      "build.s4P1":
        '<strong>Sersif Board V1.0.0</strong> حقوق التأليف © 2026 <strong>رضى سرسيف (Rida Sersif)</strong> (<a href="https://taalim.sersifacademie.ma/">Sersif Académie</a>)، طوّره ويصونه رضى سرسيف ويُوزّع بموجب رخصة <strong>GNU العمومية الإصدار 2 أو أحدث (GNU GPLv2+)</strong>.',
      "build.s4P2":
        'بُني Sersif Board على الشيفرة المصدرية مفتوحة المصدر لمشروع <strong>Xournal++</strong> وأجزاء من <strong>Xournal</strong> الخاضعين لرخصة GNU GPLv2+. وتُحفظ جميع إشعارات حقوق النشر الأصلية وأسماء المساهمين وتراخيص المكونات الخارجية حرفياً في ملفات <code>LICENSE</code> و<code>AUTHORS</code> و<code>copyright.txt</code> و<code>debian/copyright</code> داخل <a href="https://github.com/ridasersif/sersifBoard">مستودع GitHub</a>.'
    }
  };

  /* 1. Color scheme toggle (modern-web-guidance dark-mode-toggle pattern) */
  const metaColorScheme = document.querySelector('meta[name="color-scheme"]');
  const themeBtn = document.querySelector("[data-theme-toggle]");
  const darkQuery = window.matchMedia("(prefers-color-scheme: dark)");

  const getStoredScheme = () => {
    try {
      const value = localStorage.getItem(THEME_KEY);
      return value === "light" || value === "dark" ? value : null;
    } catch {
      return null;
    }
  };

  const applyScheme = (scheme) => {
    if (metaColorScheme) {
      metaColorScheme.content = scheme ?? "light dark";
    }
  };

  if (themeBtn) {
    themeBtn.addEventListener("click", () => {
      const stored = getStoredScheme();
      const systemScheme = darkQuery.matches ? "dark" : "light";
      const currentRendered = stored ?? systemScheme;
      const targetScheme = currentRendered === "dark" ? "light" : "dark";

      try {
        if (targetScheme === systemScheme) {
          localStorage.removeItem(THEME_KEY);
          applyScheme(null);
        } else {
          localStorage.setItem(THEME_KEY, targetScheme);
          applyScheme(targetScheme);
        }
      } catch {
        applyScheme(targetScheme);
      }
    });
  }

  /* 2. Responsive single-tree navigation (navbar guide) */
  const header = document.querySelector(".site-header");
  const inner = header?.querySelector(".header-inner");
  const menu = document.getElementById("site-menu");

  let lastHeaderWidth = 0;

  const measureNav = () => {
    if (!header || !inner || !menu) {
      return;
    }

    const wasOpen = menu.matches(":popover-open, .\\:popover-open");
    header.classList.add("is-measuring", "is-wide");
    menu.removeAttribute("popover");

    const fits = inner.scrollWidth <= inner.clientWidth;

    if (!fits) {
      header.classList.remove("is-wide");
      menu.setAttribute("popover", "auto");
      if (wasOpen && typeof menu.showPopover === "function") {
        try {
          menu.showPopover();
        } catch {
          // Ignore if already open or unsupported
        }
      }
    }

    lastHeaderWidth = header.clientWidth;
    requestAnimationFrame(() => {
      header.classList.remove("is-measuring");
    });
  };

  if (header && inner && menu) {
    const ro = new ResizeObserver(() => {
      const isWide = header.classList.contains("is-wide");
      const width = header.clientWidth;
      if (isWide || width > lastHeaderWidth) {
        measureNav();
      } else {
        lastHeaderWidth = width;
      }
    });

    ro.observe(header);
    ro.observe(menu);
  }

  /* 3. Multilingual i18n engine (EN / FR / AR RTL) */
  let currentLang = "en";
  let explicitQueryLang = false;
  let liveReleaseTag = null;

  const resolveInitialLang = () => {
    try {
      const q = new URLSearchParams(window.location.search).get("lang");
      if (q && SUPPORTED_LANGS.has(q)) {
        explicitQueryLang = true;
        return q;
      }
    } catch {
      // Ignore query parse error
    }

    try {
      const stored = localStorage.getItem(LANG_KEY);
      if (stored && SUPPORTED_LANGS.has(stored)) {
        return stored;
      }
    } catch {
      // Ignore storage error
    }

    const nav = (navigator.language || "en").toLowerCase();
    if (nav.startsWith("ar")) {
      return "ar";
    }
    if (nav.startsWith("fr")) {
      return "fr";
    }
    return "en";
  };

  const syncTableLabels = () => {
    document.querySelectorAll("table").forEach((table) => {
      const headers = Array.from(table.querySelectorAll("thead th")).map((th) =>
        th.textContent.trim()
      );
      table.querySelectorAll("tbody tr").forEach((row) => {
        const cells = Array.from(row.children);
        cells.forEach((cell, idx) => {
          if (cell.tagName === "TD" && headers[idx]) {
            cell.setAttribute("data-label", headers[idx]);
          }
        });
      });
    });
  };

  const syncInternalLinksLang = (lang, storageWorked) => {
    if (!explicitQueryLang && storageWorked) {
      return;
    }
    document.querySelectorAll('a[href]').forEach((link) => {
      const rawHref = link.getAttribute("href");
      if (
        !rawHref ||
        rawHref.startsWith("#") ||
        rawHref.startsWith("http://") ||
        rawHref.startsWith("https://") ||
        rawHref.startsWith("mailto:")
      ) {
        return;
      }
      if (!/\.html(?:$|[?#])/.test(rawHref)) {
        return;
      }
      try {
        const url = new URL(rawHref, window.location.href);
        url.searchParams.set("lang", lang);
        const fileName = url.pathname.split("/").pop() || "index.html";
        link.setAttribute("href", `${fileName}${url.search}${url.hash}`);
      } catch {
        // Ignore malformed relative href
      }
    });
  };

  const applyLanguage = (lang, persist) => {
    const safeLang = SUPPORTED_LANGS.has(lang) ? lang : "en";
    currentLang = safeLang;
    const dict = I18N[safeLang] || I18N.en;

    document.documentElement.lang = safeLang;
    document.documentElement.dir = safeLang === "ar" ? "rtl" : "ltr";

    let storageWorked = true;
    if (persist) {
      try {
        localStorage.setItem(LANG_KEY, safeLang);
      } catch {
        storageWorked = false;
      }
    } else {
      try {
        localStorage.getItem(LANG_KEY);
      } catch {
        storageWorked = false;
      }
    }

    document.querySelectorAll("[data-lang]").forEach((btn) => {
      const active = btn.getAttribute("data-lang") === safeLang;
      btn.setAttribute("aria-pressed", active ? "true" : "false");
    });

    document.querySelectorAll("[data-i18n]").forEach((el) => {
      const key = el.getAttribute("data-i18n");
      if (key && Object.prototype.hasOwnProperty.call(dict, key)) {
        el.textContent = dict[key];
      }
    });

    document.querySelectorAll("[data-i18n-html]").forEach((el) => {
      const key = el.getAttribute("data-i18n-html");
      if (key && Object.prototype.hasOwnProperty.call(dict, key)) {
        el.innerHTML = dict[key];
      }
    });

    document.querySelectorAll("[data-i18n-alt]").forEach((el) => {
      const key = el.getAttribute("data-i18n-alt");
      if (key && Object.prototype.hasOwnProperty.call(dict, key)) {
        el.setAttribute("alt", dict[key]);
      }
    });

    document.querySelectorAll("[data-i18n-aria]").forEach((el) => {
      const key = el.getAttribute("data-i18n-aria");
      if (key && Object.prototype.hasOwnProperty.call(dict, key)) {
        el.setAttribute("aria-label", dict[key]);
      }
    });

    document.querySelectorAll("[data-i18n-content]").forEach((el) => {
      const key = el.getAttribute("data-i18n-content");
      if (key && Object.prototype.hasOwnProperty.call(dict, key)) {
        el.setAttribute("content", dict[key]);
      }
    });

    syncTableLabels();
    syncInternalLinksLang(safeLang, storageWorked);

    const statusPill = document.getElementById("release-status-pill");
    if (liveReleaseTag && statusPill) {
      statusPill.textContent = `${dict["index.releaseBar.pillLive"]} ${liveReleaseTag}`;
    }

    // Re-measure responsive navigation immediately after language/RTL switch
    measureNav();
  };

  document.querySelectorAll("[data-lang]").forEach((btn) => {
    btn.addEventListener("click", () => {
      const chosen = btn.getAttribute("data-lang");
      if (chosen && SUPPORTED_LANGS.has(chosen)) {
        applyLanguage(chosen, true);
      }
    });
  });

  window.addEventListener("storage", (event) => {
    if (event.key === THEME_KEY) {
      applyScheme(getStoredScheme());
    } else if (event.key === LANG_KEY) {
      const next = event.newValue;
      if (next && SUPPORTED_LANGS.has(next) && next !== currentLang) {
        applyLanguage(next, false);
      }
    }
  });

  const initialLang = resolveInitialLang();
  applyLanguage(initialLang, explicitQueryLang);

  /* 4. Optional live GitHub Releases enrichment with graceful fallback */
  const formatBytes = (bytes) => {
    if (!Number.isFinite(bytes) || bytes <= 0) {
      return "";
    }
    const mb = bytes / (1024 * 1024);
    return `${mb.toFixed(1)} MB`;
  };

  const enhanceReleasesFromApi = async () => {
    if (!window.location.protocol.startsWith("http")) {
      return;
    }

    const releaseBar = document.getElementById("release-bar");
    const statusPill = document.getElementById("release-status-pill");
    if (!releaseBar && !document.querySelector("[data-asset-name]")) {
      return;
    }

    const fetchJson = async (url) => {
      const controller = new AbortController();
      const timer = setTimeout(() => controller.abort(), 5000);
      try {
        const res = await fetch(url, {
          headers: { Accept: "application/vnd.github+json" },
          signal: controller.signal
        });
        if (!res.ok) {
          return { ok: false, status: res.status, data: null };
        }
        const data = await res.json();
        return { ok: true, status: res.status, data };
      } catch {
        return { ok: false, status: 0, data: null };
      } finally {
        clearTimeout(timer);
      }
    };

    let release = null;
    const tagRes = await fetchJson(
      "https://api.github.com/repos/ridasersif/sersifBoard/releases/tags/v1.0.0"
    );

    if (tagRes.ok && tagRes.data) {
      release = tagRes.data;
    } else if (tagRes.status === 404) {
      const latestRes = await fetchJson(
        "https://api.github.com/repos/ridasersif/sersifBoard/releases/latest"
      );
      if (latestRes.ok && latestRes.data) {
        release = latestRes.data;
      } else {
        // v1.0.0 is not yet published on GitHub Releases; fall back cleanly to /releases
        document.querySelectorAll("a[data-asset-name], a[data-asset-suffix], a[data-release-page-link]").forEach((a) => {
          a.setAttribute("href", RELEASES_BASE);
        });
        return;
      }
    } else {
      return;
    }

    const assets = Array.isArray(release.assets) ? release.assets : [];
    const tagUrl = release.html_url || `${RELEASES_BASE}/tag/v1.0.0`;

    if (releaseBar && statusPill) {
      releaseBar.classList.add("is-live");
      liveReleaseTag = release.tag_name || "v1.0.0";
      const dict = I18N[currentLang] || I18N.en;
      statusPill.removeAttribute("data-i18n");
      statusPill.textContent = `${dict["index.releaseBar.pillLive"]} ${liveReleaseTag}`;
    }

    document.querySelectorAll("a[data-release-page-link]").forEach((a) => {
      a.setAttribute("href", tagUrl);
    });

    document.querySelectorAll("a[data-asset-name]").forEach((a) => {
      const exactName = a.getAttribute("data-asset-name");
      const match = assets.find((item) => item && item.name === exactName);
      if (match && match.browser_download_url) {
        a.setAttribute("href", match.browser_download_url);
        const sizeEl = document.querySelector(`[data-asset-size="${exactName}"]`);
        if (sizeEl && match.size) {
          sizeEl.textContent = formatBytes(match.size);
        }
      } else if (release.tag_name && release.tag_name !== "v1.0.0") {
        a.setAttribute("href", tagUrl);
      }
    });

    document.querySelectorAll("a[data-asset-suffix]").forEach((a) => {
      const suffix = a.getAttribute("data-asset-suffix");
      const match = assets.find(
        (item) => item && typeof item.name === "string" && item.name.endsWith(suffix)
      );
      if (match && match.browser_download_url) {
        a.setAttribute("href", match.browser_download_url);
        const sizeEl = document.querySelector(`span[data-asset-suffix="${suffix}"]`);
        if (sizeEl && match.size) {
          sizeEl.textContent = formatBytes(match.size);
        }
      } else {
        a.setAttribute("href", tagUrl);
      }
    });
  };

  enhanceReleasesFromApi();
})();
