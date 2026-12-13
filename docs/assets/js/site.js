(() => {
  "use strict";

  const THEME_KEY = "color-scheme";
  const LANG_KEY = "sersif-lang";
  const SUPPORTED_LANGS = new Set(["en", "fr", "ar"]);
  const RELEASES_BASE = "https://github.com/ridasersif/sersifBoard/releases";

  const I18N = {
  "en": {
    "creator.rolePill": "Creator & Lead Architect",
    "creator.licensePill": "Closed Source · All Rights Reserved",
    "build.creatorOrg": "Rida Sersif · Sersif Académie · 2026",
    "guide.title": "Getting Started & Installation Guide | Sersif Board V1.0.0",
    "guide.description": "Step-by-step installation of Sersif Board V1.0.0 on Windows, Linux, and macOS, automatic update configuration, .srb/.srbt format details, and studio shortcuts.",
    "guide.badge": "User Documentation · V1.0.0",
    "guide.heading": "Getting Started with Sersif Board",
    "guide.lead": "Install Sersif Board <code class=\"ltr-isolate\">V1.0.0</code> step by step on Windows, Linux, or macOS, configure automatic updates, and master the <code class=\"ltr-isolate\">.srb</code> / <code class=\"ltr-isolate\">.srbt</code> workspace workflow.",
    "guide.s1Heading": "1. Step-by-Step Installation by Platform",
    "guide.winTitle": "Windows (NSIS Installer & Portable ZIP)",
    "guide.winOptA": "Option A — NSIS Setup Installer (Recommended)",
    "guide.winA1": "Download <code>sersif-board-1.0.0-windows-setup-AMD64.exe</code> (or <code>ARM64.exe</code>) from <a href=\"https://github.com/ridasersif/sersifBoard/releases/tag/v1.0.0\" data-release-page-link>GitHub Releases</a>.",
    "guide.winA2": "Double-click the installer and pick your wizard language (<strong>English</strong>, <strong>Français</strong>, or <strong>العربية</strong>).",
    "guide.winA3": "Choose per-user or all-users install mode, keep <code>.srb</code> / <code>.srbt</code> file associations selected, and finish the setup.",
    "guide.winA4": "Launch <strong>Sersif Board</strong> from the Start Menu or Desktop shortcut.",
    "guide.winOptB": "Option B — Zero-Install Portable ZIP",
    "guide.winB1": "Download <code>sersif-board-1.0.0-windows-portable-AMD64.zip</code> (or <code>ARM64.zip</code>).",
    "guide.winB2": "Extract the archive to any folder or USB drive and run <code>bin\\SersifBoard.exe</code> directly without modifying Windows registry keys.",
    "guide.linuxTitle": "Linux (AppImage, DEB, RPM)",
    "guide.linux1": "<strong>Universal AppImage (x86_64 / ARM64):</strong> Download <code>sersif-board-1.0.0-x86_64.AppImage</code> (or <code>aarch64.AppImage</code>), make it executable, and run it:",
    "guide.linux2": "<strong>Debian / Ubuntu (<code>.deb</code>):</strong> Install the downloaded package with automatic dependency resolution:",
    "guide.linux3": "<strong>Fedora (<code>.rpm</code>):</strong> Install via DNF:",
    "guide.macTitle": "macOS (DMG Disk Image)",
    "guide.mac1": "Download <code>sersif-board-1.0.0-macOS-ARM64.dmg</code> for Apple Silicon (M1–M4) or <code>sersif-board-1.0.0-macOS-X64.dmg</code> for Intel Macs.",
    "guide.mac2": "Double-click the <code>.dmg</code> file and drag <code>SersifBoard.app</code> into your <strong>Applications</strong> folder.",
    "guide.mac3": "On first launch, if macOS Gatekeeper warns about an unsigned build, open <strong>System Settings → Privacy &amp; Security → Open Anyway</strong>, or run:",
    "guide.s2Heading": "2. Automatic & Manual Update Checking",
    "guide.s2Intro": "Sersif Board queries the GitHub Releases endpoint for <code>ridasersif/sersifBoard</code> over HTTPS without blocking the drawing canvas:",
    "guide.s2Li1": "<strong>Startup check:</strong> Enabled by default. When a newer stable release is found, a non-intrusive banner appears at the top of the workspace with an <strong>Open Releases Page</strong> button.",
    "guide.s2Li2": "<strong>Manual check:</strong> Choose <strong>Help → Check for Updates...</strong> from the menu bar, or open <strong>Settings</strong> and click <strong>Check for Updates Now</strong>.",
    "guide.s2Li3": "<strong>Privacy &amp; control:</strong> Uncheck <em>Automatically check for updates on startup</em> in Settings at any time to disable background startup checks.",
    "guide.s3Heading": "3. Native <code>.srb</code> Document & Template Format",
    "guide.srbCaption": "Supported Document & Companion File Extensions",
    "guide.srbCol1": "Extension",
    "guide.srbCol2": "Role",
    "guide.srbCol3": "Compatibility Notes",
    "guide.srbR1Role": "Native Sersif Board document (<code>application/x-srb</code>)",
    "guide.srbR1Note": "Gzipped XML archive using <code>&lt;sersifboard&gt;</code> root element; default for new boards and <em>Save As</em>.",
    "guide.srbR2Role": "Attached PDF background",
    "guide.srbR2Note": "Stored automatically alongside the board when annotating a copy of a source PDF.",
    "guide.srbR3Role": "Autosave & crash recovery",
    "guide.srbR3Note": "Written automatically so work is preserved across unexpected interruptions.",
    "guide.srbR4Role": "Standalone page template",
    "guide.srbR4Note": "Reusable board background and layout template (<code>application/x-srbt</code>) for creating new boards.",
    "guide.s4Heading": "4. Essential Studio Workflows & Shortcuts",
    "guide.scCaption": "Common Actions and Keyboard Shortcuts",
    "guide.scCol1": "Action",
    "guide.scCol2": "Shortcut",
    "guide.scCol3": "Purpose",
    "guide.scR1Action": "New / Open / Save",
    "guide.scR1Purpose": "Create, open, and save <code>.srb</code> boards (use <kbd>Cmd</kbd> on macOS).",
    "guide.scR2Action": "Undo / Redo",
    "guide.scR2Purpose": "Step backward or forward through strokes, edits, and deletions.",
    "guide.scR3Action": "Pen / Eraser / Highlighter",
    "guide.scR3Key": "Toolbar or Stylus buttons",
    "guide.scR3Purpose": "Configure pen tablet barrel buttons in Settings for instant eraser or selection switching.",
    "guide.scR4Action": "Split PDF Dock",
    "guide.scR4Key": "Workspace PDF Dock panel",
    "guide.scR4Purpose": "Keep an exam or textbook open beside the board and crop regions straight onto your canvas.",
    "guide.scR5Action": "Switch Studio Theme",
    "guide.scR5Key": "Settings → Appearance & UI",
    "guide.scR5Purpose": "Choose Eclipse, Light, Ocean, Forest, Sand, or Lavender with live preview.",
    "build.title": "Architecture, Building & Licensing | Sersif Board V1.0.0",
    "build.description": "Review Sersif Board V1.0.0 C++23 & GTK3 technical architecture, CMake/Ninja build workflow, GoogleTest suites, and Rida Sersif (Sersif Académie, 2026) Closed Source licensing.",
    "build.badge": "Technical Architecture & Governance · V1.0.0",
    "build.heading": "C++23 Architecture, Build & Licensing",
    "build.lead": "Sersif Board <code class=\"ltr-isolate\">V1.0.0</code> is engineered in strict <span class=\"ltr-isolate\"><strong>C++23</strong></span> using GTK3, Cairo, Poppler, QPDF, Lua, PortAudio, and CMake + Ninja.",
    "build.s1Heading": "1. Build & Install Locally",
    "build.s1Intro": "Configure, build, and install into a local directory inside <code>build/</code> so studio themes, icons, and <code>.mo</code> translation catalogs resolve properly:",
    "build.s1Cap": "Standard CMake and Ninja Release build commands (C++23):",
    "build.s2Heading": "2. Running Unit & Integration Tests",
    "build.s2Intro": "Enable GoogleTest with <code>-DENABLE_GTEST=ON</code> to compile and run the unit and GTK integration test suites (including offline update-check, <code>.srb</code> serialization, translation validity, and binary size budget checks):",
    "build.s2Cap": "Building and executing CTest:",
    "build.s3Heading": "3. Platform Toolchains & Dependencies",
    "build.winTitle": "Windows (MSYS2 UCRT64 & NSIS)",
    "build.winBody": "Use the <strong>MSYS2 UCRT64</strong> shell with <code>mingw-w64-ucrt-x86_64-*</code> GTK3, Poppler, QPDF, Lua, Ninja, and NSIS packages, then run <code>./windows-setup/package.sh</code> to produce the high-DPI installer. See <code>readme/WindowsBuild.md</code>.",
    "build.linuxTitle": "Linux Distributions",
    "build.linuxBody": "Install GTK3, Poppler-GLib, LibQPDF, LibZip, GtkSourceView 4, LibCurl, PortAudio, and Gettext via your distribution package manager. See <code>readme/LinuxBuild.md</code>.",
    "build.macTitle": "macOS",
    "build.macBody": "Build with Homebrew or JHBuild dependencies and package <code>SersifBoard.app</code> into a distributable <code>.dmg</code>. See <code>readme/MacBuild.md</code>.",
    "build.s4Heading": "4. Authorship, Stewardship & Closed Source License",
    "build.s4P1": "<strong>Sersif Board V1.0.0</strong> is proprietary, closed-source software — Copyright © 2026 <strong>Rida Sersif</strong> (<strong>Sersif Académie</strong>), All Rights Reserved.",
    "build.s4P2": "Full proprietary license, redistribution terms, and support policy are documented in <code>LICENSE</code>, <code>AUTHORS</code>, <code>copyright.txt</code>, and <code>debian/copyright</code>. For official releases and issue reporting, use the <a href=\"https://github.com/ridasersif/sersifBoard/issues\">Sersif Board Issue Tracker</a>.",
    "common.skip": "Skip to main content",
    "nav.ariaLabel": "Primary navigation",
    "nav.menu": "Menu",
    "nav.overview": "Overview",
    "nav.features": "Features",
    "nav.themes": "Themes",
    "nav.downloads": "Downloads",
    "nav.screenshots": "Screenshots",
    "nav.gettingStarted": "Guide",
    "nav.building": "License",
    "nav.releases": "Releases",
    "lang.groupAria": "Language switcher",
    "theme.toggleAria": "Toggle color theme",
    "theme.dark": "Dark theme",
    "theme.light": "Light theme",
    "footer.copyright": "<strong>Sersif Board 1.0.0</strong> · © 2026 Rida Sersif (Sersif Académie) · Closed Source",
    "footer.license": "Proprietary closed-source software. See <code>LICENSE</code>, <code>AUTHORS</code>, and <code>copyright.txt</code>.",
    "footer.repo": "GitHub",
    "footer.issues": "Report Issue",
    "index.title": "Sersif Board — Desktop Whiteboard & PDF Studio",
    "index.description": "Sersif Board 1.0.0 is a native C++23 and GTK3 desktop whiteboard for handwriting, PDF annotation, geometry tools, LaTeX formulas, and teaching. Created by Rida Sersif (Sersif Académie, 2026).",
    "index.hero.meta": "Version 1.0.0 · Windows · macOS · Linux",
    "index.hero.heading": "A fast desktop whiteboard for teaching and study.",
    "index.hero.lead": "Write with a stylus, annotate PDFs side by side, draw geometry and LaTeX formulas, and export clean notes.",
    "index.hero.ctaDownload": "Download 1.0.0",
    "index.hero.ctaGuide": "Quick guide",
    "index.hero.imgAlt": "Sersif Board 1.0.0 workspace in Eclipse dark theme with graph board and sidebar",
    "index.hero.imgCaption": "Sersif Board 1.0.0 in Eclipse dark theme with graph board and project sidebar.",
    "index.features.heading": "Built for real lessons",
    "index.features.intro": "Everything you need for live classes, problem solving, and PDF annotation in one native desktop app.",
    "index.spotlights.s1Title": "Split PDF Dock & direct crop",
    "index.spotlights.s1Body": "Keep a textbook or exam open beside your board. Crop any exercise or figure and send it straight onto the page, or highlight and copy PDF text directly.",
    "index.spotlights.s1Cap": "Split PDF dock cropping an exercise directly onto the board.",
    "index.spotlights.s2Title": "Full Arabic (RTL), French, English & Spanish UI",
    "index.spotlights.s2Body": "Native right-to-left layout for Arabic classes alongside complete French, English, and Spanish translations across every menu, toolbar, and settings dialog.",
    "index.spotlights.s2Cap": "Native Arabic right-to-left interface with dark chalkboard.",
    "index.spotlights.s3Title": "Paired pages & scientific paper surfaces",
    "index.spotlights.s3Body": "View multiple pages side by side and switch backgrounds between ruled, graph, dotted, 3D isometric grids, and dark chalkboards.",
    "index.spotlights.s3Cap": "Paired multi-page view with ruled, chalkboard, 3D isometric, and dotted backgrounds.",
    "index.caps.c1Title": "Stylus & pen ink",
    "index.caps.c1Body": "Pressure-sensitive pens, highlighter, laser pointer, stroke stabilizer, and custom eraser modes for Wacom, Huion, and XP-Pen tablets.",
    "index.caps.c2Title": "Geometry & smart shapes",
    "index.caps.c2Body": "Lines, arrows, circles, rectangles, splines, grid snapping, interactive set-square, compass, and automatic shape recognition.",
    "index.caps.c3Title": "LaTeX formula editor",
    "index.caps.c3Body": "Built-in resizable LaTeX editor with syntax highlighting and customizable templates for math and physics equations.",
    "index.caps.c4Title": "Native <code>.srb</code> &amp; <code>.srbt</code> files",
    "index.caps.c4Body": "Compact gzipped XML boards with attached <code>.srb.bg.pdf</code> backgrounds, reusable templates, autosave, and crash recovery.",
    "index.caps.c5Title": "Tabs, Explorer & layers",
    "index.caps.c5Body": "Multi-tab workspace, project Explorer sidebar, page thumbnails, PDF bookmarks, and independent drawing layers.",
    "index.caps.c6Title": "Synchronized audio notes",
    "index.caps.c6Body": "Record and play back voice explanations linked directly to your handwritten strokes on the page.",
    "index.caps.c7Title": "PDF, SVG & PNG export",
    "index.caps.c7Body": "Export entire boards or selected pages to vector PDF, SVG, or high-DPI PNG from the app or command line.",
    "index.caps.c8Title": "Custom toolbars & palettes",
    "index.caps.c8Body": "Configurable toolbars, studio icon packs, and custom <code>.gpl</code> color palettes for quick access during lessons.",
    "index.caps.c9Title": "Native speed & extensions",
    "index.caps.c9Body": "Written in <span class=\"ltr-isolate\">C++23</span> and GTK3 (under 6.5 MB binary) with Lua plugin scripting and built-in update checks.",
    "index.themeShowcase.heading": "Six built-in themes",
    "index.themeShowcase.intro": "Switch the entire workspace between dark, light, and color-tinted themes in one click.",
    "index.themeShowcase.tablistAria": "Sersif Board themes",
    "themes.eclipse": "Eclipse",
    "themes.light": "Light",
    "themes.ocean": "Ocean",
    "themes.forest": "Forest",
    "themes.sand": "Sand",
    "themes.lavender": "Lavender",
    "index.themeShowcase.capEclipse": "Eclipse dark theme with scientific graph grid.",
    "index.themeShowcase.capLight": "Light theme with 3D isometric geometry grid.",
    "index.themeShowcase.capOcean": "Ocean theme with ruled notebook paper and French UI.",
    "index.themeShowcase.capForest": "Forest theme with classic green chalkboard.",
    "index.themeShowcase.capSand": "Sand warm theme with dotted note paper.",
    "index.themeShowcase.capLavender": "Lavender theme with dark dotted canvas.",
    "index.downloads.heading": "Download Sersif Board 1.0.0",
    "index.downloads.intro": "Native builds for Windows, macOS, and Linux.",
    "index.releaseBar.pill": "Version 1.0.0",
    "index.releaseBar.pillLive": "Release",
    "index.releaseBar.text": "Windows, macOS, and Linux installers & portable packages",
    "index.releaseBar.latestBtn": "All releases",
    "index.downloads.detectedOs": "This device",
    "index.downloads.winTitle": "Windows",
    "index.downloads.winDesc": "Installer with .srb file associations or portable ZIP.",
    "index.downloads.winX64Setup": "x64 Setup (.exe)",
    "index.downloads.winX64Portable": "x64 Portable (.zip)",
    "index.downloads.winArmSetup": "ARM64 Setup (.exe)",
    "index.downloads.winArmPortable": "ARM64 Portable (.zip)",
    "index.downloads.winGuide": "Installation steps",
    "index.downloads.macTitle": "macOS",
    "index.downloads.macDesc": "Self-contained .dmg disk image with Retina support.",
    "index.downloads.macArm": "Apple Silicon (.dmg)",
    "index.downloads.macX64": "Intel x64 (.dmg)",
    "index.downloads.macGuide": "Installation steps",
    "index.downloads.linuxTitle": "Linux",
    "index.downloads.linuxDesc": "AppImage bundles plus Debian/Ubuntu and Fedora packages.",
    "index.downloads.linuxAppX64": "x86_64 AppImage",
    "index.downloads.linuxAppArm": "ARM64 AppImage",
    "index.downloads.linuxDeb": "Debian / Ubuntu (.deb)",
    "index.downloads.linuxRpm": "Fedora (.rpm)",
    "index.downloads.linuxGuide": "Installation steps",
    "index.downloads.btnDownload": "Download",
    "index.downloads.btnRelease": "Releases",
    "creator.avatarAlt": "Rida Sersif",
    "creator.name": "Rida Sersif",
    "creator.org": "Sersif Académie · 2026 · Closed Source",
    "creator.bio": "Sersif Board is developed and maintained by Rida Sersif at Sersif Académie. All rights reserved.",
    "lightbox.openAria": "Open full-size screenshot",
    "lightbox.prev": "Previous",
    "lightbox.next": "Next",
    "lightbox.close": "Close"
  },
  "fr": {
    "creator.rolePill": "Créateur et architecte principal",
    "creator.licensePill": "Code source fermé · Tous droits réservés",
    "build.creatorOrg": "Rida Sersif · Sersif Académie · 2026",
    "guide.title": "Démarrer et guide d’installation | Sersif Board V1.0.0",
    "guide.description": "Installation pas à pas de Sersif Board V1.0.0 sur Windows, Linux et macOS, mises à jour automatiques, format .srb/.srbt et raccourcis clavier.",
    "guide.badge": "Documentation utilisateur · V1.0.0",
    "guide.heading": "Démarrer avec Sersif Board",
    "guide.lead": "Installez Sersif Board <code class=\"ltr-isolate\">V1.0.0</code> étape par étape sur Windows, Linux ou macOS, configurez les mises à jour et maîtrisez le flux <code class=\"ltr-isolate\">.srb</code> / <code class=\"ltr-isolate\">.srbt</code>.",
    "guide.s1Heading": "1. Installation pas à pas par plateforme",
    "guide.winTitle": "Windows (Installateur NSIS et ZIP Portable)",
    "guide.winOptA": "Option A — Installateur NSIS (recommandé)",
    "guide.winA1": "Téléchargez <code>sersif-board-1.0.0-windows-setup-AMD64.exe</code> (ou <code>ARM64.exe</code>) depuis <a href=\"https://github.com/ridasersif/sersifBoard/releases/tag/v1.0.0\" data-release-page-link>GitHub Releases</a>.",
    "guide.winA2": "Double-cliquez sur l’installateur et choisissez la langue de l’assistant (<strong>English</strong>, <strong>Français</strong> ou <strong>العربية</strong>).",
    "guide.winA3": "Choisissez l’installation utilisateur ou système, conservez les associations <code>.srb</code> / <code>.srbt</code> cochées et terminez l’assistant.",
    "guide.winA4": "Lancez <strong>Sersif Board</strong> depuis le menu Démarrer ou le raccourci du Bureau.",
    "guide.winOptB": "Option B — Archive ZIP Portable sans installation",
    "guide.winB1": "Téléchargez <code>sersif-board-1.0.0-windows-portable-AMD64.zip</code> (ou <code>ARM64.zip</code>).",
    "guide.winB2": "Extrayez l’archive dans un dossier ou sur une clé USB et lancez <code>bin\\SersifBoard.exe</code> directement sans modifier le registre Windows.",
    "guide.linuxTitle": "Linux (AppImage, DEB, RPM)",
    "guide.linux1": "<strong>AppImage universel (x86_64 / ARM64) :</strong> Téléchargez <code>sersif-board-1.0.0-x86_64.AppImage</code> (ou <code>aarch64.AppImage</code>), rendez-le exécutable et lancez-le :",
    "guide.linux2": "<strong>Debian / Ubuntu (<code>.deb</code>) :</strong> Installez le paquet téléchargé avec résolution automatique des dépendances :",
    "guide.linux3": "<strong>Fedora (<code>.rpm</code>) :</strong> Installez via DNF :",
    "guide.macTitle": "macOS (Image disque DMG)",
    "guide.mac1": "Téléchargez <code>sersif-board-1.0.0-macOS-ARM64.dmg</code> pour Apple Silicon (M1–M4) ou <code>sersif-board-1.0.0-macOS-X64.dmg</code> pour Mac Intel.",
    "guide.mac2": "Ouvrez le fichier <code>.dmg</code> et glissez <code>SersifBoard.app</code> dans votre dossier <strong>Applications</strong>.",
    "guide.mac3": "Au premier lancement, si Gatekeeper affiche un avertissement pour une version non signée, ouvrez <strong>Réglages Système → Confidentialité et sécurité → Ouvrir quand même</strong>, ou exécutez :",
    "guide.s2Heading": "2. Mises à jour automatiques et manuelles",
    "guide.s2Intro": "Sersif Board interroge l’API GitHub Releases de <code>ridasersif/sersifBoard</code> en HTTPS sans jamais bloquer la zone de dessin :",
    "guide.s2Li1": "<strong>Vérification au démarrage :</strong> Activée par défaut. Lorsqu’une nouvelle version stable est disponible, une bannière discrète s’affiche avec le bouton <strong>Ouvrir la page des versions</strong>.",
    "guide.s2Li2": "<strong>Vérification manuelle :</strong> Ouvrez <strong>Aide → Rechercher des mises à jour...</strong> ou cliquez sur <strong>Vérifier maintenant</strong> dans les <strong>Paramètres</strong>.",
    "guide.s2Li3": "<strong>Confidentialité :</strong> Décochez à tout moment <em>Rechercher automatiquement les mises à jour au démarrage</em> dans les Paramètres.",
    "guide.s3Heading": "3. Format natif <code>.srb</code> et modèles <code>.srbt</code>",
    "guide.srbCaption": "Extensions de documents et fichiers compagnons pris en charge",
    "guide.srbCol1": "Extension",
    "guide.srbCol2": "Rôle",
    "guide.srbCol3": "Notes de compatibilité",
    "guide.srbR1Role": "Document natif Sersif Board (<code>application/x-srb</code>)",
    "guide.srbR1Note": "Archive XML compressée gzip avec racine <code>&lt;sersifboard&gt;</code> ; format par défaut des nouveaux tableaux.",
    "guide.srbR2Role": "Arrière-plan PDF attaché",
    "guide.srbR2Note": "Enregistré automatiquement à côté du tableau lors de l’annotation d’une copie d’un PDF source.",
    "guide.srbR3Role": "Sauvegarde automatique et récupération",
    "guide.srbR3Note": "Généré automatiquement afin de préserver votre travail en cas d’interruption imprévue.",
    "guide.srbR4Role": "Modèle de page autonome",
    "guide.srbR4Note": "Modèle réutilisable d’arrière-plan et de mise en page (<code>application/x-srbt</code>) pour créer de nouveaux tableaux.",
    "guide.s4Heading": "4. Flux de travail et raccourcis essentiels",
    "guide.scCaption": "Actions courantes et raccourcis clavier",
    "guide.scCol1": "Action",
    "guide.scCol2": "Raccourci",
    "guide.scCol3": "Objectif",
    "guide.scR1Action": "Nouveau / Ouvrir / Enregistrer",
    "guide.scR1Purpose": "Créer, ouvrir et enregistrer des tableaux <code>.srb</code> (utilisez <kbd>Cmd</kbd> sur macOS).",
    "guide.scR2Action": "Annuler / Rétablir",
    "guide.scR2Purpose": "Revenir en arrière ou rétablir les tracés, modifications et suppressions.",
    "guide.scR3Action": "Stylo / Gomme / Surligneur",
    "guide.scR3Key": "Barre d’outils ou boutons du stylet",
    "guide.scR3Purpose": "Configurez les boutons du stylet dans les Paramètres pour basculer instantanément vers la gomme ou la sélection.",
    "guide.scR4Action": "Volet PDF partagé",
    "guide.scR4Key": "Panneau PDF Dock",
    "guide.scR4Purpose": "Gardez un sujet d’examen ou un manuel ouvert à côté du tableau et recadrez des zones directement sur la page.",
    "guide.scR5Action": "Changer de thème",
    "guide.scR5Key": "Paramètres → Apparence",
    "guide.scR5Purpose": "Choisissez Éclipse, Clair, Océan, Forêt, Sable ou Lavande avec aperçu en direct.",
    "build.title": "Architecture, compilation et licence | Sersif Board V1.0.0",
    "build.description": "Architecture technique C++23 et GTK3 de Sersif Board V1.0.0, compilation CMake/Ninja, suites GoogleTest et licence propriétaire Rida Sersif (Sersif Académie, 2026).",
    "build.badge": "Architecture technique et gouvernance · V1.0.0",
    "build.heading": "Architecture C++23, compilation et licence",
    "build.lead": "Sersif Board <code class=\"ltr-isolate\">V1.0.0</code> est développé en <span class=\"ltr-isolate\"><strong>C++23</strong></span> strict avec GTK3, Cairo, Poppler, QPDF, Lua, PortAudio et CMake + Ninja.",
    "build.s1Heading": "1. Compiler et installer localement",
    "build.s1Intro": "Configurez, compilez et installez dans un répertoire local <code>build/</code> afin que les thèmes, icônes et catalogues de traduction <code>.mo</code> soient chargés correctement :",
    "build.s1Cap": "Commandes standard CMake et Ninja en mode Release (C++23) :",
    "build.s2Heading": "2. Exécuter les tests unitaires et d’intégration",
    "build.s2Intro": "Activez GoogleTest avec <code>-DENABLE_GTEST=ON</code> pour compiler et lancer la suite de tests (vérification de mise à jour hors ligne, sérialisation <code>.srb</code>, validité des traductions et budget de taille binaire) :",
    "build.s2Cap": "Compilation et exécution de CTest :",
    "build.s3Heading": "3. Chaînes de compilation et dépendances",
    "build.winTitle": "Windows (MSYS2 UCRT64 et NSIS)",
    "build.winBody": "Utilisez le terminal <strong>MSYS2 UCRT64</strong> avec les paquets <code>mingw-w64-ucrt-x86_64-*</code> (GTK3, Poppler, QPDF, Lua, Ninja et NSIS), puis lancez <code>./windows-setup/package.sh</code> pour générer l’installateur haute résolution. Voir <code>readme/WindowsBuild.md</code>.",
    "build.linuxTitle": "Distributions Linux",
    "build.linuxBody": "Installez GTK3, Poppler-GLib, LibQPDF, LibZip, GtkSourceView 4, LibCurl, PortAudio et Gettext via votre gestionnaire de paquets. Voir <code>readme/LinuxBuild.md</code>.",
    "build.macTitle": "macOS",
    "build.macBody": "Compilez avec Homebrew ou JHBuild et empaquetez <code>SersifBoard.app</code> dans une image disque <code>.dmg</code>. Voir <code>readme/MacBuild.md</code>.",
    "build.s4Heading": "4. Paternité, gouvernance et licence propriétaire",
    "build.s4P1": "<strong>Sersif Board V1.0.0</strong> est un logiciel propriétaire à code source fermé — Copyright © 2026 <strong>Rida Sersif</strong> (<strong>Sersif Académie</strong>), Tous droits réservés.",
    "build.s4P2": "Les conditions complètes de licence propriétaire, de redistribution et de support sont documentées dans <code>LICENSE</code>, <code>AUTHORS</code>, <code>copyright.txt</code> et <code>debian/copyright</code>. Pour les versions officielles et le suivi des anomalies, utilisez le <a href=\"https://github.com/ridasersif/sersifBoard/issues\">système de tickets Sersif Board</a>.",
    "common.skip": "Aller au contenu principal",
    "nav.ariaLabel": "Navigation principale",
    "nav.menu": "Menu",
    "nav.overview": "Présentation",
    "nav.features": "Fonctions",
    "nav.themes": "Thèmes",
    "nav.downloads": "Télécharger",
    "nav.screenshots": "Captures",
    "nav.gettingStarted": "Guide",
    "nav.building": "Licence",
    "nav.releases": "Versions",
    "lang.groupAria": "Choix de la langue",
    "theme.toggleAria": "Changer le thème",
    "theme.dark": "Thème sombre",
    "theme.light": "Thème clair",
    "footer.copyright": "<strong>Sersif Board 1.0.0</strong> · © 2026 Rida Sersif (Sersif Académie) · Logiciel propriétaire",
    "footer.license": "Logiciel propriétaire à code fermé. Voir <code>LICENSE</code>, <code>AUTHORS</code> et <code>copyright.txt</code>.",
    "footer.repo": "GitHub",
    "footer.issues": "Signaler un bug",
    "index.title": "Sersif Board — Tableau blanc et studio PDF",
    "index.description": "Sersif Board 1.0.0 est un tableau blanc natif en C++23 et GTK3 pour écrire au stylet, annoter des PDF, tracer de la géométrie et rédiger des formules LaTeX. Créé par Rida Sersif (Sersif Académie, 2026).",
    "index.hero.meta": "Version 1.0.0 · Windows · macOS · Linux",
    "index.hero.heading": "Un tableau blanc rapide pour enseigner et étudier.",
    "index.hero.lead": "Écrivez au stylet, annotez vos PDF côte à côte, tracez des figures et des formules LaTeX, puis exportez des notes nettes.",
    "index.hero.ctaDownload": "Télécharger 1.0.0",
    "index.hero.ctaGuide": "Guide rapide",
    "index.hero.imgAlt": "Espace de travail Sersif Board 1.0.0 en thème Éclipse avec grille scientifique",
    "index.hero.imgCaption": "Sersif Board 1.0.0 en thème Éclipse avec grille scientifique et explorateur.",
    "index.features.heading": "Pensé pour de vrais cours",
    "index.features.intro": "Tout ce qu’il faut pour donner cours, résoudre des exercices et annoter des PDF dans une seule application native.",
    "index.spotlights.s1Title": "Volet PDF partagé et recadrage direct",
    "index.spotlights.s1Body": "Gardez un manuel ou un examen ouvert à côté du tableau. Recadrez un exercice ou un schéma pour l’envoyer sur la page, ou surlignez et copiez le texte PDF.",
    "index.spotlights.s1Cap": "Volet PDF partagé avec recadrage direct d’un exercice sur le tableau.",
    "index.spotlights.s2Title": "Interface complète en arabe (RTL), français, anglais et espagnol",
    "index.spotlights.s2Body": "Mise en page droite-à-gauche native pour les cours en arabe, avec traduction intégrale en français, anglais et espagnol dans tous les menus et réglages.",
    "index.spotlights.s2Cap": "Interface arabe native droite-à-gauche avec tableau noir.",
    "index.spotlights.s3Title": "Double page et papiers scientifiques",
    "index.spotlights.s3Body": "Affichez plusieurs pages côte à côte et changez d’arrière-plan entre lignes, quadrillage, points, grille isométrique 3D et tableau noir.",
    "index.spotlights.s3Cap": "Affichage double page avec papier ligné, tableau vert, grille 3D et papier pointillé.",
    "index.caps.c1Title": "Stylet et encre fluide",
    "index.caps.c1Body": "Stylos sensibles à la pression, surligneur, pointeur laser, stabilisateur de trait et modes de gomme pour Wacom, Huion et XP-Pen.",
    "index.caps.c2Title": "Géométrie et formes",
    "index.caps.c2Body": "Lignes, flèches, cercles, rectangles, courbes, magnétisme sur grille, équerre, compas et reconnaissance de formes.",
    "index.caps.c3Title": "Éditeur LaTeX intégré",
    "index.caps.c3Body": "Éditeur LaTeX redimensionnable avec coloration syntaxique et modèles personnalisables pour les formules mathématiques.",
    "index.caps.c4Title": "Fichiers natifs <code>.srb</code> et <code>.srbt</code>",
    "index.caps.c4Body": "Tableaux XML compressés avec PDF d’arrière-plan <code>.srb.bg.pdf</code>, modèles réutilisables, sauvegarde auto et récupération.",
    "index.caps.c5Title": "Onglets, explorateur et calques",
    "index.caps.c5Body": "Espace multi-onglets, panneau explorateur de projets, aperçus de pages, signets PDF et calques indépendants.",
    "index.caps.c6Title": "Notes audio synchronisées",
    "index.caps.c6Body": "Enregistrez et réécoutez vos explications vocales liées directement à vos annotations manuscrites.",
    "index.caps.c7Title": "Export PDF, SVG et PNG",
    "index.caps.c7Body": "Exportez tout le tableau ou une sélection de pages en PDF vectoriel, SVG ou PNG haute définition.",
    "index.caps.c8Title": "Barres d’outils et palettes",
    "index.caps.c8Body": "Barres configurables, packs d’icônes studio et palettes de couleurs <code>.gpl</code> personnalisées.",
    "index.caps.c9Title": "Rapidité native et extensions",
    "index.caps.c9Body": "Écrit en <span class=\"ltr-isolate\">C++23</span> et GTK3 (binaire < 6,5 Mo) avec scripts Lua et vérification intégrée des mises à jour.",
    "index.themeShowcase.heading": "Six thèmes intégrés",
    "index.themeShowcase.intro": "Basculez toute l’interface entre thèmes sombres, clairs et teintés en un clic.",
    "index.themeShowcase.tablistAria": "Thèmes Sersif Board",
    "themes.eclipse": "Éclipse",
    "themes.light": "Clair",
    "themes.ocean": "Océan",
    "themes.forest": "Forêt",
    "themes.sand": "Sable",
    "themes.lavender": "Lavande",
    "index.themeShowcase.capEclipse": "Thème sombre Éclipse avec papier millimétré scientifique.",
    "index.themeShowcase.capLight": "Thème clair avec grille isométrique 3D.",
    "index.themeShowcase.capOcean": "Thème Océan avec papier ligné et interface française.",
    "index.themeShowcase.capForest": "Thème Forêt avec tableau noir vert classique.",
    "index.themeShowcase.capSand": "Thème chaud Sable avec papier pointillé.",
    "index.themeShowcase.capLavender": "Thème Lavande avec tableau sombre pointillé.",
    "index.downloads.heading": "Télécharger Sersif Board 1.0.0",
    "index.downloads.intro": "Paquets natifs pour Windows, macOS et Linux.",
    "index.releaseBar.pill": "Version 1.0.0",
    "index.releaseBar.pillLive": "Version",
    "index.releaseBar.text": "Installateurs et archives portables pour Windows, macOS et Linux",
    "index.releaseBar.latestBtn": "Toutes les versions",
    "index.downloads.detectedOs": "Cet appareil",
    "index.downloads.winTitle": "Windows",
    "index.downloads.winDesc": "Installateur avec association .srb ou archive ZIP portable.",
    "index.downloads.winX64Setup": "x64 Installateur (.exe)",
    "index.downloads.winX64Portable": "x64 Portable (.zip)",
    "index.downloads.winArmSetup": "ARM64 Installateur (.exe)",
    "index.downloads.winArmPortable": "ARM64 Portable (.zip)",
    "index.downloads.winGuide": "Étapes d’installation",
    "index.downloads.macTitle": "macOS",
    "index.downloads.macDesc": "Image disque .dmg autonome avec rendu Retina.",
    "index.downloads.macArm": "Apple Silicon (.dmg)",
    "index.downloads.macX64": "Intel x64 (.dmg)",
    "index.downloads.macGuide": "Étapes d’installation",
    "index.downloads.linuxTitle": "Linux",
    "index.downloads.linuxDesc": "Paquets AppImage ainsi que .deb (Debian/Ubuntu) et .rpm (Fedora).",
    "index.downloads.linuxAppX64": "x86_64 AppImage",
    "index.downloads.linuxAppArm": "ARM64 AppImage",
    "index.downloads.linuxDeb": "Debian / Ubuntu (.deb)",
    "index.downloads.linuxRpm": "Fedora (.rpm)",
    "index.downloads.linuxGuide": "Étapes d’installation",
    "index.downloads.btnDownload": "Télécharger",
    "index.downloads.btnRelease": "Versions",
    "creator.avatarAlt": "Rida Sersif",
    "creator.name": "Rida Sersif",
    "creator.org": "Sersif Académie · 2026 · Code fermé",
    "creator.bio": "Sersif Board est développé et maintenu par Rida Sersif au sein de Sersif Académie. Tous droits réservés.",
    "lightbox.openAria": "Afficher la capture en plein écran",
    "lightbox.prev": "Précédent",
    "lightbox.next": "Suivant",
    "lightbox.close": "Fermer"
  },
  "ar": {
    "creator.rolePill": "المبتكر والمصمم المعماري الرئيسي",
    "creator.licensePill": "مغلق المصدر · جميع الحقوق محفوظة",
    "build.creatorOrg": "رضى سرسيف (Rida Sersif) · أكاديمية سرسيف (Sersif Académie) · 2026",
    "guide.title": "دليل البدء والتثبيت | Sersif Board V1.0.0",
    "guide.description": "شرح خطوة بخطوة لتثبيت Sersif Board V1.0.0 على ويندوز ولينكس وماك، وضبط التحديثات التلقائية، وصيغة .srb/.srbt، واختصارات لوحة المفاتيح.",
    "guide.badge": "توثيق المستخدم · V1.0.0",
    "guide.heading": "البدء باستخدام Sersif Board",
    "guide.lead": "ثبّت برنامج Sersif Board <code class=\"ltr-isolate\">V1.0.0</code> خطوة بخطوة على ويندوز أو لينكس أو ماك، واضبط التحديثات التلقائية، وأتقن سير عمل <code class=\"ltr-isolate\">.srb</code> و<code class=\"ltr-isolate\">.srbt</code>.",
    "guide.s1Heading": "1. خطوات التثبيت حسب نظام التشغيل",
    "guide.winTitle": "ويندوز (مثبّت NSIS والنسخة المحمولة ZIP)",
    "guide.winOptA": "الخيار أ — مثبّت NSIS (موصى به)",
    "guide.winA1": "حمّل الملف <code>sersif-board-1.0.0-windows-setup-AMD64.exe</code> (أو <code>ARM64.exe</code>) من <a href=\"https://github.com/ridasersif/sersifBoard/releases/tag/v1.0.0\" data-release-page-link>إصدارات GitHub</a>.",
    "guide.winA2": "انقر نقراً مزدوجاً على المثبّت واختر لغة المعالج (<strong>العربية</strong> أو <strong>Français</strong> أو <strong>English</strong>).",
    "guide.winA3": "حدّد التثبيت للمستخدم الحالي أو لجميع المستخدمين، وأبقِ ربط صيغ <code>.srb</code> و<code>.srbt</code> مفعّلاً ثم أكمل التثبيت.",
    "guide.winA4": "شغّل <strong>Sersif Board</strong> من قائمة ابدأ أو اختصار سطح المكتب.",
    "guide.winOptB": "الخيار ب — النسخة المحمولة ZIP دون تثبيت",
    "guide.winB1": "حمّل الأرشيف <code>sersif-board-1.0.0-windows-portable-AMD64.zip</code> (أو <code>ARM64.zip</code>).",
    "guide.winB2": "فكّ ضغط الأرشيف في أي مجلد أو وحدة تخزين USB وشغّل <code>bin\\SersifBoard.exe</code> مباشرة دون تعديل سجل النظام.",
    "guide.linuxTitle": "لينكس (AppImage وDEB وRPM)",
    "guide.linux1": "<strong>حزمة AppImage الشاملة (x86_64 / ARM64):</strong> حمّل <code>sersif-board-1.0.0-x86_64.AppImage</code> (أو <code>aarch64.AppImage</code>)، ثم امنحه صلاحية التنفيذ وشغّله:",
    "guide.linux2": "<strong>ديبيان / أوبونتو (<code>.deb</code>):</strong> ثبّت الحزمة المحمّلة مع معالجة الاعتماديات تلقائياً:",
    "guide.linux3": "<strong>فيدورا (<code>.rpm</code>):</strong> ثبّت عبر أداة DNF:",
    "guide.macTitle": "ماك (صورة القرص DMG)",
    "guide.mac1": "حمّل <code>sersif-board-1.0.0-macOS-ARM64.dmg</code> لأجهزة Apple Silicon (M1–M4) أو <code>sersif-board-1.0.0-macOS-X64.dmg</code> لأجهزة Intel.",
    "guide.mac2": "افتح ملف <code>.dmg</code> واسحب تطبيق <code>SersifBoard.app</code> إلى مجلد <strong>Applications</strong>.",
    "guide.mac3": "عند التشغيل الأول، إذا عرض نظام Gatekeeper تنبيهاً حول حزمة غير موقّعة، افتح <strong>إعدادات النظام ← الخصوصية والأمان ← الفتح على أي حال</strong>، أو نفّذ الأمر التالي:",
    "guide.s2Heading": "2. التحقق التلقائي واليدوي من التحديثات",
    "guide.s2Intro": "يستعلم Sersif Board عن صفحة إصدارات GitHub لمستودع <code>ridasersif/sersifBoard</code> عبر HTTPS في الخلفية دون إعاقة لوحة الرسم:",
    "guide.s2Li1": "<strong>الفحص عند بدء التشغيل:</strong> مفعّل افتراضياً. عند توفر إصدار مستقر أحدث، يظهر شريط تنبيه لطيف أعلى مساحة العمل مع زر <strong>فتح صفحة الإصدارات</strong>.",
    "guide.s2Li2": "<strong>الفحص اليدوي:</strong> اختر <strong>مساعدة ← التحقق من التحديثات...</strong> من شريط القوائم، أو افتح <strong>الإعدادات</strong> واضغط <strong>التحقق الآن</strong>.",
    "guide.s2Li3": "<strong>الخصوصية والتحكم:</strong> يمكنك إلغاء تحديد خيار <em>التحقق تلقائياً من التحديثات عند البدء</em> من الإعدادات في أي وقت.",
    "guide.s3Heading": "3. صيغة الملفات الأصلية <code>.srb</code> وقوالب <code>.srbt</code>",
    "guide.srbCaption": "امتدادات المستندات والملفات المرافقة المدعومة",
    "guide.srbCol1": "الامتداد",
    "guide.srbCol2": "الدور",
    "guide.srbCol3": "ملاحظات التوافق",
    "guide.srbR1Role": "مستند Sersif Board الأصلي (<code>application/x-srb</code>)",
    "guide.srbR1Note": "أرشيف XML مضغوط بـ gzip يستخدم العنصر الجذري <code>&lt;sersifboard&gt;</code>؛ الصيغة الافتراضية للسبورات الجديدة.",
    "guide.srbR2Role": "خلفية PDF مرفقة",
    "guide.srbR2Note": "يُحفظ تلقائياً بجانب ملف السبورة عند التعليق على نسخة من ملف PDF مصدري.",
    "guide.srbR3Role": "الحفظ التلقائي والاسترداد عند الأعطال",
    "guide.srbR3Note": "يُنشأ تلقائياً لضمان عدم ضياع عملك عند أي انقطاع مفاجئ.",
    "guide.srbR4Role": "قالب صفحة مستقل",
    "guide.srbR4Note": "قالب قابل لإعادة الاستخدام للخلفية والتخطيط (<code>application/x-srbt</code>) عند إنشاء سبورات جديدة.",
    "guide.s4Heading": "4. إجراءات العمل الأساسية واختصارات لوحة المفاتيح",
    "guide.scCaption": "الإجراءات الشائعة واختصارات لوحة المفاتيح",
    "guide.scCol1": "الإجراء",
    "guide.scCol2": "الاختصار",
    "guide.scCol3": "الغرض",
    "guide.scR1Action": "جديد / فتح / حفظ",
    "guide.scR1Purpose": "إنشاء وفتح وحفظ سبورات <code>.srb</code> (استخدم <kbd>Cmd</kbd> على نظام ماك).",
    "guide.scR2Action": "تراجع / إعادة",
    "guide.scR2Purpose": "التراجع عن الخطوات أو إعادتها للخطوط والتعديلات والمحو.",
    "guide.scR3Action": "القلم / الممحاة / التمييز",
    "guide.scR3Key": "شريط الأدوات أو أزرار القلم",
    "guide.scR3Purpose": "خصّص أزرار القلم اللوحي من الإعدادات للتبديل الفوري إلى الممحاة أو التحديد.",
    "guide.scR4Action": "لوحة PDF الجانبية",
    "guide.scR4Key": "لوحة PDF Dock في مساحة العمل",
    "guide.scR4Purpose": "أبقِ ورقة الامتحان أو الكتاب مفتوحة بجانب السبورة واقتطع الأجزاء مباشرة نحو لوحتك.",
    "guide.scR5Action": "تبديل سمة الاستوديو",
    "guide.scR5Key": "الإعدادات ← المظهر والواجهة",
    "guide.scR5Purpose": "اختر من بين سمات إكليبس أو الفاتح أو المحيط أو الغابة أو الرمال أو الخزامى مع معاينة فورية.",
    "build.title": "البنية التقنية والبناء والترخيص | Sersif Board V1.0.0",
    "build.description": "استعرض البنية التقنية لبرنامج Sersif Board V1.0.0 بلغة C++23 وGTK3، ومسار البناء عبر CMake وNinja، واختبارات GoogleTest، والترخيص الاحتكاري لرضى سرسيف (أكاديمية سرسيف، 2026).",
    "build.badge": "البنية التقنية والحوكمة · V1.0.0",
    "build.heading": "البنية التقنية C++23 والبناء والترخيص",
    "build.lead": "طُوّر Sersif Board <code class=\"ltr-isolate\">V1.0.0</code> وفق معيار <span class=\"ltr-isolate\"><strong>C++23</strong></span> الصارم بالاعتماد على GTK3 وCairo وPoppler وQPDF وLua وPortAudio ونظام البناء CMake + Ninja.",
    "build.s1Heading": "1. البناء والتثبيت محلياً",
    "build.s1Intro": "قم بتهيئة المشروع وبنائه وتثبيته محلياً داخل مجلد <code>build/</code> لضمان تحميل السمات والأيقونات وملفات الترجمة <code>.mo</code> بصورة سليمة:",
    "build.s1Cap": "أوامر البناء القياسية عبر CMake وNinja لإصدار Release (C++23):",
    "build.s2Heading": "2. تشغيل اختبارات الوحدة والتكامل",
    "build.s2Intro": "فعّل حزمة GoogleTest عبر الخيار <code>-DENABLE_GTEST=ON</code> لبناء وتشغيل اختبارات الوحدة وتكامل GTK (بما في ذلك فحص التحديثات دون إنترنت، وتسلسل <code>.srb</code>، وصحة الترجمات، وميزانية حجم الملف التنفيذي):",
    "build.s2Cap": "بناء وتنفيذ اختبارات CTest:",
    "build.s3Heading": "3. سلاسل الأدوات والاعتماديات حسب النظام",
    "build.winTitle": "ويندوز (MSYS2 UCRT64 وNSIS)",
    "build.winBody": "استخدم طرفية <strong>MSYS2 UCRT64</strong> مع حزم <code>mingw-w64-ucrt-x86_64-*</code> (GTK3 وPoppler وQPDF وLua وNinja وNSIS)، ثم نفّذ <code>./windows-setup/package.sh</code> لإنتاج المثبّت عالي الدقة. راجع <code>readme/WindowsBuild.md</code>.",
    "build.linuxTitle": "توزيعات لينكس",
    "build.linuxBody": "ثبّت حزم التطوير لـ GTK3 وPoppler-GLib وLibQPDF وLibZip وGtkSourceView 4 وLibCurl وPortAudio وGettext عبر مدير حزم التوزيعة. راجع <code>readme/LinuxBuild.md</code>.",
    "build.macTitle": "ماك (macOS)",
    "build.macBody": "ابنِ الاعتماديات عبر Homebrew أو JHBuild وحزّم تطبيق <code>SersifBoard.app</code> داخل ملف <code>.dmg</code> قابل للتوزيع. راجع <code>readme/MacBuild.md</code>.",
    "build.s4Heading": "4. حقوق التأليف والإشراف والترخيص مغلق المصدر",
    "build.s4P1": "<strong>Sersif Board V1.0.0</strong> برنامج احتكاري مغلق المصدر — جميع الحقوق محفوظة © 2026 <strong>رضى سرسيف (Rida Sersif)</strong> — <strong>أكاديمية سرسيف (Sersif Académie)</strong>.",
    "build.s4P2": "تُوثَّق جميع شروط الترخيص الاحتكاري وسياسة الدعم وإعادة التوزيع في ملفات <code>LICENSE</code> و<code>AUTHORS</code> و<code>copyright.txt</code> و<code>debian/copyright</code>. للإصدارات الرسمية والإبلاغ عن الأعطال، استخدم <a href=\"https://github.com/ridasersif/sersifBoard/issues\">متتبع المشكلات الرسمي لـ Sersif Board</a>.",
    "common.skip": "التخطي إلى المحتوى الرئيسي",
    "nav.ariaLabel": "التنقل الرئيسي",
    "nav.menu": "القائمة",
    "nav.overview": "الرئيسية",
    "nav.features": "الميزات",
    "nav.themes": "السمات",
    "nav.downloads": "التحميل",
    "nav.screenshots": "اللقطات",
    "nav.gettingStarted": "الدليل",
    "nav.building": "الترخيص",
    "nav.releases": "الإصدارات",
    "lang.groupAria": "اختيار اللغة",
    "theme.toggleAria": "تبديل المظهر",
    "theme.dark": "الوضع الداكن",
    "theme.light": "الوضع الفاتح",
    "footer.copyright": "<strong>Sersif Board 1.0.0</strong> · © 2026 رضا سرسيف (Sersif Académie) · برمجية مغلقة المصدر",
    "footer.license": "برمجية خاصة مغلقة المصدر. راجع <code>LICENSE</code> و<code>AUTHORS</code> و<code>copyright.txt</code>.",
    "footer.repo": "GitHub",
    "footer.issues": "الإبلاغ عن مشكلة",
    "index.title": "Sersif Board — سبورة مكتبية سريعة للتدريس والمذاكرة",
    "index.description": "Sersif Board 1.0.0 سبورة مكتبية مطوّرة بـ C++23 وGTK3 للكتابة بالقلم، والتعليق على PDF، وأدوات الهندسة، ومعادلات LaTeX. من تطوير رضا سرسيف (Sersif Académie، 2026).",
    "index.hero.meta": "الإصدار 1.0.0 · ويندوز · ماك · لينكس",
    "index.hero.heading": "سبورة مكتبية سريعة للتدريس والمذاكرة.",
    "index.hero.lead": "اكتب بالقلم الرقمي، علّق على ملفات PDF جنباً إلى جنب، ارسم الأشكال الهندسية ومعادلات LaTeX، وصدّر ملاحظاتك بدقة عالية.",
    "index.hero.ctaDownload": "تحميل 1.0.0",
    "index.hero.ctaGuide": "دليل سريع",
    "index.hero.imgAlt": "واجهة Sersif Board 1.0.0 بالسمة الداكنة إكليبس مع شبكة علمية والمستكشف",
    "index.hero.imgCaption": "واجهة Sersif Board 1.0.0 بالسمة الداكنة إكليبس مع سبورة مربعات ومستكشف المشاريع.",
    "index.features.heading": "مصمّمة لحصص التدريس الفعلية",
    "index.features.intro": "كل ما تحتاجه للشرح المباشر، وحل التمارين، والعمل على ملفات PDF في تطبيق مكتبي واحد خفيف وسريع.",
    "index.spotlights.s1Title": "لوحة PDF جانبية واقتصاص مباشر نحو السبورة",
    "index.spotlights.s1Body": "أبقِ الكتاب أو الامتحان مفتوحاً بجانب السبورة، واقتطع أي تمرين أو شكل مباشرةً إلى الصفحة، أو ظلّل وانسخ نصوص PDF بسهولة.",
    "index.spotlights.s1Cap": "لوحة PDF الجانبية مع اقتصاص تمرين مباشرةً نحو السبورة.",
    "index.spotlights.s2Title": "واجهة عربية أصيلة (RTL) مع الفرنسية والإنجليزية والإسبانية",
    "index.spotlights.s2Body": "تخطيط كامل من اليمين إلى اليسار للدروس العربية، إلى جانب ترجمة كاملة للفرنسية والإنجليزية والإسبانية في جميع القوائم والإعدادات.",
    "index.spotlights.s2Cap": "واجهة عربية أصيلة من اليمين إلى اليسار مع سبورة داكنة.",
    "index.spotlights.s3Title": "عرض صفحتين متجاورتين وخلفيات علمية متنوعة",
    "index.spotlights.s3Body": "اعرض أكثر من صفحة جنباً إلى جنب، وبدّل الخلفيات بين الورق المسطّر والمربعات والنقاط والشبكة الأيزومترية ثلاثية الأبعاد والسبورة السوداء والخضراء.",
    "index.spotlights.s3Cap": "عرض متجاور لصفحات بخلفيات مسطّرة وسبورة خضراء وشبكة ثلاثية الأبعاد وورق منقّط.",
    "index.caps.c1Title": "القلم الرقمي والحبر السلس",
    "index.caps.c1Body": "أقلام حساسة للضغط، وقلم تمييز، ومؤشر ليزر، ومثبّت للخط، وأوضاع ممحاة مرنة لألواح Wacom وHuion وXP-Pen.",
    "index.caps.c2Title": "أدوات الهندسة والأشكال الذكية",
    "index.caps.c2Body": "خطوط وأسهم ودوائر ومستطيلات ومنحنيات، والتقاط تلقائي للشبكة، وكوس وفرجار تفاعليان، وتعرّف تلقائي على الأشكال.",
    "index.caps.c3Title": "محرر معادلات LaTeX",
    "index.caps.c3Body": "محرر LaTeX مدمج قابل لتغيير الحجم مع تلوين الصياغة وقوالب مخصّصة لمعادلات الرياضيات والفيزياء.",
    "index.caps.c4Title": "ملفات <code>.srb</code> وقوالب <code>.srbt</code>",
    "index.caps.c4Body": "ملفات XML مضغوطة مع خلفيات PDF مرافقة <code>.srb.bg.pdf</code>، وقوالب قابلة لإعادة الاستخدام، وحفظ تلقائي واسترداد عند الأعطال.",
    "index.caps.c5Title": "التبويبات والمستكشف والطبقات",
    "index.caps.c5Body": "مساحة عمل متعددة التبويبات، ومستكشف مشاريع جانبي، ومعاينات للصفحات، وفهرس PDF، وطبقات رسم مستقلة.",
    "index.caps.c6Title": "ملاحظات صوتية متزامنة",
    "index.caps.c6Body": "سجّل شروحاتك الصوتية وأعد تشغيلها متزامنة مباشرةً مع ما تكتبه بخط اليد على الصفحة.",
    "index.caps.c7Title": "تصدير إلى PDF وSVG وPNG",
    "index.caps.c7Body": "صدّر السبورة كاملة أو صفحات مختارة إلى PDF متّجهي أو SVG أو صور PNG عالية الدقة من الواجهة أو سطر الأوامر.",
    "index.caps.c8Title": "أشرطة أدوات ولوحات ألوان مخصّصة",
    "index.caps.c8Body": "تخصيص كامل لأشرطة الأدوات، وحزم أيقونات واضحة، ولوحات ألوان <code>.gpl</code> للوصول السريع أثناء الشرح.",
    "index.caps.c9Title": "سرعة أصلية وإضافات",
    "index.caps.c9Body": "مطوّر بلغة <span class=\"ltr-isolate\">C++23</span> وGTK3 (ملف تنفيذي أقل من 6.5 ميجابايت) مع دعم إضافات Lua وفحص التحديثات.",
    "index.themeShowcase.heading": "ست سمات مدمجة",
    "index.themeShowcase.intro": "بدّل مظهر مساحة العمل بالكامل بين السمات الداكنة والفاتحة والملوّنة بنقرة واحدة.",
    "index.themeShowcase.tablistAria": "سمات Sersif Board",
    "themes.eclipse": "إكليبس",
    "themes.light": "فاتح",
    "themes.ocean": "المحيط",
    "themes.forest": "الغابة",
    "themes.sand": "الرمال",
    "themes.lavender": "الخزامى",
    "index.themeShowcase.capEclipse": "السمة الداكنة إكليبس مع شبكة علمية.",
    "index.themeShowcase.capLight": "السمة الفاتحة مع شبكة هندسية ثلاثية الأبعاد.",
    "index.themeShowcase.capOcean": "سمة المحيط مع ورق مسطّر وواجهة فرنسية.",
    "index.themeShowcase.capForest": "سمة الغابة مع سبورة طباشير خضراء كلاسيكية.",
    "index.themeShowcase.capSand": "سمة الرمال الدافئة مع ورق منقّط للملاحظات.",
    "index.themeShowcase.capLavender": "سمة الخزامى مع سبورة داكنة منقّطة.",
    "index.downloads.heading": "تحميل Sersif Board 1.0.0",
    "index.downloads.intro": "نسخ أصلية لأنظمة ويندوز وماك ولينكس.",
    "index.releaseBar.pill": "الإصدار 1.0.0",
    "index.releaseBar.pillLive": "الإصدار",
    "index.releaseBar.text": "مثبّتات ونسخ محمولة لأنظمة ويندوز وماك ولينكس",
    "index.releaseBar.latestBtn": "كل الإصدارات",
    "index.downloads.detectedOs": "جهازك الحالي",
    "index.downloads.winTitle": "ويندوز",
    "index.downloads.winDesc": "مثبّت مع ربط ملفات .srb أو نسخة محمولة ZIP.",
    "index.downloads.winX64Setup": "مثبّت x64 (.exe)",
    "index.downloads.winX64Portable": "نسخة محمولة x64 (.zip)",
    "index.downloads.winArmSetup": "مثبّت ARM64 (.exe)",
    "index.downloads.winArmPortable": "نسخة محمولة ARM64 (.zip)",
    "index.downloads.winGuide": "خطوات التثبيت",
    "index.downloads.macTitle": "ماك (macOS)",
    "index.downloads.macDesc": "ملف .dmg مستقل مع دعم شاشات Retina.",
    "index.downloads.macArm": "Apple Silicon (.dmg)",
    "index.downloads.macX64": "Intel x64 (.dmg)",
    "index.downloads.macGuide": "خطوات التثبيت",
    "index.downloads.linuxTitle": "لينكس",
    "index.downloads.linuxDesc": "حزم AppImage بالإضافة إلى .deb لديبيان/أوبونتو و.rpm لفيدورا.",
    "index.downloads.linuxAppX64": "x86_64 AppImage",
    "index.downloads.linuxAppArm": "ARM64 AppImage",
    "index.downloads.linuxDeb": "ديبيان / أوبونتو (.deb)",
    "index.downloads.linuxRpm": "فيدورا (.rpm)",
    "index.downloads.linuxGuide": "خطوات التثبيت",
    "index.downloads.btnDownload": "تحميل",
    "index.downloads.btnRelease": "الإصدارات",
    "creator.avatarAlt": "رضا سرسيف",
    "creator.name": "رضا سرسيف (Rida Sersif)",
    "creator.org": "Sersif Académie · 2026 · مغلق المصدر",
    "creator.bio": "تم تطوير وصيانة Sersif Board بواسطة رضا سرسيف ضمن Sersif Académie. جميع الحقوق محفوظة.",
    "lightbox.openAria": "عرض الصورة بالحجم الكامل",
    "lightbox.prev": "السابق",
    "lightbox.next": "التالي",
    "lightbox.close": "إغلاق"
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
      const systemScheme = window.matchMedia("(prefers-color-scheme: dark)").matches ? "dark" : "light";
      const stored = getStoredScheme();
      const currentRendered = stored ?? systemScheme;
      const targetScheme = currentRendered === "dark" ? "light" : "dark";

      try {
        if (targetScheme === systemScheme) {
          localStorage.removeItem(THEME_KEY);
          applyScheme(null);
          return;
        }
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
