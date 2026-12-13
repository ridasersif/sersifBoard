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
      "nav.downloads": "Downloads",
      "nav.screenshots": "Screenshots",
      "nav.gettingStarted": "Getting Started",
      "nav.building": "Architecture & License",
      "nav.releases": "Releases",
      "lang.groupAria": "Language switcher",
      "theme.toggleAria": "Toggle color theme",
      "theme.dark": "Dark theme",
      "theme.light": "Light theme",
      "footer.copyright":
        '<strong>Sersif Board V1.0.0</strong> — Copyright © 2026 <strong>Rida Sersif</strong> (Sersif Académie). All Rights Reserved.',
      "footer.license":
        'Proprietary &amp; Closed-Source software — see <code>LICENSE</code>, <code>AUTHORS</code>, and <code>copyright.txt</code>.',
      "footer.repo": "GitHub Repository",
      "footer.issues": "Report Issue",

      "index.title": "Sersif Board V1.0.0 — Interactive Whiteboard & Scientific Teaching Studio",
      "index.description":
        "Sersif Board V1.0.0 is a native C++23 and GTK3 interactive whiteboard, scientific teaching studio, and PDF annotation suite created by Rida Sersif (Sersif Académie, 2026).",
      "index.hero.badge": "Version V1.0.0 · Windows · macOS · Linux",
      "index.hero.heading": "Interactive Whiteboard & Scientific Teaching Studio",
      "index.hero.lead":
        'Engineered natively in <span class="ltr-isolate"><strong>C++23</strong></span> and <span class="ltr-isolate"><strong>GTK3</strong></span> for Windows, macOS, and Linux, <strong>Sersif Board</strong> delivers zero-lag stylus ink, a split PDF dock with animated crop transfer, native <code>.srb</code> boards, and six live studio themes crafted for live lectures.',
      "index.hero.ctaDownload": "Download V1.0.0",
      "index.hero.ctaReleases": "GitHub Releases (v1.0.0)",
      "index.hero.ctaGuide": "Getting Started Guide",
      "index.hero.credit":
        "Created by <strong>Rida Sersif</strong> · Sersif Académie · 2026",
      "index.hero.imgAlt":
        "Real screenshot of Sersif Board V1.0.0 in Éclipse Dark Pro showing the emoji toolbar, Explorer sidebar, and a physics damped oscillator lesson",
      "index.hero.imgCaption":
        "Sersif Board V1.0.0 in Éclipse Dark Pro — scientific graph board, emoji studio toolbar, Explorer project sidebar, and instant autosave.",
      "index.stats.ariaLabel": "Key technical highlights",
      "index.stats.ink": "Zero-Lag Ink Hot Path",
      "index.stats.binary": "Stripped Native C++23 Binary",
      "index.stats.themes": "Live Studio Color Themes",
      "index.stats.i18n": "AR (RTL) · FR · EN · ES UI",
      "index.downloads.detectedOs": "Recommended for your device",
      "lightbox.openAria": "Inspect full-size screenshot",
      "lightbox.clickZoom": "Click to zoom",
      "lightbox.prev": "Previous",
      "lightbox.next": "Next",
      "lightbox.close": "Close",

      "creator.avatarAlt": "Circular portrait of Rida Sersif, creator of Sersif Board",
      "creator.rolePill": "Creator & Lead Architect",
      "creator.licensePill": "Closed Source · All Rights Reserved",
      "creator.name": "Rida Sersif",
      "creator.org": "Sersif Académie · 2026",
      "build.creatorOrg": "Rida Sersif · Sersif Académie · 2026",
      "creator.bio":
        '<strong>Sersif Board V1.0.0</strong> is designed and stewarded by <strong>Rida Sersif</strong> under <strong>Sersif Académie</strong> to give educators, researchers, and students a razor-sharp native <span class="ltr-isolate">C++23</span> whiteboard studio—combining zero-latency handwriting, split textbook PDF workflows, and first-class Arabic (RTL), French, English, and Spanish classroom ergonomics.',
      "creator.ctaDownload": "Get V1.0.0",
      "creator.ctaLicense": "Authorship & License",

      "index.highlights.eyebrow": "Release V1.0.0",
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

      "index.downloads.eyebrow": "Native Distribution",
      "index.downloads.heading": "Cross-Platform V1.0.0 Downloads",
      "index.downloads.intro":
        'Automated GitHub Actions workflows build and publish native packages on <a href="https://github.com/ridasersif/sersifBoard/releases/tag/v1.0.0" data-release-page-link>GitHub Releases</a> for Windows, Linux, and macOS.',
      "index.downloads.winTitle": "Windows (x64 & ARM64)",
      "index.downloads.winDesc":
        'Choose the modern high-DPI <strong>NSIS Installer</strong> with <code>.srb</code> &amp; <code>.srbt</code> file associations or the zero-install <strong>Portable ZIP</strong> with bundled GTK3 runtime.',
      "index.downloads.winX64Setup": "Windows x64 — NSIS Setup",
      "index.downloads.winX64Portable": "Windows x64 — Portable ZIP",
      "index.downloads.winArmSetup": "Windows ARM64 — NSIS Setup",
      "index.downloads.winArmPortable": "Windows ARM64 — Portable ZIP",
      "index.downloads.winGuide": "Windows installation steps",
      "index.downloads.linuxTitle": "Linux (x86_64 & ARM64)",
      "index.downloads.linuxDesc":
        'Universal <strong>AppImage</strong> bundles alongside native Debian/Ubuntu <code>.deb</code> and Fedora <code>.rpm</code> packages with full desktop MIME integration.',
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

      "index.features.eyebrow": "Core Engineering",
      "index.features.heading": "Studio Capabilities",
      "index.features.intro":
        "Designed for teachers, researchers, and students who need instant handwriting, mathematical tools, and seamless PDF workflows without sluggish web wrappers.",
      "index.features.f1Title": "Native <code>.srb</code> Document Format",
      "index.features.f1Body":
        'Compact gzipped XML format (<code>&lt;sersifboard&gt;</code>, MIME <code>application/x-srb</code>) with companion <code>.srb.bg.pdf</code> backgrounds, standalone <code>.srbt</code> templates, and smart autosave.',
      "index.features.f2Title": "Zero-Lag Ink & Memory Budgets",
      "index.features.f2Body":
        'Optimized <span class="ltr-isolate">C++23</span> / Cairo hot path (&lt;0.04 ms per stylus event), smart stroke smoothing, byte-bounded LRU PDF caching, and zero main-thread stalls while writing.',
      "index.features.f3Title": "Split PDF Dock & Animated Crop Transfer",
      "index.features.f3Body":
        "Dock reference PDFs side-by-side next to your board, crop any exercise or diagram region, and send it smoothly onto the active canvas with a fluid 60 fps transfer animation.",
      "index.features.f4Title": "Smart Shapes, LaTeX & Lua Plugins",
      "index.features.f4Body":
        "Automatic stroke recognizer, geometric shapes and coordinate axes, built-in LaTeX formula editor, multi-layer canvas, Explorer project tabs, and extensible Lua scripting.",
      "index.features.f5Title": "Automatic Update Checks",
      "index.features.f5Body":
        "Optional startup background checks and on-demand manual checks via <strong>Help → Check for Updates...</strong> notify you with a direct link whenever a new GitHub Release is published.",
      "index.features.f6Title": "Emoji Studio Icons & 100% Localization",
      "index.features.f6Body":
        'Crisp full-color emoji-style studio icons alongside complete 100% UI translations in <strong>العربية</strong> (<code>ar</code> RTL), <strong>Français</strong> (<code>fr</code>), <strong>English</strong> (<code>en</code>/<code>en_GB</code>), and <strong>Español</strong> (<code>es</code>).',

      "themes.eclipse": "Éclipse Dark Pro",
      "themes.light": "Clair Pro",
      "themes.ocean": "Océan Blue",
      "themes.forest": "Forêt Green",
      "themes.sand": "Sable Warm",
      "themes.lavender": "Lavande Purple",

      "index.themeShowcase.eyebrow": "Live Studio Appearance",
      "index.themeShowcase.heading": "Interactive 6-Theme Studio Preview",
      "index.themeShowcase.intro":
        "Click any theme below to inspect real screenshots of Sersif Board V1.0.0 styled across headerbars, toolbars, sidebars, and the drawing canvas.",
      "index.themeShowcase.tablistAria": "Sersif Board studio themes",
      "index.themeShowcase.altEclipse": "Sersif Board V1.0.0 in Éclipse Dark Pro with scientific graph board",
      "index.themeShowcase.capEclipse":
        "Éclipse Dark Pro + Scientific Graph Board — Damped harmonic oscillator physics lesson with Explorer sidebar and emoji studio toolbar.",
      "index.themeShowcase.altLight": "Sersif Board V1.0.0 in Clair Pro with isometric 3D geometry grid",
      "index.themeShowcase.capLight":
        "Clair Pro + Isometric 3D Grid — Crisp 3D cube geometry, space diagonal vectors, and daylight high-contrast studio chrome.",
      "index.themeShowcase.altOcean": "Sersif Board V1.0.0 in Océan Blue with ruled notebook paper and French UI",
      "index.themeShowcase.capOcean":
        "Océan Blue + Ruled Notebook Paper — Integral calculus lesson shown with the complete 100% French studio interface.",
      "index.themeShowcase.altForest": "Sersif Board V1.0.0 in Forêt Green with classic dark blackboard",
      "index.themeShowcase.capForest":
        "Forêt Green + Classic Green Blackboard — Organic chemistry benzene synthesis drawn with bright chalk colors on a matte slate board.",
      "index.themeShowcase.altSand": "Sersif Board V1.0.0 in Sable Warm with dotted paper mind-map",
      "index.themeShowcase.capSand":
        "Sable Warm + Dotted Bullet Paper — Warm eye-comfort cream paper ideal for mind-maps, study notes, and long reading sessions.",
      "index.themeShowcase.altLavender": "Sersif Board V1.0.0 in Lavande Purple with midnight dark board trigonometry",
      "index.themeShowcase.capLavender":
        "Lavande Purple + Midnight Dotted Board — Trigonometry unit circle with neon vector projections on a dark dotted canvas.",

      "index.gallery.eyebrow": "Real Classroom Previews",
      "index.gallery.heading": "Real Interface & Feature Screenshots",
      "index.gallery.intro":
        "Every preview below is captured directly from Sersif Board V1.0.0. Click any screenshot to open the full-resolution viewer.",
      "index.gallery.g1Alt": "Real screenshot of Sersif Board Split PDF Dock cropping a physics PDF slide directly onto the annotated whiteboard",
      "index.gallery.g1Cap": "Split PDF Dock & Animated Crop Transfer — dock textbooks side-by-side and crop exercises directly onto the board.",
      "index.gallery.g2Alt": "Real screenshot of Sersif Board V1.0.0 running with 100% Arabic RTL interface and dark chalkboard physics lesson",
      "index.gallery.g2Cap": "100% Native Arabic RTL Interface — complete right-to-left studio layout with dark scientific chalkboard.",
      "index.gallery.g3Alt": "Real screenshot of Sersif Board V1.0.0 Paired Pages mode showing ruled paper, green blackboard, isometric 3D grid, and dotted paper side by side",
      "index.gallery.g3Cap": "Paired Multi-Page View & All Board Styles — display ruled, dark chalkboard, isometric 3D, and dotted boards side by side.",
      "index.gallery.g4Alt": "Real screenshot of Sersif Board V1.0.0 with 3D isometric grid in Clair Pro light mode",
      "index.gallery.g4Cap": "3D Isometric Grid & Clair Pro Light — crisp vector zoom and geometric shapes for math and engineering lectures.",
      "index.gallery.g5Alt": "Real screenshot of Sersif Board V1.0.0 with ruled notebook paper and 100% French UI in Océan Blue",
      "index.gallery.g5Cap": "Ruled Notebook Paper & 100% French UI — calculus annotations with vector highlighter and Océan Blue styling.",
      "index.gallery.g6Alt": "Real screenshot of Sersif Board V1.0.0 classic dark green blackboard chemistry synthesis in Forêt Green",
      "index.gallery.g6Cap": "Classic Dark Green Blackboard — high-contrast chalk drawing for chemistry, physics, and live projection.",

      "guide.title": "Getting Started & Installation Guide | Sersif Board V1.0.0",
      "guide.description":
        "Step-by-step installation of Sersif Board V1.0.0 on Windows, Linux, and macOS, automatic update configuration, .srb/.srbt format details, and studio shortcuts.",
      "guide.badge": "User Documentation · V1.0.0",
      "guide.heading": "Getting Started with Sersif Board",
      "guide.lead":
        'Install Sersif Board <code class="ltr-isolate">V1.0.0</code> step by step on Windows, Linux, or macOS, configure automatic updates, and master the <code class="ltr-isolate">.srb</code> / <code class="ltr-isolate">.srbt</code> workspace workflow.',
      "guide.s1Heading": "1. Step-by-Step Installation by Platform",
      "guide.winTitle": "Windows (NSIS Installer & Portable ZIP)",
      "guide.winOptA": "Option A — NSIS Setup Installer (Recommended)",
      "guide.winA1":
        'Download <code>sersif-board-1.0.0-windows-setup-AMD64.exe</code> (or <code>ARM64.exe</code>) from <a href="https://github.com/ridasersif/sersifBoard/releases/tag/v1.0.0" data-release-page-link>GitHub Releases</a>.',
      "guide.winA2":
        "Double-click the installer and pick your wizard language (<strong>English</strong>, <strong>Français</strong>, or <strong>العربية</strong>).",
      "guide.winA3":
        'Choose per-user or all-users install mode, keep <code>.srb</code> / <code>.srbt</code> file associations selected, and finish the setup.',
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
        "On first launch, if macOS Gatekeeper warns about an unsigned build, open <strong>System Settings → Privacy &amp; Security → Open Anyway</strong>, or run:",

      "guide.s2Heading": "2. Automatic & Manual Update Checking",
      "guide.s2Intro":
        'Sersif Board queries the GitHub Releases endpoint for <code>ridasersif/sersifBoard</code> over HTTPS without blocking the drawing canvas:',
      "guide.s2Li1":
        "<strong>Startup check:</strong> Enabled by default. When a newer stable release is found, a non-intrusive banner appears at the top of the workspace with an <strong>Open Releases Page</strong> button.",
      "guide.s2Li2":
        "<strong>Manual check:</strong> Choose <strong>Help → Check for Updates...</strong> from the menu bar, or open <strong>Settings</strong> and click <strong>Check for Updates Now</strong>.",
      "guide.s2Li3":
        "<strong>Privacy &amp; control:</strong> Uncheck <em>Automatically check for updates on startup</em> in Settings at any time to disable background startup checks.",

      "guide.s3Heading": "3. Native <code>.srb</code> Document & Template Format",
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
      "guide.srbR4Role": "Standalone page template",
      "guide.srbR4Note":
        'Reusable board background and layout template (<code>application/x-srbt</code>) for creating new boards.',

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

      "build.title": "Architecture, Building & Licensing | Sersif Board V1.0.0",
      "build.description":
        "Review Sersif Board V1.0.0 C++23 & GTK3 technical architecture, CMake/Ninja build workflow, GoogleTest suites, and Rida Sersif (Sersif Académie, 2026) Closed Source licensing.",
      "build.badge": "Technical Architecture & Governance · V1.0.0",
      "build.heading": "C++23 Architecture, Build & Licensing",
      "build.lead":
        'Sersif Board <code class="ltr-isolate">V1.0.0</code> is engineered in strict <span class="ltr-isolate"><strong>C++23</strong></span> using GTK3, Cairo, Poppler, QPDF, Lua, PortAudio, and CMake + Ninja.',
      "build.s1Heading": "1. Build & Install Locally",
      "build.s1Intro":
        'Configure, build, and install into a local directory inside <code>build/</code> so studio themes, icons, and <code>.mo</code> translation catalogs resolve properly:',
      "build.s1Cap": "Standard CMake and Ninja Release build commands (C++23):",
      "build.s2Heading": "2. Running Unit & Integration Tests",
      "build.s2Intro":
        'Enable GoogleTest with <code>-DENABLE_GTEST=ON</code> to compile and run the unit and GTK integration test suites (including offline update-check, <code>.srb</code> serialization, translation validity, and binary size budget checks):',
      "build.s2Cap": "Building and executing CTest:",
      "build.s3Heading": "3. Platform Toolchains & Dependencies",
      "build.winTitle": "Windows (MSYS2 UCRT64 & NSIS)",
      "build.winBody":
        'Use the <strong>MSYS2 UCRT64</strong> shell with <code>mingw-w64-ucrt-x86_64-*</code> GTK3, Poppler, QPDF, Lua, Ninja, and NSIS packages, then run <code>./windows-setup/package.sh</code> to produce the high-DPI installer. See <code>readme/WindowsBuild.md</code>.',
      "build.linuxTitle": "Linux Distributions",
      "build.linuxBody":
        'Install GTK3, Poppler-GLib, LibQPDF, LibZip, GtkSourceView 4, LibCurl, PortAudio, and Gettext via your distribution package manager. See <code>readme/LinuxBuild.md</code>.',
      "build.macTitle": "macOS",
      "build.macBody":
        'Build with Homebrew or JHBuild dependencies and package <code>SersifBoard.app</code> into a distributable <code>.dmg</code>. See <code>readme/MacBuild.md</code>.',
      "build.s4Heading": "4. Authorship, Stewardship & Closed Source License",
      "build.s4P1":
        '<strong>Sersif Board V1.0.0</strong> is proprietary, closed-source software — Copyright © 2026 <strong>Rida Sersif</strong> (<strong>Sersif Académie</strong>), All Rights Reserved.',
      "build.s4P2":
        'Full proprietary license, redistribution terms, and support policy are documented in <code>LICENSE</code>, <code>AUTHORS</code>, <code>copyright.txt</code>, and <code>debian/copyright</code>. For official releases and issue reporting, use the <a href="https://github.com/ridasersif/sersifBoard/issues">Sersif Board Issue Tracker</a>.'
    },

    fr: {
      "common.skip": "Aller au contenu principal",
      "nav.ariaLabel": "Navigation principale",
      "nav.menu": "Menu",
      "nav.overview": "Présentation",
      "nav.downloads": "Téléchargements",
      "nav.screenshots": "Captures d’écran",
      "nav.gettingStarted": "Démarrer",
      "nav.building": "Architecture et licence",
      "nav.releases": "Versions",
      "lang.groupAria": "Sélecteur de langue",
      "theme.toggleAria": "Changer le thème de couleur",
      "theme.dark": "Thème sombre",
      "theme.light": "Thème clair",
      "footer.copyright":
        '<strong>Sersif Board V1.0.0</strong> — Copyright © 2026 <strong>Rida Sersif</strong> (Sersif Académie). Tous droits réservés.',
      "footer.license":
        'Logiciel propriétaire à code source fermé — consultez <code>LICENSE</code>, <code>AUTHORS</code> et <code>copyright.txt</code>.',
      "footer.repo": "Dépôt GitHub",
      "footer.issues": "Signaler un problème",

      "index.title": "Sersif Board V1.0.0 — Tableau blanc interactif et studio d’enseignement scientifique",
      "index.description":
        "Sersif Board V1.0.0 est un tableau blanc interactif natif en C++23 et GTK3, un studio d’enseignement scientifique et une suite d’annotation PDF créés par Rida Sersif (Sersif Académie, 2026).",
      "index.hero.badge": "Version V1.0.0 · Windows · macOS · Linux",
      "index.hero.heading": "Tableau blanc interactif et studio d’enseignement scientifique",
      "index.hero.lead":
        'Conçu nativement en <span class="ltr-isolate"><strong>C++23</strong></span> et <span class="ltr-isolate"><strong>GTK3</strong></span> pour Windows, macOS et Linux, <strong>Sersif Board</strong> offre une encre de stylet sans latence, un volet PDF partagé avec recadrage animé, des tableaux natifs <code>.srb</code> et six thèmes de studio en direct.',
      "index.hero.ctaDownload": "Télécharger V1.0.0",
      "index.hero.ctaReleases": "GitHub Releases (v1.0.0)",
      "index.hero.ctaGuide": "Guide d’installation",
      "index.hero.credit":
        "Créé par <strong>Rida Sersif</strong> · Sersif Académie · 2026",
      "index.hero.imgAlt":
        "Capture réelle de Sersif Board V1.0.0 en thème Éclipse Dark Pro montrant la barre d’outils emoji, l’Explorateur et un cours sur l’oscillateur harmonique",
      "index.hero.imgCaption":
        "Sersif Board V1.0.0 en thème Éclipse Dark Pro — papier millimétré scientifique, barre d’outils studio, explorateur de projets et sauvegarde automatique.",
      "index.stats.ariaLabel": "Points forts techniques",
      "index.stats.ink": "Latence d’encre ultra-faible",
      "index.stats.binary": "Binaire natif C++23 allégé",
      "index.stats.themes": "Thèmes de studio en direct",
      "index.stats.i18n": "Interface AR (RTL) · FR · EN · ES",
      "index.downloads.detectedOs": "Recommandé pour votre système",
      "lightbox.openAria": "Afficher la capture en plein écran",
      "lightbox.clickZoom": "Cliquer pour agrandir",
      "lightbox.prev": "Précédent",
      "lightbox.next": "Suivant",
      "lightbox.close": "Fermer",

      "creator.avatarAlt": "Portrait circulaire de Rida Sersif, créateur de Sersif Board",
      "creator.rolePill": "Créateur et architecte principal",
      "creator.licensePill": "Code source fermé · Tous droits réservés",
      "creator.name": "Rida Sersif",
      "creator.org": "Sersif Académie · 2026",
      "build.creatorOrg": "Rida Sersif · Sersif Académie · 2026",
      "creator.bio":
        '<strong>Sersif Board V1.0.0</strong> est conçu et dirigé par <strong>Rida Sersif</strong> au sein de <strong>Sersif Académie</strong> pour offrir aux enseignants, chercheurs et étudiants un studio de tableau blanc natif en <span class="ltr-isolate">C++23</span> — alliant écriture sans latence, flux PDF partagé et ergonomie native en arabe (RTL), français, anglais et espagnol.',
      "creator.ctaDownload": "Obtenir V1.0.0",
      "creator.ctaLicense": "Paternité et licence",

      "index.highlights.eyebrow": "Version V1.0.0",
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

      "index.downloads.eyebrow": "Distribution native",
      "index.downloads.heading": "Téléchargements multiplateformes V1.0.0",
      "index.downloads.intro":
        'Les workflows GitHub Actions compilent et publient automatiquement les paquets natifs sur <a href="https://github.com/ridasersif/sersifBoard/releases/tag/v1.0.0" data-release-page-link>GitHub Releases</a> pour Windows, Linux et macOS.',
      "index.downloads.winTitle": "Windows (x64 et ARM64)",
      "index.downloads.winDesc":
        'Choisissez l’<strong>installateur NSIS</strong> haute résolution avec association des fichiers <code>.srb</code> et <code>.srbt</code> ou l’archive <strong>Portable ZIP</strong> prête à l’emploi avec GTK3 intégré.',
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

      "index.features.eyebrow": "Ingénierie de base",
      "index.features.heading": "Capacités du studio",
      "index.features.intro":
        "Conçu pour les enseignants, chercheurs et étudiants qui exigent une écriture fluide, des instruments scientifiques et un flux PDF rapide sans surcouche web lente.",
      "index.features.f1Title": "Format natif <code>.srb</code>",
      "index.features.f1Body":
        'Format XML compressé (<code>&lt;sersifboard&gt;</code>, MIME <code>application/x-srb</code>) avec arrière-plans <code>.srb.bg.pdf</code>, modèles <code>.srbt</code> et sauvegarde automatique.',
      "index.features.f2Title": "Encre sans latence et gestion mémoire",
      "index.features.f2Body":
        'Chemin critique <span class="ltr-isolate">C++23</span> / Cairo optimisé (&lt;0,04 ms par événement de stylet), lissage intelligent du trait, cache PDF LRU borné en mémoire et aucun blocage pendant l’écriture.',
      "index.features.f3Title": "Volet PDF partagé et recadrage animé",
      "index.features.f3Body":
        "Affichez un PDF de référence côte à côte avec votre tableau, recadrez un exercice ou un schéma et transférez-le avec une animation fluide à 60 ips sur le canevas.",
      "index.features.f4Title": "Formes intelligentes, LaTeX et greffons Lua",
      "index.features.f4Body":
        "Reconnaissance automatique de formes, repères et géométrie vectorielle, éditeur de formules LaTeX intégré, gestion multi-calques, onglets projets et scripts Lua.",
      "index.features.f5Title": "Vérification automatique des mises à jour",
      "index.features.f5Body":
        "Contrôle discret au démarrage et vérification manuelle via <strong>Aide → Rechercher des mises à jour...</strong> avec lien direct vers chaque nouvelle version GitHub.",
      "index.features.f6Title": "Icônes studio nettes et traduction à 100 %",
      "index.features.f6Body":
        'Icônes de style emoji haute lisibilité et traduction complète à 100 % en <strong>arabe</strong> (<code>ar</code> RTL), <strong>français</strong> (<code>fr</code>), <strong>anglais</strong> (<code>en</code>/<code>en_GB</code>) et <strong>espagnol</strong> (<code>es</code>).',

      "themes.eclipse": "Éclipse Dark Pro",
      "themes.light": "Clair Pro",
      "themes.ocean": "Océan Blue",
      "themes.forest": "Forêt Green",
      "themes.sand": "Sable Warm",
      "themes.lavender": "Lavande Purple",

      "index.themeShowcase.eyebrow": "Apparence du studio en direct",
      "index.themeShowcase.heading": "Aperçu interactif des 6 thèmes de studio",
      "index.themeShowcase.intro":
        "Cliquez sur n’importe quel thème ci-dessous pour découvrir de vraies captures de Sersif Board V1.0.0 avec différents types de tableaux et styles de papier.",
      "index.themeShowcase.tablistAria": "Thèmes du studio Sersif Board",
      "index.themeShowcase.altEclipse": "Sersif Board V1.0.0 en thème Éclipse Dark Pro avec papier quadrillé",
      "index.themeShowcase.capEclipse":
        "Éclipse Dark Pro + Papier Quadrillé — Cours sur l’oscillateur harmonique amorti avec explorateur de projets et barre d’outils emoji.",
      "index.themeShowcase.altLight": "Sersif Board V1.0.0 en thème Clair Pro avec grille isométrique 3D",
      "index.themeShowcase.capLight":
        "Clair Pro + Grille Isométrique 3D — Cube 3D vectoriel, vecteurs et thème clair haute précision pour amphithéâtres lumineux.",
      "index.themeShowcase.altOcean": "Sersif Board V1.0.0 en thème Océan Blue avec papier ligné et interface française",
      "index.themeShowcase.capOcean":
        "Océan Blue + Papier Ligné à Marge — Cours de calcul intégral affiché avec l’interface 100 % française.",
      "index.themeShowcase.altForest": "Sersif Board V1.0.0 en thème Forêt Green avec tableau noir classique",
      "index.themeShowcase.capForest":
        "Forêt Green + Tableau Noir Classique — Synthèse de chimie organique dessinée à la craie colorée sur fond ardoise vert foncé.",
      "index.themeShowcase.altSand": "Sersif Board V1.0.0 en thème Sable Warm avec papier pointillé",
      "index.themeShowcase.capSand":
        "Sable Warm + Papier Pointillé — Papier crème anti-fatigue idéal pour les cartes mentales et la prise de notes prolongée.",
      "index.themeShowcase.altLavender": "Sersif Board V1.0.0 en thème Lavande Purple avec tableau sombre trigonométrie",
      "index.themeShowcase.capLavender":
        "Lavande Purple + Tableau Sombre Pointillé — Cercle trigonométrique et projections vectorielles lumineuses.",

      "index.gallery.eyebrow": "Aperçus en situation réelle",
      "index.gallery.heading": "Captures réelles de l’interface et des fonctionnalités",
      "index.gallery.intro":
        "Chaque image ci-dessous est une capture authentique de Sersif Board V1.0.0. Cliquez sur une capture pour l’ouvrir en haute résolution.",
      "index.gallery.g1Alt": "Capture réelle du volet PDF partagé transférant un extrait de cours sur le tableau blanc",
      "index.gallery.g1Cap": "Volet PDF partagé et recadrage animé — gardez vos cours PDF côte à côte et recadrez les exercices sur le tableau.",
      "index.gallery.g2Alt": "Capture réelle de Sersif Board V1.0.0 en interface arabe RTL 100 % sur tableau noir",
      "index.gallery.g2Cap": "Interface Arabe RTL 100 % native — disposition complète de droite à gauche sur tableau noir scientifique.",
      "index.gallery.g3Alt": "Capture réelle du mode pages couplées affichant 4 types de tableaux différents côte à côte",
      "index.gallery.g3Cap": "Vue multi-pages couplées et tous les styles de tableaux — papier ligné, tableau noir, grille isométrique 3D et papier pointillé réunis.",
      "index.gallery.g4Alt": "Capture réelle de la grille isométrique 3D en mode Clair Pro",
      "index.gallery.g4Cap": "Grille isométrique 3D et thème Clair Pro — zoom vectoriel net et géométrie spatiale pour les cours de sciences.",
      "index.gallery.g5Alt": "Capture réelle sur papier ligné avec l’interface française complète en thème Océan Blue",
      "index.gallery.g5Cap": "Papier ligné et interface française 100 % — annotations d’analyse avec surligneur vectoriel en thème Océan Blue.",
      "index.gallery.g6Alt": "Capture réelle sur tableau noir vert classique avec synthèse de chimie organique",
      "index.gallery.g6Cap": "Tableau noir classique — dessin haute lisibilité à la craie pour la chimie, la physique et la vidéoprojection.",

      "guide.title": "Démarrer et guide d’installation | Sersif Board V1.0.0",
      "guide.description":
        "Installation pas à pas de Sersif Board V1.0.0 sur Windows, Linux et macOS, mises à jour automatiques, format .srb/.srbt et raccourcis clavier.",
      "guide.badge": "Documentation utilisateur · V1.0.0",
      "guide.heading": "Démarrer avec Sersif Board",
      "guide.lead":
        'Installez Sersif Board <code class="ltr-isolate">V1.0.0</code> étape par étape sur Windows, Linux ou macOS, configurez les mises à jour et maîtrisez le flux <code class="ltr-isolate">.srb</code> / <code class="ltr-isolate">.srbt</code>.',
      "guide.s1Heading": "1. Installation pas à pas par plateforme",
      "guide.winTitle": "Windows (Installateur NSIS et ZIP Portable)",
      "guide.winOptA": "Option A — Installateur NSIS (recommandé)",
      "guide.winA1":
        'Téléchargez <code>sersif-board-1.0.0-windows-setup-AMD64.exe</code> (ou <code>ARM64.exe</code>) depuis <a href="https://github.com/ridasersif/sersifBoard/releases/tag/v1.0.0" data-release-page-link>GitHub Releases</a>.',
      "guide.winA2":
        "Double-cliquez sur l’installateur et choisissez la langue de l’assistant (<strong>English</strong>, <strong>Français</strong> ou <strong>العربية</strong>).",
      "guide.winA3":
        'Choisissez l’installation utilisateur ou système, conservez les associations <code>.srb</code> / <code>.srbt</code> cochées et terminez l’assistant.',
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

      "guide.s3Heading": "3. Format natif <code>.srb</code> et modèles <code>.srbt</code>",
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
      "guide.srbR4Role": "Modèle de page autonome",
      "guide.srbR4Note":
        'Modèle réutilisable d’arrière-plan et de mise en page (<code>application/x-srbt</code>) pour créer de nouveaux tableaux.',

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

      "build.title": "Architecture, compilation et licence | Sersif Board V1.0.0",
      "build.description":
        "Architecture technique C++23 et GTK3 de Sersif Board V1.0.0, compilation CMake/Ninja, suites GoogleTest et licence propriétaire Rida Sersif (Sersif Académie, 2026).",
      "build.badge": "Architecture technique et gouvernance · V1.0.0",
      "build.heading": "Architecture C++23, compilation et licence",
      "build.lead":
        'Sersif Board <code class="ltr-isolate">V1.0.0</code> est développé en <span class="ltr-isolate"><strong>C++23</strong></span> strict avec GTK3, Cairo, Poppler, QPDF, Lua, PortAudio et CMake + Ninja.',
      "build.s1Heading": "1. Compiler et installer localement",
      "build.s1Intro":
        'Configurez, compilez et installez dans un répertoire local <code>build/</code> afin que les thèmes, icônes et catalogues de traduction <code>.mo</code> soient chargés correctement :',
      "build.s1Cap": "Commandes standard CMake et Ninja en mode Release (C++23) :",
      "build.s2Heading": "2. Exécuter les tests unitaires et d’intégration",
      "build.s2Intro":
        'Activez GoogleTest avec <code>-DENABLE_GTEST=ON</code> pour compiler et lancer la suite de tests (vérification de mise à jour hors ligne, sérialisation <code>.srb</code>, validité des traductions et budget de taille binaire) :',
      "build.s2Cap": "Compilation et exécution de CTest :",
      "build.s3Heading": "3. Chaînes de compilation et dépendances",
      "build.winTitle": "Windows (MSYS2 UCRT64 et NSIS)",
      "build.winBody":
        'Utilisez le terminal <strong>MSYS2 UCRT64</strong> avec les paquets <code>mingw-w64-ucrt-x86_64-*</code> (GTK3, Poppler, QPDF, Lua, Ninja et NSIS), puis lancez <code>./windows-setup/package.sh</code> pour générer l’installateur haute résolution. Voir <code>readme/WindowsBuild.md</code>.',
      "build.linuxTitle": "Distributions Linux",
      "build.linuxBody":
        'Installez GTK3, Poppler-GLib, LibQPDF, LibZip, GtkSourceView 4, LibCurl, PortAudio et Gettext via votre gestionnaire de paquets. Voir <code>readme/LinuxBuild.md</code>.',
      "build.macTitle": "macOS",
      "build.macBody":
        'Compilez avec Homebrew ou JHBuild et empaquetez <code>SersifBoard.app</code> dans une image disque <code>.dmg</code>. Voir <code>readme/MacBuild.md</code>.',
      "build.s4Heading": "4. Paternité, gouvernance et licence propriétaire",
      "build.s4P1":
        '<strong>Sersif Board V1.0.0</strong> est un logiciel propriétaire à code source fermé — Copyright © 2026 <strong>Rida Sersif</strong> (<strong>Sersif Académie</strong>), Tous droits réservés.',
      "build.s4P2":
        'Les conditions complètes de licence propriétaire, de redistribution et de support sont documentées dans <code>LICENSE</code>, <code>AUTHORS</code>, <code>copyright.txt</code> et <code>debian/copyright</code>. Pour les versions officielles et le suivi des anomalies, utilisez le <a href="https://github.com/ridasersif/sersifBoard/issues">système de tickets Sersif Board</a>.'
    },

    ar: {
      "common.skip": "التخطي إلى المحتوى الرئيسي",
      "nav.ariaLabel": "التنقل الرئيسي",
      "nav.menu": "القائمة",
      "nav.overview": "نظرة عامة",
      "nav.downloads": "التحميل",
      "nav.screenshots": "لقطات حقيقية",
      "nav.gettingStarted": "دليل البدء والتثبيت",
      "nav.building": "البنية والترخيص",
      "nav.releases": "الإصدارات",
      "lang.groupAria": "مبدّل اللغة",
      "theme.toggleAria": "تبديل سمة الألوان",
      "theme.dark": "الوضع الداكن",
      "theme.light": "الوضع الفاتح",
      "footer.copyright":
        '<strong>Sersif Board V1.0.0</strong> — جميع الحقوق محفوظة © 2026 <strong>رضى سرسيف (Rida Sersif)</strong> — أكاديمية سرسيف (Sersif Académie).',
      "footer.license":
        'برنامج احتكاري مغلق المصدر — راجع ملفات <code>LICENSE</code> و<code>AUTHORS</code> و<code>copyright.txt</code>.',
      "footer.repo": "مستودع GitHub",
      "footer.issues": "الإبلاغ عن مشكلة",

      "index.title": "Sersif Board V1.0.0 — السبورة التفاعلية واستوديو التدريس العلمي",
      "index.description":
        "Sersif Board V1.0.0 سبورة تفاعلية سريعة مبنية بلغة C++23 ومكتبة GTK3، واستوديو متكامل للتدريس العلمي والتعليق على ملفات PDF من تطوير رضى سرسيف (أكاديمية سرسيف، 2026).",
      "index.hero.badge": "الإصدار V1.0.0 · ويندوز · ماك · لينكس",
      "index.hero.heading": "السبورة التفاعلية واستوديو التدريس العلمي",
      "index.hero.lead":
        'طُوّر برنامج <strong>Sersif Board</strong> أصيلاً بلغة <span class="ltr-isolate"><strong>C++23</strong></span> ومكتبة <span class="ltr-isolate"><strong>GTK3</strong></span> لأنظمة ويندوز وماك ولينكس، ليقدّم حبراً رقمياً بلا تأخير، ولوحة PDF جانبية مع اقتصاص متحرك، وصيغة <code>.srb</code> الأصلية، وست سمات استوديو حيّة للشرح المباشر.',
      "index.hero.ctaDownload": "تحميل V1.0.0",
      "index.hero.ctaReleases": "إصدارات GitHub (v1.0.0)",
      "index.hero.ctaGuide": "دليل البدء والتثبيت",
      "index.hero.credit":
        "من ابتكار وتطوير <strong>رضى سرسيف (Rida Sersif)</strong> · أكاديمية سرسيف · 2026",
      "index.hero.imgAlt":
        "لقطة حقيقية لبرنامج Sersif Board V1.0.0 بسمة إكليبس الداكنة وتظهر فيها أدوات الرسم والمستكشف ودرس فيزياء",
      "index.hero.imgCaption":
        "Sersif Board V1.0.0 بسمة Éclipse Dark Pro — سبورة مربعات علمية، شريط أدوات استوديو، مستكشف المشاريع، وحفظ تلقائي فوري.",
      "index.stats.ariaLabel": "أبرز المؤشرات التقنية",
      "index.stats.ink": "استجابة فورية للقلم دون تقطّع",
      "index.stats.binary": "ملف تنفيذي خفيف بـ C++23",
      "index.stats.themes": "سمات استوديو حيّة ومباشرة",
      "index.stats.i18n": "واجهة عربية (RTL) وفرنسية وإنجليزية وإسبانية",
      "index.downloads.detectedOs": "موصى به لجهازك الحالي",
      "lightbox.openAria": "عرض الصورة بالحجم الكامل",
      "lightbox.clickZoom": "اضغط للتكبير",
      "lightbox.prev": "السابق",
      "lightbox.next": "التالي",
      "lightbox.close": "إغلاق",

      "creator.avatarAlt": "الصورة الدائرية لرضى سرسيف (Rida Sersif) مبتكر برنامج Sersif Board",
      "creator.rolePill": "المبتكر والمصمم المعماري الرئيسي",
      "creator.licensePill": "مغلق المصدر · جميع الحقوق محفوظة",
      "creator.name": "رضى سرسيف (Rida Sersif)",
      "creator.org": "أكاديمية سرسيف (Sersif Académie) · 2026",
      "build.creatorOrg": "رضى سرسيف (Rida Sersif) · أكاديمية سرسيف (Sersif Académie) · 2026",
      "creator.bio":
        'صُمّم برنامج <strong>Sersif Board V1.0.0</strong> وأُشرف على تطويره من طرف <strong>رضى سرسيف (Rida Sersif)</strong> تحت مظلة <strong>أكاديمية سرسيف (Sersif Académie)</strong> لتزويد الأساتذة والباحثين والطلبة باستوديو سبورة أصيل بلغة <span class="ltr-isolate">C++23</span> — يجمع بين الكتابة الفورية دون تأخير، والعمل التفاعلي مع مقررات PDF، ودعم أصيل متكامل للغة العربية (RTL) والفرنسية والإنجليزية والإسبانية.',
      "creator.ctaDownload": "احصل على V1.0.0",
      "creator.ctaLicense": "حقوق التأليف والترخيص",

      "index.highlights.eyebrow": "الإصدار V1.0.0",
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
        'ترقيم دلالي موحّد <code>1.0.0</code> عبر CMake وبيانات سطح المكتب وحزمة macOS وحزم لينكس وخصائص ملفات ويندوز، منسوب حصرياً إلى <strong>رضى سرسيف (Rida Sersif - 2026)</strong>.',
      "index.highlights.c2Title": "مثبّت ويندوز حديث عالي الدقة (High-DPI)",
      "index.highlights.c2Body":
        'معالج تثبيت NSIS مطوّر بدعم <code>ManifestDPIAware</code> وهوية Éclipse Dark Pro والأزرق الكهربائي، بواجهة عربية وفرنسية وإنجليزية، مع نسخة محمولة ZIP لا تتطلب تثبيتاً.',
      "index.highlights.c3Title": "بوابة متعددة اللغات وواجهة معرّبة 100%",
      "index.highlights.c3Body":
        "تعريب كامل بنسبة 100% للغة <strong>العربية</strong> (مع تخطيط RTL أصيل) و<strong>الفرنسية</strong> و<strong>الإنجليزية</strong> و<strong>الإسبانية</strong> في التطبيق والبوابة.",

      "index.downloads.eyebrow": "التوزيع الأصيل للأنظمة",
      "index.downloads.heading": "تحميل Sersif Board V1.0.0 لجميع الأنظمة",
      "index.downloads.intro":
        'تقوم مسارات GitHub Actions ببناء ونشر الحزم الأصلية عبر <a href="https://github.com/ridasersif/sersifBoard/releases/tag/v1.0.0" data-release-page-link>إصدارات GitHub</a> لأنظمة ويندوز ولينكس وماك.',
      "index.downloads.winTitle": "ويندوز (Windows x64 وARM64)",
      "index.downloads.winDesc":
        'اختر <strong>مثبّت NSIS</strong> عالي الدقة مع ربط تلقائي لملفات <code>.srb</code> و<code>.srbt</code>، أو <strong>النسخة المحمولة ZIP</strong> الجاهزة للتشغيل الفوري مع بيئة GTK3.',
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

      "index.features.eyebrow": "الهندسة والقدرات الأساسية",
      "index.features.heading": "قدرات وإمكانات الاستوديو",
      "index.features.intro":
        "صُمّم للمعلمين والباحثين والطلبة الذين يحتاجون إلى خط يدوي دقيق، وأدوات هندسية ورياضية، ومعالجة سلسة لملفات PDF دون ثقل تطبيقات الويب.",
      "index.features.f1Title": "صيغة الملفات الأصلية <code>.srb</code>",
      "index.features.f1Body":
        'ملف XML مضغوط بفعالية (<code>&lt;sersifboard&gt;</code>، نوع MIME <code>application/x-srb</code>) مع خلفيات مرافقة <code>.srb.bg.pdf</code>، وقوالب صفحات <code>.srbt</code>، وحفظ تلقائي ذكي.',
      "index.features.f2Title": "حبر رقمي بلا تأخير وإدارة ذكية للذاكرة",
      "index.features.f2Body":
        'مسار رسم فائق السرعة بـ <span class="ltr-isolate">C++23</span> وCairo (أقل من 0.04 مللي ثانية لكل حركة قلم)، وتنعيم ذكي للخطوط، وذاكرة مؤقتة مضبوطة بالبايت لملفات PDF دون أي تقطّع أثناء الكتابة.',
      "index.features.f3Title": "لوحة PDF الجانبية والاقتصاص المتحرك",
      "index.features.f3Body":
        "ثبّت ملف PDF مرجعياً بجانب السبورة، واقتطع أي تمرين أو شكل هندسي وانقله بحركة انسيابية (60 إطاراً/ثانية) مباشرة إلى السبورة النشطة.",
      "index.features.f4Title": "أشكال ذكية ومعادلات LaTeX وإضافات Lua",
      "index.features.f4Body":
        "تعرّف تلقائي على الأشكال الهندسية والمحاور، ومحرّر معادلات LaTeX مدمج، ونظام طبقات متعدد، وتبويبات ومستكشف للمشاريع، وإضافات برمجية بلغة Lua.",
      "index.features.f5Title": "التحقق التلقائي من التحديثات",
      "index.features.f5Body":
        "فحص اختياري في الخلفية عند بدء التشغيل وفحص يدوي عبر <strong>مساعدة ← التحقق من التحديثات...</strong> لتنبيهك برابط مباشر فور توفر إصدار جديد على GitHub.",
      "index.features.f6Title": "أيقونات استوديو واضحة وتعريب شامل 100%",
      "index.features.f6Body":
        'أيقونات واضحة بأسلوب إيموجي مخصصة لقاعات الدراسة إلى جانب ترجمة كاملة بنسبة 100% للغات <strong>العربية</strong> (<code>ar</code> RTL) و<strong>الفرنسية</strong> (<code>fr</code>) و<strong>الإنجليزية</strong> (<code>en</code>/<code>en_GB</code>) و<strong>الإسبانية</strong> (<code>es</code>).',

      "themes.eclipse": "إكليبس الداكن (Éclipse)",
      "themes.light": "الفاتح (Clair Pro)",
      "themes.ocean": "المحيط (Océan)",
      "themes.forest": "الغابة (Forêt)",
      "themes.sand": "الرمال (Sable)",
      "themes.lavender": "الخزامى (Lavande)",

      "index.themeShowcase.eyebrow": "مظهر الاستوديو الحي",
      "index.themeShowcase.heading": "معاينة تفاعلية للسمات الست وأنماط السبورة",
      "index.themeShowcase.intro":
        "اضغط على أي سمة أدناه لمشاهدة لقطات حقيقية من Sersif Board V1.0.0 مع أشكال سبورات وخلفيات ورق متنوعة (مربعات، إيزومتري ثلاثي الأبعاد، مسطّر، سبورة سوداء، منقّط، ليلي).",
      "index.themeShowcase.tablistAria": "سمات استوديو Sersif Board",
      "index.themeShowcase.altEclipse": "لقطة حقيقية لـ Sersif Board V1.0.0 بسمة إكليبس مع سبورة مربعات علمية",
      "index.themeShowcase.capEclipse":
        "إكليبس الداكن + سبورة مربعات علمية — درس الهزاز التوافقي المخمّد مع مستكشف المشاريع وشريط الأدوات الملون.",
      "index.themeShowcase.altLight": "لقطة حقيقية لـ Sersif Board V1.0.0 بسمة فاتح مع شبكة إيزومترية ثلاثية الأبعاد",
      "index.themeShowcase.capLight":
        "الفاتح (Clair Pro) + شبكة إيزومترية ثلاثية الأبعاد — رسم مكعب ثلاثي الأبعاد ومتجهات بدقة عالية للقاعات المضيئة.",
      "index.themeShowcase.altOcean": "لقطة حقيقية لـ Sersif Board V1.0.0 بسمة المحيط مع ورق مسطّر وواجهة فرنسية",
      "index.themeShowcase.capOcean":
        "المحيط (Océan Blue) + ورق دفتر مسطّر بهامش — درس الحساب التكاملي مع الواجهة الفرنسية الكاملة 100%.",
      "index.themeShowcase.altForest": "لقطة حقيقية لـ Sersif Board V1.0.0 بسمة الغابة مع سبورة خضراء كلاسيكية",
      "index.themeShowcase.capForest":
        "الغابة (Forêt Green) + سبورة طباشير خضراء كلاسيكية — درس الكيمياء العضوية بألوان طباشير عالية الوضوح.",
      "index.themeShowcase.altSand": "لقطة حقيقية لـ Sersif Board V1.0.0 بسمة الرمال مع ورق منقّط للخرائط الذهنية",
      "index.themeShowcase.capSand":
        "الرمال (Sable Warm) + ورق منقّط كريمي — مريح للعين للخرائط الذهنية وتدوين الملاحظات الطويلة.",
      "index.themeShowcase.altLavender": "لقطة حقيقية لـ Sersif Board V1.0.0 بسمة الخزامى مع سبورة داكنة للدائرة المثلثية",
      "index.themeShowcase.capLavender":
        "الخزامى (Lavande Purple) + سبورة ليلية منقّطة — الدائرة المثلثية والإسقاطات الشعاعية المضيئة.",

      "index.gallery.eyebrow": "لقطات من داخل القاعة الدراسية",
      "index.gallery.heading": "لقطات حقيقية من واجهة البرنامج وميزاته",
      "index.gallery.intro":
        "جميع الصور أدناه لقطات حقيقية ملتقطة مباشرة من Sersif Board V1.0.0. اضغط على أي صورة لعرضها بالحجم الكامل.",
      "index.gallery.g1Alt": "لقطة حقيقية للوحة PDF الجانبية أثناء اقتطاع تمرين فيزياء إلى السبورة التفاعلية",
      "index.gallery.g1Cap": "لوحة PDF الجانبية والاقتصاص المتحرك — افتح المقررات بجانب السبورة واقتطع التمارين مباشرة مع الشرح فوقها.",
      "index.gallery.g2Alt": "لقطة حقيقية لواجهة Sersif Board V1.0.0 العربية الكاملة RTL مع سبورة طباشير علمية",
      "index.gallery.g2Cap": "واجهة عربية كاملة 100% (RTL) — تخطيط كامل من اليمين إلى اليسار مع سبورة سوداء علمية للفيزياء.",
      "index.gallery.g3Alt": "لقطة حقيقية لعرض الصفحات المزدوجة يُظهر 4 أنماط سبورات مختلفة معاً",
      "index.gallery.g3Cap": "وضع الصفحات المزدوجة وتنوّع السبورات — عرض الورق المسطّر والسبورة السوداء والشبكة الإيزومترية والورق المنقّط جنباً إلى جنب.",
      "index.gallery.g4Alt": "لقطة حقيقية للشبكة الإيزومترية ثلاثية الأبعاد في الوضع الفاتح",
      "index.gallery.g4Cap": "الشبكة الإيزومترية 3D والوضع الفاتح — تكبير متجهي فائق الوضوح لدروس الهندسة والرياضيات.",
      "index.gallery.g5Alt": "لقطة حقيقية على ورق دفتر مسطّر بالواجهة الفرنسية الكاملة في سمة المحيط",
      "index.gallery.g5Cap": "الورق المسطّر والواجهة الفرنسية 100% — شرح التكاملات مع التمييز اللوني المتجهي وسمة المحيط.",
      "index.gallery.g6Alt": "لقطة حقيقية لسبورة خضراء كلاسيكية لدرس الكيمياء العضوية في سمة الغابة",
      "index.gallery.g6Cap": "السبورة الخضراء الكلاسيكية — رسم طباشيري واضح للكيمياء والفيزياء والعرض بالمسلاط الضوئي.",

      "guide.title": "دليل البدء والتثبيت | Sersif Board V1.0.0",
      "guide.description":
        "شرح خطوة بخطوة لتثبيت Sersif Board V1.0.0 على ويندوز ولينكس وماك، وضبط التحديثات التلقائية، وصيغة .srb/.srbt، واختصارات لوحة المفاتيح.",
      "guide.badge": "توثيق المستخدم · V1.0.0",
      "guide.heading": "البدء باستخدام Sersif Board",
      "guide.lead":
        'ثبّت برنامج Sersif Board <code class="ltr-isolate">V1.0.0</code> خطوة بخطوة على ويندوز أو لينكس أو ماك، واضبط التحديثات التلقائية، وأتقن سير عمل <code class="ltr-isolate">.srb</code> و<code class="ltr-isolate">.srbt</code>.',
      "guide.s1Heading": "1. خطوات التثبيت حسب نظام التشغيل",
      "guide.winTitle": "ويندوز (مثبّت NSIS والنسخة المحمولة ZIP)",
      "guide.winOptA": "الخيار أ — مثبّت NSIS (موصى به)",
      "guide.winA1":
        'حمّل الملف <code>sersif-board-1.0.0-windows-setup-AMD64.exe</code> (أو <code>ARM64.exe</code>) من <a href="https://github.com/ridasersif/sersifBoard/releases/tag/v1.0.0" data-release-page-link>إصدارات GitHub</a>.',
      "guide.winA2":
        "انقر نقراً مزدوجاً على المثبّت واختر لغة المعالج (<strong>العربية</strong> أو <strong>Français</strong> أو <strong>English</strong>).",
      "guide.winA3":
        'حدّد التثبيت للمستخدم الحالي أو لجميع المستخدمين، وأبقِ ربط صيغ <code>.srb</code> و<code>.srbt</code> مفعّلاً ثم أكمل التثبيت.',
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

      "guide.s3Heading": "3. صيغة الملفات الأصلية <code>.srb</code> وقوالب <code>.srbt</code>",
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
      "guide.srbR4Role": "قالب صفحة مستقل",
      "guide.srbR4Note":
        'قالب قابل لإعادة الاستخدام للخلفية والتخطيط (<code>application/x-srbt</code>) عند إنشاء سبورات جديدة.',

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

      "build.title": "البنية التقنية والبناء والترخيص | Sersif Board V1.0.0",
      "build.description":
        "استعرض البنية التقنية لبرنامج Sersif Board V1.0.0 بلغة C++23 وGTK3، ومسار البناء عبر CMake وNinja، واختبارات GoogleTest، والترخيص الاحتكاري لرضى سرسيف (أكاديمية سرسيف، 2026).",
      "build.badge": "البنية التقنية والحوكمة · V1.0.0",
      "build.heading": "البنية التقنية C++23 والبناء والترخيص",
      "build.lead":
        'طُوّر Sersif Board <code class="ltr-isolate">V1.0.0</code> وفق معيار <span class="ltr-isolate"><strong>C++23</strong></span> الصارم بالاعتماد على GTK3 وCairo وPoppler وQPDF وLua وPortAudio ونظام البناء CMake + Ninja.',
      "build.s1Heading": "1. البناء والتثبيت محلياً",
      "build.s1Intro":
        'قم بتهيئة المشروع وبنائه وتثبيته محلياً داخل مجلد <code>build/</code> لضمان تحميل السمات والأيقونات وملفات الترجمة <code>.mo</code> بصورة سليمة:',
      "build.s1Cap": "أوامر البناء القياسية عبر CMake وNinja لإصدار Release (C++23):",
      "build.s2Heading": "2. تشغيل اختبارات الوحدة والتكامل",
      "build.s2Intro":
        'فعّل حزمة GoogleTest عبر الخيار <code>-DENABLE_GTEST=ON</code> لبناء وتشغيل اختبارات الوحدة وتكامل GTK (بما في ذلك فحص التحديثات دون إنترنت، وتسلسل <code>.srb</code>، وصحة الترجمات، وميزانية حجم الملف التنفيذي):',
      "build.s2Cap": "بناء وتنفيذ اختبارات CTest:",
      "build.s3Heading": "3. سلاسل الأدوات والاعتماديات حسب النظام",
      "build.winTitle": "ويندوز (MSYS2 UCRT64 وNSIS)",
      "build.winBody":
        'استخدم طرفية <strong>MSYS2 UCRT64</strong> مع حزم <code>mingw-w64-ucrt-x86_64-*</code> (GTK3 وPoppler وQPDF وLua وNinja وNSIS)، ثم نفّذ <code>./windows-setup/package.sh</code> لإنتاج المثبّت عالي الدقة. راجع <code>readme/WindowsBuild.md</code>.',
      "build.linuxTitle": "توزيعات لينكس",
      "build.linuxBody":
        'ثبّت حزم التطوير لـ GTK3 وPoppler-GLib وLibQPDF وLibZip وGtkSourceView 4 وLibCurl وPortAudio وGettext عبر مدير حزم التوزيعة. راجع <code>readme/LinuxBuild.md</code>.',
      "build.macTitle": "ماك (macOS)",
      "build.macBody":
        'ابنِ الاعتماديات عبر Homebrew أو JHBuild وحزّم تطبيق <code>SersifBoard.app</code> داخل ملف <code>.dmg</code> قابل للتوزيع. راجع <code>readme/MacBuild.md</code>.',
      "build.s4Heading": "4. حقوق التأليف والإشراف والترخيص مغلق المصدر",
      "build.s4P1":
        '<strong>Sersif Board V1.0.0</strong> برنامج احتكاري مغلق المصدر — جميع الحقوق محفوظة © 2026 <strong>رضى سرسيف (Rida Sersif)</strong> — <strong>أكاديمية سرسيف (Sersif Académie)</strong>.',
      "build.s4P2":
        'تُوثَّق جميع شروط الترخيص الاحتكاري وسياسة الدعم وإعادة التوزيع في ملفات <code>LICENSE</code> و<code>AUTHORS</code> و<code>copyright.txt</code> و<code>debian/copyright</code>. للإصدارات الرسمية والإبلاغ عن الأعطال، استخدم <a href="https://github.com/ridasersif/sersifBoard/issues">متتبع المشكلات الرسمي لـ Sersif Board</a>.'
    }
  };

  /* 1. Color scheme toggle (modern-web-guidance dark-mode-toggle pattern) */
  const metaColorScheme = document.querySelector('meta[name="color-scheme"]');
  const themeBtn = document.querySelector("[data-theme-toggle]");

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
      const currentRendered = stored ?? "dark";
      const targetScheme = currentRendered === "dark" ? "light" : "dark";

      try {
        localStorage.setItem(THEME_KEY, targetScheme);
      } catch {
        // Ignore storage error
      }
      applyScheme(targetScheme);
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
    document.querySelectorAll("a[href]").forEach((link) => {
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
        document
          .querySelectorAll("a[data-asset-name], a[data-asset-suffix], a[data-release-page-link]")
          .forEach((a) => {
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

  /* 5. Visitor OS Detection for Cross-Platform Download Cards */
  const detectVisitorOs = () => {
    const ua = (navigator.userAgent || "").toLowerCase();
    const plat = (navigator.platform || "").toLowerCase();
    if (ua.includes("win") || plat.includes("win")) return "windows";
    if (ua.includes("mac") || plat.includes("mac")) return "macos";
    if (ua.includes("linux") || ua.includes("x11") || plat.includes("linux")) return "linux";
    return null;
  };

  const visitorOs = detectVisitorOs();
  if (visitorOs) {
    const card = document.querySelector(`[data-os-card="${visitorOs}"]`);
    if (card) {
      card.classList.add("is-detected");
      const pill = card.querySelector("[data-os-pill]");
      if (pill) {
        pill.hidden = false;
      }
    }
  }

  /* 6. Interactive 6-Theme Studio Tabs (Modern Web Guidance tabs pattern) */
  const themeTabRoot = document.querySelector("[data-theme-tabs]");
  if (themeTabRoot) {
    const tabs = Array.from(themeTabRoot.querySelectorAll("[data-theme-tab]"));
    const panels = Array.from(themeTabRoot.querySelectorAll("[data-theme-panel]"));

    const selectThemeTab = (targetTab, shouldFocus) => {
      const targetId = targetTab.getAttribute("data-theme-tab");
      tabs.forEach((tab) => {
        const selected = tab === targetTab;
        tab.setAttribute("aria-selected", selected ? "true" : "false");
        tab.tabIndex = selected ? 0 : -1;
      });
      panels.forEach((panel) => {
        const match = panel.getAttribute("data-theme-panel") === targetId;
        if (match) {
          panel.removeAttribute("hidden");
        } else {
          panel.setAttribute("hidden", "until-found");
        }
      });
      if (shouldFocus) {
        targetTab.focus();
      }
      if (typeof targetTab.scrollIntoView === "function") {
        try {
          targetTab.scrollIntoView({ block: "nearest", inline: "nearest" });
        } catch {
          // Ignore scroll fallback
        }
      }
    };

    tabs.forEach((tab, idx) => {
      tab.addEventListener("click", () => selectThemeTab(tab, false));
      tab.addEventListener("keydown", (e) => {
        const isRtl = document.documentElement.dir === "rtl";
        let nextIdx = null;
        if (e.key === "ArrowRight") nextIdx = (idx + (isRtl ? -1 : 1) + tabs.length) % tabs.length;
        else if (e.key === "ArrowLeft") nextIdx = (idx + (isRtl ? 1 : -1) + tabs.length) % tabs.length;
        else if (e.key === "Home") nextIdx = 0;
        else if (e.key === "End") nextIdx = tabs.length - 1;
        if (nextIdx !== null) {
          e.preventDefault();
          selectThemeTab(tabs[nextIdx], true);
        }
      });
    });

    panels.forEach((panel) => {
      panel.addEventListener("beforematch", () => {
        const id = panel.getAttribute("data-theme-panel");
        const tab = tabs.find((t) => t.getAttribute("data-theme-tab") === id);
        if (tab) selectThemeTab(tab, false);
      });
    });
  }

  /* 7. Native <dialog> Fullscreen Screenshot Lightbox (Modern Web Guidance dialog pattern) */
  const lightbox = document.getElementById("shot-lightbox");
  const lightboxImg = document.getElementById("lightbox-img");
  const lightboxCaption = document.getElementById("lightbox-caption");
  const lightboxPrev = lightbox?.querySelector("[data-lightbox-prev]");
  const lightboxNext = lightbox?.querySelector("[data-lightbox-next]");

  if (lightbox && lightboxImg && lightboxCaption) {
    const triggers = Array.from(document.querySelectorAll("[data-lightbox-src]"));
    const uniqueItems = [];
    const seenSrc = new Set();

    triggers.forEach((btn) => {
      const src = btn.getAttribute("data-lightbox-src");
      if (src && !seenSrc.has(src)) {
        seenSrc.add(src);
        uniqueItems.push({
          src,
          captionKey: btn.getAttribute("data-lightbox-caption-key") || "",
          altKey: btn.querySelector("img")?.getAttribute("data-i18n-alt") || "",
          alt: btn.querySelector("img")?.getAttribute("alt") || ""
        });
      }
    });

    let activeIndex = 0;

    const renderLightboxItem = (index) => {
      if (!uniqueItems.length) return;
      activeIndex = (index + uniqueItems.length) % uniqueItems.length;
      const item = uniqueItems[activeIndex];
      const dict = I18N[currentLang] || I18N.en;
      const resolvedAlt = (item.altKey && dict[item.altKey]) || item.alt || "";
      lightboxImg.setAttribute("src", item.src);
      lightboxImg.setAttribute("alt", resolvedAlt);
      lightboxCaption.textContent = (item.captionKey && dict[item.captionKey]) || resolvedAlt;
    };

    triggers.forEach((btn) => {
      btn.addEventListener("click", () => {
        const src = btn.getAttribute("data-lightbox-src");
        const idx = uniqueItems.findIndex((it) => it.src === src);
        renderLightboxItem(idx >= 0 ? idx : 0);
        if (typeof lightbox.showModal === "function") {
          lightbox.showModal();
        }
      });
    });

    lightboxPrev?.addEventListener("click", () => renderLightboxItem(activeIndex - 1));
    lightboxNext?.addEventListener("click", () => renderLightboxItem(activeIndex + 1));

    lightbox.addEventListener("keydown", (e) => {
      if (!lightbox.open) return;
      if (e.key === "ArrowRight") {
        e.preventDefault();
        renderLightboxItem(activeIndex + (document.documentElement.dir === "rtl" ? -1 : 1));
      } else if (e.key === "ArrowLeft") {
        e.preventDefault();
        renderLightboxItem(activeIndex + (document.documentElement.dir === "rtl" ? 1 : -1));
      }
    });

    lightbox.addEventListener("close", () => {
      lightbox.returnValue = "";
    });

    // Progressive fallback for browsers without native dialog closedby="any"
    if (!("closedBy" in HTMLDialogElement.prototype)) {
      const isOutside = (e) => {
        const r = lightbox.getBoundingClientRect();
        return e.clientX < r.left || e.clientX > r.right || e.clientY < r.top || e.clientY > r.bottom;
      };
      let pressedOutside = false;
      lightbox.addEventListener("pointerdown", (e) => {
        pressedOutside = isOutside(e);
      });
      lightbox.addEventListener("pointerup", (e) => {
        if (pressedOutside && isOutside(e)) {
          lightbox.close();
        }
      });
    }
  }
})();
