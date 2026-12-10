; Sersif Board NSIS installation script for Windows
; Copyright (C) 2026 Rida Sersif (GNU GPLv2+ - see LICENSE & AUTHORS)

;--------------------------------
; Build-time defaults (overridable via makensis -D...)

!ifndef SCRIPT_DIR
  !define SCRIPT_DIR "."
!endif
!ifndef SERSIFBOARD_VERSION
  !define SERSIFBOARD_VERSION "1.0.0"
!endif
!ifndef SERSIFBOARD_VI_VERSION
  !define SERSIFBOARD_VI_VERSION "1.0.0.0"
!endif
!ifndef SETUP_DIR
  !define SETUP_DIR "${SCRIPT_DIR}\..\build\dist"
!endif
!ifndef OUTPUT_INSTALLER_FILE
  !define OUTPUT_INSTALLER_FILE "${SCRIPT_DIR}\..\build\SersifBoard-setup.exe"
!endif
!ifndef APP_ICON_FILE
  !define APP_ICON_FILE "${SCRIPT_DIR}\assets\sersifboard.ico"
!endif
!ifndef WIZARD_SIDEBAR_BMP
  !define WIZARD_SIDEBAR_BMP "${SCRIPT_DIR}\assets\wizard-sidebar.bmp"
!endif
!ifndef WIZARD_HEADER_BMP
  !define WIZARD_HEADER_BMP "${SCRIPT_DIR}\assets\wizard-header.bmp"
!endif

;--------------------------------
; NSIS setup & High-DPI directives

Unicode true
ManifestDPIAware true
SetCompressor /SOLID lzma

Name "Sersif Board ${SERSIFBOARD_VERSION}"
OutFile "${OUTPUT_INSTALLER_FILE}"
BrandingText "Sersif Board V${SERSIFBOARD_VERSION} — Rida Sersif (2026)"

; PE Version Information
VIProductVersion "${SERSIFBOARD_VI_VERSION}"
VIFileVersion "${SERSIFBOARD_VI_VERSION}"
VIAddVersionKey "ProductName" "Sersif Board"
VIAddVersionKey "FileDescription" "Sersif Board V${SERSIFBOARD_VERSION} Setup"
VIAddVersionKey "FileVersion" "${SERSIFBOARD_VERSION}"
VIAddVersionKey "ProductVersion" "${SERSIFBOARD_VERSION}"
VIAddVersionKey "CompanyName" "Rida Sersif"
VIAddVersionKey "LegalCopyright" "Copyright (C) 2026 Rida Sersif (GNU GPLv2+)"

;--------------------------------
; Includes

!include "MUI2.nsh"
!include "x64.nsh"
!include "FileFunc.nsh"
!include "nsDialogs.nsh"
!include "LogicLib.nsh"
!include "${SCRIPT_DIR}\FileAssociation.nsh"

; Options for MultiUser plugin (mixed-mode per-machine / per-user, 64-bit)
!define MULTIUSER_INSTALLMODE_INSTDIR "Sersif Board"
!define MULTIUSER_INSTALLMODE_INSTDIR_REGISTRY_KEY "Software\SersifBoard"
!define MULTIUSER_INSTALLMODE_INSTDIR_REGISTRY_VALUENAME "InstallDir"
!define MULTIUSER_INSTALLMODE_DEFAULT_REGISTRY_KEY "Software\SersifBoard"
!define MULTIUSER_INSTALLMODE_DEFAULT_REGISTRY_VALUENAME "InstallDir"

!define MULTIUSER_EXECUTIONLEVEL Highest
!define MULTIUSER_MUI
!define MULTIUSER_INSTALLMODE_COMMANDLINE
!define MULTIUSER_USE_PROGRAMFILES64
!include "MultiUser.nsh"

;--------------------------------
; Global Variables

Var StartMenuFolder

;--------------------------------
; Interface Settings (must precede MUI_PAGE_* and MUI_LANGUAGE)

!define MUI_ABORTWARNING
!define MUI_UNABORTWARNING

!define MUI_ICON "${APP_ICON_FILE}"
!define MUI_UNICON "${APP_ICON_FILE}"

!define MUI_BGCOLOR "FFFFFF"
!define MUI_TEXTCOLOR "000000"

!define MUI_HEADERIMAGE
!define MUI_HEADERIMAGE_RIGHT
!define MUI_HEADERIMAGE_BITMAP "${WIZARD_HEADER_BMP}"
!define MUI_HEADERIMAGE_UNBITMAP "${WIZARD_HEADER_BMP}"
!define MUI_HEADERIMAGE_BITMAP_STRETCH AspectFitHeight
!define MUI_HEADERIMAGE_UNBITMAP_STRETCH AspectFitHeight

!define MUI_WELCOMEFINISHPAGE_BITMAP "${WIZARD_SIDEBAR_BMP}"
!define MUI_UNWELCOMEFINISHPAGE_BITMAP "${WIZARD_SIDEBAR_BMP}"
!define MUI_WELCOMEFINISHPAGE_BITMAP_STRETCH AspectFitHeight
!define MUI_UNWELCOMEFINISHPAGE_BITMAP_STRETCH AspectFitHeight

; Language selection persistence
!define MUI_LANGDLL_REGISTRY_ROOT "SHCTX"
!define MUI_LANGDLL_REGISTRY_KEY "Software\SersifBoard"
!define MUI_LANGDLL_REGISTRY_VALUENAME "Installer Language"
!define MUI_LANGDLL_WINDOWTITLE "Sersif Board V${SERSIFBOARD_VERSION}"
!define MUI_LANGDLL_INFO "Please select a language / Choisissez une langue / اختر اللغة:"

;--------------------------------
; Pages (must be inserted BEFORE MUI_LANGUAGE macros)

!define MUI_WELCOMEPAGE_TITLE_3LINES
!define MUI_WELCOMEPAGE_TITLE "$(STR_WELCOME_TITLE)"
!define MUI_WELCOMEPAGE_TEXT "$(STR_WELCOME_TEXT)"
!insertmacro MUI_PAGE_WELCOME

!insertmacro MUI_PAGE_LICENSE "${SCRIPT_DIR}\..\LICENSE"
!insertmacro MULTIUSER_PAGE_INSTALLMODE
!insertmacro MUI_PAGE_COMPONENTS

!define MUI_PAGE_CUSTOMFUNCTION_LEAVE OnDirectoryLeave
!insertmacro MUI_PAGE_DIRECTORY

; Start Menu Folder Page Configuration
!define MUI_STARTMENUPAGE_REGISTRY_ROOT "SHCTX"
!define MUI_STARTMENUPAGE_REGISTRY_KEY "Software\SersifBoard"
!define MUI_STARTMENUPAGE_REGISTRY_VALUENAME "StartMenuEntry"
!define MUI_STARTMENUPAGE_DEFAULTFOLDER "Sersif Board"
!insertmacro MUI_PAGE_STARTMENU Application $StartMenuFolder

!insertmacro MUI_PAGE_INSTFILES

!define MUI_FINISHPAGE_TITLE_3LINES
!define MUI_FINISHPAGE_TITLE "$(STR_FINISH_TITLE)"
!define MUI_FINISHPAGE_TEXT "$(STR_FINISH_TEXT)"
!define MUI_FINISHPAGE_RUN "$INSTDIR\bin\SersifBoard-wrapper.exe"
!define MUI_FINISHPAGE_RUN_TEXT "$(STR_FINISH_RUN)"
!define MUI_FINISHPAGE_LINK "$(STR_FINISH_LINK)"
!define MUI_FINISHPAGE_LINK_LOCATION "https://ridasersif.github.io/sersifBoard/"
!define MUI_FINISHPAGE_LINK_COLOR "0066CC"
!insertmacro MUI_PAGE_FINISH

!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_UNPAGE_FINISH

;--------------------------------
; Languages (must follow all MUI_[UN]PAGE_* macros)

!insertmacro MUI_LANGUAGE "English"
!insertmacro MUI_LANGUAGE "French"
!insertmacro MUI_LANGUAGE "Arabic"
!insertmacro MUI_RESERVEFILE_LANGDLL

;--------------------------------
; Multilingual Strings (English, French, Arabic)

LangString STR_WELCOME_TITLE ${LANG_ENGLISH} "Welcome to Sersif Board V${SERSIFBOARD_VERSION}"
LangString STR_WELCOME_TITLE ${LANG_FRENCH} "Bienvenue dans Sersif Board V${SERSIFBOARD_VERSION}"
LangString STR_WELCOME_TITLE ${LANG_ARABIC} "مرحبًا بكم في مثبّت Sersif Board V${SERSIFBOARD_VERSION}"

LangString STR_WELCOME_TEXT ${LANG_ENGLISH} "Developed by Rida Sersif (2026).$\r$\n$\r$\nThis wizard installs Sersif Board V${SERSIFBOARD_VERSION}, the interactive whiteboard and scientific teaching studio featuring native .srb boards, 6 studio themes, split PDF dock, and precision stylus ink.$\r$\n$\r$\n$_CLICK"
LangString STR_WELCOME_TEXT ${LANG_FRENCH} "Développé par Rida Sersif (2026).$\r$\n$\r$\nCet assistant installe Sersif Board V${SERSIFBOARD_VERSION}, le tableau blanc interactif et studio d'enseignement scientifique doté du format natif .srb, de 6 thèmes studio, du dock PDF scindé et de l'encre de précision.$\r$\n$\r$\n$_CLICK"
LangString STR_WELCOME_TEXT ${LANG_ARABIC} "من تطوير رضا سرسيف (Rida Sersif - 2026).$\r$\n$\r$\nيرشدكم هذا المعالج لتثبيت Sersif Board V${SERSIFBOARD_VERSION}، السبورة التفاعلية واستوديو التدريس العلمي بصيغة .srb الأصلية، و6 سمات احترافية، ومنصة PDF المنقسمة، وحبر القلم الدقيق.$\r$\n$\r$\n$_CLICK"

LangString STR_FINISH_TITLE ${LANG_ENGLISH} "Sersif Board V${SERSIFBOARD_VERSION} Installed"
LangString STR_FINISH_TITLE ${LANG_FRENCH} "Sersif Board V${SERSIFBOARD_VERSION} installé"
LangString STR_FINISH_TITLE ${LANG_ARABIC} "تم تثبيت Sersif Board V${SERSIFBOARD_VERSION} بنجاح"

LangString STR_FINISH_TEXT ${LANG_ENGLISH} "Sersif Board V${SERSIFBOARD_VERSION} by Rida Sersif (2026) has been installed on your computer.$\r$\n$\r$\nClick Finish to close this setup wizard."
LangString STR_FINISH_TEXT ${LANG_FRENCH} "Sersif Board V${SERSIFBOARD_VERSION} par Rida Sersif (2026) a été installé sur votre ordinateur.$\r$\n$\r$\nCliquez sur Fermer pour quitter cet assistant."
LangString STR_FINISH_TEXT ${LANG_ARABIC} "تم تثبيت Sersif Board V${SERSIFBOARD_VERSION} (تطوير Rida Sersif - 2026) على جهازكم.$\r$\n$\r$\nاضغطوا على إنهاء لإغلاق معالج التثبيت."

LangString STR_FINISH_RUN ${LANG_ENGLISH} "&Launch Sersif Board"
LangString STR_FINISH_RUN ${LANG_FRENCH} "&Lancer Sersif Board"
LangString STR_FINISH_RUN ${LANG_ARABIC} "&تشغيل Sersif Board"

LangString STR_FINISH_LINK ${LANG_ENGLISH} "Visit Sersif Board Website"
LangString STR_FINISH_LINK ${LANG_FRENCH} "Visiter le site officiel de Sersif Board"
LangString STR_FINISH_LINK ${LANG_ARABIC} "زيارة الموقع الرسمي لـ Sersif Board"

LangString STR_REQUIRE_X64 ${LANG_ENGLISH} "Sersif Board requires 64-bit Windows."
LangString STR_REQUIRE_X64 ${LANG_FRENCH} "Sersif Board nécessite Windows 64 bits."
LangString STR_REQUIRE_X64 ${LANG_ARABIC} "يتطلب برنامج Sersif Board نظام ويندوز 64 بت."

LangString STR_DIR_NOT_EMPTY ${LANG_ENGLISH} "The folder $INSTDIR is not empty.$\r$\nDo you want to continue using this folder?"
LangString STR_DIR_NOT_EMPTY ${LANG_FRENCH} "Le dossier $INSTDIR n'est pas vide.$\r$\nVoulez-vous continuer avec ce dossier ?"
LangString STR_DIR_NOT_EMPTY ${LANG_ARABIC} "المجلد $INSTDIR غير فارغ.$\r$\nهل تريدون المتابعة باستخدام هذا المجلد؟"

LangString STR_REMOVING_PREVIOUS ${LANG_ENGLISH} "Removing previous version located at"
LangString STR_REMOVING_PREVIOUS ${LANG_FRENCH} "Suppression de la version précédente située dans"
LangString STR_REMOVING_PREVIOUS ${LANG_ARABIC} "إزالة الإصدار السابق الموجود في"

LangString STR_SEC_CORE ${LANG_ENGLISH} "Sersif Board V${SERSIFBOARD_VERSION}"
LangString STR_SEC_CORE ${LANG_FRENCH} "Sersif Board V${SERSIFBOARD_VERSION}"
LangString STR_SEC_CORE ${LANG_ARABIC} "Sersif Board V${SERSIFBOARD_VERSION}"

LangString STR_SEC_DESKTOP ${LANG_ENGLISH} "Desktop Shortcut"
LangString STR_SEC_DESKTOP ${LANG_FRENCH} "Raccourci sur le Bureau"
LangString STR_SEC_DESKTOP ${LANG_ARABIC} "اختصار على سطح المكتب"

LangString STR_SEC_SRB ${LANG_ENGLISH} "Associate .srb files with Sersif Board"
LangString STR_SEC_SRB ${LANG_FRENCH} "Associer les fichiers .srb à Sersif Board"
LangString STR_SEC_SRB ${LANG_ARABIC} "ربط ملفات .srb ببرنامج Sersif Board"

LangString STR_SEC_XOPP ${LANG_ENGLISH} "Associate .xopp files with Sersif Board"
LangString STR_SEC_XOPP ${LANG_FRENCH} "Associer les fichiers .xopp à Sersif Board"
LangString STR_SEC_XOPP ${LANG_ARABIC} "ربط ملفات .xopp ببرنامج Sersif Board"

LangString STR_SEC_XOPT ${LANG_ENGLISH} "Associate .xopt files with Sersif Board"
LangString STR_SEC_XOPT ${LANG_FRENCH} "Associer les fichiers .xopt à Sersif Board"
LangString STR_SEC_XOPT ${LANG_ARABIC} "ربط ملفات .xopt ببرنامج Sersif Board"

LangString STR_SEC_XOJ ${LANG_ENGLISH} "Associate .xoj files with Sersif Board"
LangString STR_SEC_XOJ ${LANG_FRENCH} "Associer les fichiers .xoj à Sersif Board"
LangString STR_SEC_XOJ ${LANG_ARABIC} "ربط ملفات .xoj ببرنامج Sersif Board"

LangString DESC_SecSersifBoard ${LANG_ENGLISH} "Core Sersif Board V${SERSIFBOARD_VERSION} application, runtime libraries, themes, and studio tools."
LangString DESC_SecSersifBoard ${LANG_FRENCH} "Application principale Sersif Board V${SERSIFBOARD_VERSION}, bibliothèques, thèmes et outils studio."
LangString DESC_SecSersifBoard ${LANG_ARABIC} "البرنامج الأساسي Sersif Board V${SERSIFBOARD_VERSION} والمكتبات والسمات وأدوات الاستوديو."

LangString DESC_SecDesktopShortcut ${LANG_ENGLISH} "Create a Sersif Board shortcut on the Desktop."
LangString DESC_SecDesktopShortcut ${LANG_FRENCH} "Créer un raccourci Sersif Board sur le Bureau."
LangString DESC_SecDesktopShortcut ${LANG_ARABIC} "إنشاء اختصار لبرنامج Sersif Board على سطح المكتب."

LangString DESC_SecFileSrb ${LANG_ENGLISH} "Open native .srb interactive board files with Sersif Board."
LangString DESC_SecFileSrb ${LANG_FRENCH} "Ouvrir les fichiers natifs .srb avec Sersif Board."
LangString DESC_SecFileSrb ${LANG_ARABIC} "فتح ملفات السبورة التفاعلية الأصلية .srb بواسطة Sersif Board."

LangString DESC_SecFileXopp ${LANG_ENGLISH} "Open .xopp document files with Sersif Board."
LangString DESC_SecFileXopp ${LANG_FRENCH} "Ouvrir les documents .xopp avec Sersif Board."
LangString DESC_SecFileXopp ${LANG_ARABIC} "فتح مستندات .xopp بواسطة Sersif Board."

LangString DESC_SecFileXopt ${LANG_ENGLISH} "Open .xopt template files with Sersif Board."
LangString DESC_SecFileXopt ${LANG_FRENCH} "Ouvrir les modèles .xopt avec Sersif Board."
LangString DESC_SecFileXopt ${LANG_ARABIC} "فتح قوالب .xopt بواسطة Sersif Board."

LangString DESC_SecFileXoj ${LANG_ENGLISH} "Open legacy .xoj files with Sersif Board."
LangString DESC_SecFileXoj ${LANG_FRENCH} "Ouvrir les anciens fichiers .xoj avec Sersif Board."
LangString DESC_SecFileXoj ${LANG_ARABIC} "فتح ملفات .xoj القديمة بواسطة Sersif Board."

LangString STR_VERB_EDIT ${LANG_ENGLISH} "Edit with Sersif Board"
LangString STR_VERB_EDIT ${LANG_FRENCH} "Modifier avec Sersif Board"
LangString STR_VERB_EDIT ${LANG_ARABIC} "تحرير بواسطة Sersif Board"

LangString STR_DESC_FILE ${LANG_ENGLISH} "Sersif Board document"
LangString STR_DESC_FILE ${LANG_FRENCH} "Document Sersif Board"
LangString STR_DESC_FILE ${LANG_ARABIC} "مستند Sersif Board"

LangString STR_DESC_TEMPLATE ${LANG_ENGLISH} "Sersif Board template"
LangString STR_DESC_TEMPLATE ${LANG_FRENCH} "Modèle Sersif Board"
LangString STR_DESC_TEMPLATE ${LANG_ARABIC} "قالب Sersif Board"

LangString STR_DESC_XOJ ${LANG_ENGLISH} "Legacy .xoj document"
LangString STR_DESC_XOJ ${LANG_FRENCH} "Ancien document .xoj"
LangString STR_DESC_XOJ ${LANG_ARABIC} "مستند .xoj قديم"

LangString STR_DESC_PDF ${LANG_ENGLISH} "PDF document"
LangString STR_DESC_PDF ${LANG_FRENCH} "Document PDF"
LangString STR_DESC_PDF ${LANG_ARABIC} "مستند PDF"

;--------------------------------
; Initialization (must follow MUI_LANGUAGE macros)

Function .onInit
	${If} ${RunningX64}
		SetRegView 64
	${Else}
		MessageBox MB_OK|MB_ICONSTOP "$(STR_REQUIRE_X64)"
		Abort
	${EndIf}

	!insertmacro MULTIUSER_INIT
	!insertmacro MUI_LANGDLL_DISPLAY
FunctionEnd

Function un.onInit
	${If} ${RunningX64}
		SetRegView 64
	${Else}
		MessageBox MB_OK|MB_ICONSTOP "$(STR_REQUIRE_X64)"
		Abort
	${EndIf}

	!insertmacro MULTIUSER_UNINIT
	!insertmacro MUI_UNGETLANGUAGE
FunctionEnd

;--------------------------------
; Directory Validation Callbacks

Function OnDirectoryLeave
	${IfNot} ${FileExists} "$INSTDIR\*.*"
		Return
	${EndIf}

	; Initialize Flag: 1 = Empty, 0 = Not Empty
	StrCpy $1 1
	FindFirst $2 $3 "$INSTDIR\*.*"
	${If} $2 == ""
		Return
	${EndIf}

	${Do}
		${If} $3 != "."
		${AndIf} $3 != ".."
			StrCpy $1 0
			${Break}
		${EndIf}
		ClearErrors
		FindNext $2 $3
		${If} ${Errors}
			${Break}
		${EndIf}
	${Loop}
	FindClose $2

	${If} $1 == 0
		MessageBox MB_ICONEXCLAMATION|MB_YESNO|MB_DEFBUTTON2 \
			"$(STR_DIR_NOT_EMPTY)" \
			IDYES ignore
		Abort
		ignore:
	${EndIf}
FunctionEnd

Function .onVerifyInstDir
	${GetFileName} $INSTDIR $0
	${If} $0 != "Sersif Board"
		StrCpy $INSTDIR "$INSTDIR\Sersif Board"
	${EndIf}
FunctionEnd

;-------------------------------
; File association macros
; see https://learn.microsoft.com/en-us/windows/win32/shell/fa-file-types#registering-a-file-type

!macro SetDefaultExt EXT PROGID
	WriteRegStr SHCTX "Software\Classes\${EXT}" "" "${PROGID}"
!macroend

!macro RegisterExt EXT PROGID
	WriteRegStr SHCTX "Software\Classes\${EXT}\OpenWithProgIds" "${PROGID}" ""
	WriteRegStr SHCTX "Software\Classes\Applications\SersifBoard.exe\SupportedTypes" "${EXT}" ""
!macroend

!macro AddProgId PROGID CMD DESC
	WriteRegStr SHCTX "Software\Classes\${PROGID}" "" "${DESC}"
	WriteRegStr SHCTX "Software\Classes\${PROGID}\DefaultIcon" "" '"${CMD}",0'
	WriteRegStr SHCTX "Software\Classes\${PROGID}\shell" "" "open"
	WriteRegStr SHCTX "Software\Classes\${PROGID}\shell\open\command" "" '"${CMD}" "%1"'
	WriteRegStr SHCTX "Software\Classes\${PROGID}\shell\edit" "" "$(STR_VERB_EDIT)"
	WriteRegStr SHCTX "Software\Classes\${PROGID}\shell\edit\command" "" '"${CMD}" "%1"'
!macroend

!macro DeleteProgId PROGID
	DeleteRegKey SHCTX "Software\Classes\${PROGID}"
!macroend

!define SHCNE_CREATE 0x2
!define SHCNE_DELETE 0x4
!define SHCNF_PATH 0x1
!define SHCNF_FLUSH 0x1000

!macro RefreshShellIconCreate FILEPATH
	DetailPrint "Refreshing shell icon create ${FILEPATH}"
	System::Call 'shell32::SHChangeNotify(i ${SHCNE_CREATE}, i ${SHCNF_FLUSH} | ${SHCNF_PATH}, w "${FILEPATH}", i 0)'
!macroend

!macro RefreshShellIconDelete FILEPATH
	DetailPrint "Refreshing shell icon delete ${FILEPATH}"
	System::Call 'shell32::SHChangeNotify(i ${SHCNE_DELETE}, i ${SHCNF_FLUSH} | ${SHCNF_PATH}, w "${FILEPATH}", i 0)'
!macroend

;-------------------------------
; Uninstall previous version (hidden section runs first)

Section "" SecUninstallPrevious
	ReadRegStr $R0 SHCTX "Software\SersifBoard" "InstallDir"
	${If} $R0 == ""
		ReadRegStr $R0 SHCTX "Software\SersifBoard" ""
	${EndIf}
	${If} $R0 != ""
		StrCpy $R1 $R0 1
		${If} $R1 == '"'
			StrCpy $R0 $R0 "" 1
		${EndIf}
		StrCpy $R1 $R0 1 -1
		${If} $R1 == '"'
			StrCpy $R0 $R0 -1
		${EndIf}
		${If} ${FileExists} "$R0\Uninstall.exe"
			DetailPrint "$(STR_REMOVING_PREVIOUS) $R0"
			ExecWait '"$R0\Uninstall.exe" /S _?=$R0'
		${EndIf}
	${EndIf}
SectionEnd

;-------------------------------
; Installer Sections

Section "$(STR_SEC_CORE)" SecSersifBoard
	SectionIn RO

	SetOutPath "$INSTDIR"

	; Files to put into the setup
	File /r "${SETUP_DIR}\*"

	; Persist selected installer language
	!insertmacro MUI_LANGDLL_SAVELANGUAGE

	; Set install information
	WriteRegStr SHCTX "Software\SersifBoard" "" '"$INSTDIR"'
	WriteRegStr SHCTX "Software\SersifBoard" "InstallDir" "$INSTDIR"

	; Set program information
	WriteRegStr SHCTX "Software\Classes\Applications\SersifBoard.exe" "" '"$INSTDIR\bin\SersifBoard-wrapper.exe"'
	WriteRegStr SHCTX "Software\Classes\Applications\SersifBoard.exe" "FriendlyAppName" "Sersif Board"
	WriteRegExpandStr SHCTX "Software\Classes\Applications\SersifBoard.exe" "DefaultIcon" '"$INSTDIR\bin\SersifBoard-wrapper.exe",0'
	WriteRegStr SHCTX "Software\Microsoft\Windows\CurrentVersion\App Paths\SersifBoard.exe" "" '"$INSTDIR\bin\SersifBoard-wrapper.exe"'

	; Add file type information
	!insertmacro RegisterExt ".srb" "SersifBoard.File"
	!insertmacro RegisterExt ".xopp" "SersifBoard.File"
	!insertmacro RegisterExt ".xopt" "SersifBoard.Template"
	!insertmacro RegisterExt ".xoj" "SersifBoard.Xoj"
	!insertmacro RegisterExt ".pdf" "SersifBoard.AnnotatePdf"
	push $R0
	StrCpy $R0 "$INSTDIR\bin\SersifBoard-wrapper.exe"
	!insertmacro AddProgId "SersifBoard.File" "$R0" "$(STR_DESC_FILE)"
	!insertmacro AddProgId "SersifBoard.Template" "$R0" "$(STR_DESC_TEMPLATE)"
	!insertmacro AddProgId "SersifBoard.Xoj" "$R0" "$(STR_DESC_XOJ)"
	!insertmacro AddProgId "SersifBoard.AnnotatePdf" "$R0" "$(STR_DESC_PDF)"
	pop $R0

	; Create uninstaller and compute EstimatedSize (KB)
	WriteUninstaller "$INSTDIR\Uninstall.exe"
	${GetSize} "$INSTDIR" "/S=0K" $0 $1 $2
	IntFmt $0 "0x%08X" $0

	; Add uninstall entry
	WriteRegStr SHCTX "Software\Microsoft\Windows\CurrentVersion\Uninstall\SersifBoard" "DisplayIcon" '"$INSTDIR\bin\SersifBoard-wrapper.exe"'
	WriteRegStr SHCTX "Software\Microsoft\Windows\CurrentVersion\Uninstall\SersifBoard" "DisplayName" "Sersif Board"
	WriteRegStr SHCTX "Software\Microsoft\Windows\CurrentVersion\Uninstall\SersifBoard" "DisplayVersion" "${SERSIFBOARD_VERSION}"
	WriteRegStr SHCTX "Software\Microsoft\Windows\CurrentVersion\Uninstall\SersifBoard" "Publisher" "Rida Sersif"
	WriteRegStr SHCTX "Software\Microsoft\Windows\CurrentVersion\Uninstall\SersifBoard" "URLInfoAbout" "https://taalim.sersifacademie.ma"
	WriteRegStr SHCTX "Software\Microsoft\Windows\CurrentVersion\Uninstall\SersifBoard" "InstallLocation" '"$INSTDIR"'
	WriteRegStr SHCTX "Software\Microsoft\Windows\CurrentVersion\Uninstall\SersifBoard" "UninstallString" '"$INSTDIR\Uninstall.exe"'
	WriteRegDWORD SHCTX "Software\Microsoft\Windows\CurrentVersion\Uninstall\SersifBoard" "EstimatedSize" "$0"
	WriteRegDWORD SHCTX "Software\Microsoft\Windows\CurrentVersion\Uninstall\SersifBoard" "NoModify" 1
	WriteRegDWORD SHCTX "Software\Microsoft\Windows\CurrentVersion\Uninstall\SersifBoard" "NoRepair" 1

	!insertmacro MUI_STARTMENU_WRITE_BEGIN Application
		CreateDirectory "$SMPROGRAMS\$StartMenuFolder"
		CreateShortcut "$SMPROGRAMS\$StartMenuFolder\Sersif Board.lnk" '"$INSTDIR\bin\SersifBoard-wrapper.exe"' "" "$INSTDIR\bin\SersifBoard-wrapper.exe" 0
		CreateShortcut "$SMPROGRAMS\$StartMenuFolder\Uninstall.lnk" '"$INSTDIR\Uninstall.exe"'
		!insertmacro RefreshShellIconCreate "$SMPROGRAMS\$StartMenuFolder\Sersif Board.lnk"
	!insertmacro MUI_STARTMENU_WRITE_END

	!insertmacro RefreshShellIcons
SectionEnd

Section "$(STR_SEC_DESKTOP)" SecDesktopShortcut
	CreateShortcut "$DESKTOP\Sersif Board.lnk" "$INSTDIR\bin\SersifBoard-wrapper.exe" "" "$INSTDIR\bin\SersifBoard-wrapper.exe" 0
	!insertmacro RefreshShellIconCreate "$DESKTOP\Sersif Board.lnk"
SectionEnd

Section "$(STR_SEC_SRB)" SecFileSrb
	!insertmacro SetDefaultExt ".srb" "SersifBoard.File"
SectionEnd

Section "$(STR_SEC_XOPP)" SecFileXopp
	!insertmacro SetDefaultExt ".xopp" "SersifBoard.File"
SectionEnd

Section "$(STR_SEC_XOPT)" SecFileXopt
	!insertmacro SetDefaultExt ".xopt" "SersifBoard.Template"
SectionEnd

Section "$(STR_SEC_XOJ)" SecFileXoj
	!insertmacro SetDefaultExt ".xoj" "SersifBoard.Xoj"
SectionEnd

;--------------------------------
; Component Descriptions

!insertmacro MUI_FUNCTION_DESCRIPTION_BEGIN
	!insertmacro MUI_DESCRIPTION_TEXT ${SecSersifBoard} $(DESC_SecSersifBoard)
	!insertmacro MUI_DESCRIPTION_TEXT ${SecDesktopShortcut} $(DESC_SecDesktopShortcut)
	!insertmacro MUI_DESCRIPTION_TEXT ${SecFileSrb} $(DESC_SecFileSrb)
	!insertmacro MUI_DESCRIPTION_TEXT ${SecFileXopp} $(DESC_SecFileXopp)
	!insertmacro MUI_DESCRIPTION_TEXT ${SecFileXopt} $(DESC_SecFileXopt)
	!insertmacro MUI_DESCRIPTION_TEXT ${SecFileXoj} $(DESC_SecFileXoj)
!insertmacro MUI_FUNCTION_DESCRIPTION_END

;--------------------------------
; Uninstaller

Section "Uninstall"
	SetRegView 64

	ReadRegStr $0 HKCU "Software\SersifBoard" ""
	${If} $0 == ""
		SetShellVarContext all
	${Else}
		SetShellVarContext current
	${EndIf}

	; Read Start Menu folder BEFORE deleting Software\SersifBoard registry key
	!insertmacro MUI_STARTMENU_GETFOLDER Application $StartMenuFolder

	; Remove registry keys
	DeleteRegKey SHCTX "Software\SersifBoard"
	DeleteRegKey SHCTX "Software\Classes\Applications\SersifBoard.exe"
	DeleteRegKey SHCTX "Software\Microsoft\Windows\CurrentVersion\App Paths\SersifBoard.exe"
	DeleteRegKey SHCTX "Software\Microsoft\Windows\CurrentVersion\Uninstall\SersifBoard"

	!insertmacro DeleteProgId "SersifBoard.File"
	!insertmacro DeleteProgId "SersifBoard.Template"
	!insertmacro DeleteProgId "SersifBoard.Xoj"
	!insertmacro DeleteProgId "SersifBoard.AnnotatePdf"

	; Clean up Desktop shortcut if present
	${If} ${FileExists} "$DESKTOP\Sersif Board.lnk"
		Delete "$DESKTOP\Sersif Board.lnk"
		!insertmacro RefreshShellIconDelete "$DESKTOP\Sersif Board.lnk"
	${EndIf}

	; Clean up Start Menu shortcuts
	${If} $StartMenuFolder != ""
		Delete "$SMPROGRAMS\$StartMenuFolder\Sersif Board.lnk"
		Delete "$SMPROGRAMS\$StartMenuFolder\Uninstall.lnk"
		RMDir "$SMPROGRAMS\$StartMenuFolder"
		!insertmacro RefreshShellIconDelete "$SMPROGRAMS\$StartMenuFolder\Sersif Board.lnk"
	${EndIf}

	; Remove installed files
	RMDir /r "$INSTDIR\bin"
	RMDir /r "$INSTDIR\etc"
	RMDir /r "$INSTDIR\lib"
	RMDir /r "$INSTDIR\share"
	RMDir /r "$INSTDIR\ui"
	Delete "$INSTDIR\Uninstall.exe"
	RMDir "$INSTDIR"

	!insertmacro RefreshShellIcons
SectionEnd
