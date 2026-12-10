/*
 * Sersif Board
 *
 * Regression unit tests for preserved Sersif Board features:
 * - 6 studio themes (eclipse, light, ocean, forest, sand, lavender)
 * - 161+ unified emoji icons under ui/icons/hicolor/
 * - .srb / .xopp / .xoj load & save roundtrip compatibility
 * - Arabic translation catalog (po/ar.po & sersif-board.mo)
 * - Release binary size check (<= 20 MB, skipped only before Release build exists)
 *
 * @license GNU GPLv2 or later
 */

#include <array>
#include <cstdint>
#include <fstream>
#include <set>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include <config-test.h>
#include <config.h>
#include <gtest/gtest.h>

#include "control/settings/Settings.h"
#include "control/settings/SettingsEnums.h"
#include "control/srbfile/LoadHandler.h"
#include "control/srbfile/SaveHandler.h"
#include "control/srbfile/SrbExportHandler.h"
#include "model/Document.h"
#include "model/Element.h"
#include "model/Layer.h"
#include "model/PageRef.h"
#include "model/SrbPage.h"
#include "model/Stroke.h"
#include "util/GzInputStream.h"
#include "util/PathUtil.h"
#include "util/StringUtils.h"

#include "filesystem.h"

namespace {

struct TempFileCleanup {
    fs::path path;
    ~TempFileCleanup() {
        std::error_code ec;
        fs::remove(path, ec);
    }
};

std::string readDecompressedXml(const fs::path& filepath) {
    srb::util::GzInputStream stream(filepath);
    std::string content;
    std::array<char, 4096> buf{};
    while (true) {
        const int n = stream.read(buf.data(), static_cast<unsigned int>(buf.size()));
        if (n <= 0) {
            break;
        }
        content.append(buf.data(), static_cast<size_t>(n));
    }
    return content;
}

std::string readFileText(const fs::path& filepath) {
    std::ifstream in(filepath, std::ios::in | std::ios::binary);
    if (!in) {
        return {};
    }
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

bool containsArabicUtf8(std::string_view text) {
    for (size_t i = 0; i + 1 < text.size(); ++i) {
        const auto b0 = static_cast<unsigned char>(text[i]);
        const auto b1 = static_cast<unsigned char>(text[i + 1]);
        // UTF-8 Arabic block U+0600..U+06FF maps to lead bytes 0xD8..0xDB with continuation 0x80..0xBF
        if (b0 >= 0xD8 && b0 <= 0xDB && (b1 & 0xC0) == 0x80) {
            return true;
        }
    }
    return false;
}

}  // namespace

TEST(SersifFeaturesRegressionTest, allSixStudioThemesAndDefaultEmojiIconTheme) {
    const fs::path tmpDir = Util::getTmpDirSubfolder("sersif_themes");
    const fs::path missingSettings = tmpDir / "nonexistent_default_settings.xml";
    TempFileCleanup guardMissing{missingSettings};

    Settings defaults(missingSettings);
    defaults.load();
    EXPECT_EQ(defaults.getSersifTheme(), "eclipse");
    EXPECT_EQ(defaults.getIconTheme(), ICON_THEME_EMOJI);

    const std::array<std::string, 6> themes = {
            "eclipse", "light", "ocean", "forest", "sand", "lavender",
    };
    for (const auto& themeId: themes) {
        const fs::path cfgPath = tmpDir / ("theme_" + themeId + ".xml");
        TempFileCleanup guard{cfgPath};

        Settings writer(cfgPath);
        writer.setSersifTheme(themeId);
        writer.save();

        Settings reader(cfgPath);
        reader.load();
        EXPECT_EQ(reader.getSersifTheme(), themeId);
    }

    const fs::path cssPath = fs::path(GET_UI_FOLDER) / "sersifboard.css";
    ASSERT_TRUE(fs::is_regular_file(cssPath)) << "Missing UI CSS: " << cssPath;
    EXPECT_GT(fs::file_size(cssPath), 1024U);
}

TEST(SersifFeaturesRegressionTest, emojiIcons161PlusPresent) {
    const fs::path hicolorDir = fs::path(GET_UI_FOLDER) / "icons" / "hicolor";
    ASSERT_TRUE(fs::is_directory(hicolorDir)) << "Missing icon theme directory: " << hicolorDir;
    EXPECT_TRUE(fs::is_regular_file(hicolorDir / "index.theme"));

    size_t iconFileCount = 0;
    std::set<std::string> iconNames;
    for (const auto& entry: fs::recursive_directory_iterator(hicolorDir)) {
        if (!entry.is_regular_file()) {
            continue;
        }
        const std::string ext = StringUtils::toLowerCase(std::string(char_cast(entry.path().extension().u8string())));
        if (ext == ".svg" || ext == ".png") {
            ++iconFileCount;
            iconNames.insert(std::string(char_cast(entry.path().filename().u8string())));
        }
    }

    EXPECT_GE(iconFileCount, 161U) << "Expected at least 161 emoji/studio icons under ui/icons/hicolor/";

    for (const char* requiredIcon: {"sersif-pdf-doc.svg", "sersif-cut.svg", "sersif-pdf-open.svg",
                                    "sersif-pdf-save.svg", "sersif-close.svg", "sersif-settings.svg",
                                    "sersif-sidebar-projects.svg"}) {
        EXPECT_TRUE(iconNames.count(requiredIcon) > 0) << "Missing required Sersif icon: " << requiredIcon;
    }
}

TEST(SersifFeaturesRegressionTest, srbXoppAndXojRoundTripCompatibility) {
    auto origDoc = LoadHandler{}.loadDocument(GET_TESTFILE(u8"load/strokes.xopp"));
    ASSERT_NE(origDoc, nullptr);
    ASSERT_GE(origDoc->getPageCount(), 1U);
    const size_t origElemCount = origDoc->getPage(0)->getLayersView().front()->getElementsView().size();
    ASSERT_GT(origElemCount, 0U);

    const fs::path tmpDir = Util::getTmpDirSubfolder("sersif_format_compat");
    const fs::path srbPath = tmpDir / "roundtrip.srb";
    const fs::path xoppPath = tmpDir / "roundtrip.xopp";
    const fs::path xojPath = tmpDir / "roundtrip.xoj";
    TempFileCleanup g1{srbPath}, g2{xoppPath}, g3{xojPath};

    // 1. Native .srb roundtrip
    {
        SaveHandler saver;
        saver.prepareSave(origDoc.get(), srbPath);
        saver.saveTo(srbPath);
        ASSERT_TRUE(saver.getErrorMessage().empty()) << saver.getErrorMessage();
    }
    const std::string srbXml = readDecompressedXml(srbPath);
    EXPECT_NE(srbXml.find("<sersifboard "), std::string::npos);
    EXPECT_EQ(srbXml.find("<xournal"), std::string::npos);

    auto reloadedSrb = LoadHandler{}.loadDocument(srbPath);
    ASSERT_NE(reloadedSrb, nullptr);
    ASSERT_EQ(reloadedSrb->getPageCount(), origDoc->getPageCount());
    EXPECT_EQ(reloadedSrb->getPage(0)->getLayersView().front()->getElementsView().size(), origElemCount);

    // 2. .xopp backward-compatible roundtrip
    {
        SaveHandler saver;
        saver.prepareSave(reloadedSrb.get(), xoppPath);
        saver.saveTo(xoppPath);
        ASSERT_TRUE(saver.getErrorMessage().empty()) << saver.getErrorMessage();
    }
    const std::string xoppXml = readDecompressedXml(xoppPath);
    EXPECT_NE(xoppXml.find("<xournal "), std::string::npos);
    EXPECT_EQ(xoppXml.find("<sersifboard"), std::string::npos);

    auto reloadedXopp = LoadHandler{}.loadDocument(xoppPath);
    ASSERT_NE(reloadedXopp, nullptr);
    ASSERT_EQ(reloadedXopp->getPageCount(), origDoc->getPageCount());
    EXPECT_EQ(reloadedXopp->getPage(0)->getLayersView().front()->getElementsView().size(), origElemCount);

    // 3. .xoj export compatibility
    {
        SrbExportHandler exporter;
        exporter.prepareSave(reloadedSrb.get(), xojPath);
        exporter.saveTo(xojPath);
        ASSERT_TRUE(exporter.getErrorMessage().empty()) << exporter.getErrorMessage();
    }
    const std::string xojXml = readDecompressedXml(xojPath);
    EXPECT_NE(xojXml.find("<xournal "), std::string::npos);
    EXPECT_NE(xojXml.find("fileversion=\"2\""), std::string::npos);

    auto reloadedXoj = LoadHandler{}.loadDocument(xojPath);
    ASSERT_NE(reloadedXoj, nullptr);
    ASSERT_EQ(reloadedXoj->getPageCount(), origDoc->getPageCount());
    EXPECT_EQ(reloadedXoj->getPage(0)->getLayersView().front()->getElementsView().size(), origElemCount);
}

TEST(SersifFeaturesRegressionTest, arabicTranslationCatalogPresentAndValid) {
    EXPECT_STREQ(GETTEXT_PACKAGE, "sersif-board");

    const fs::path arPo = fs::path(PROJECT_SOURCE_DIR) / "po" / "ar.po";
    ASSERT_TRUE(fs::is_regular_file(arPo)) << "Missing Arabic translation source: " << arPo;
    const std::string poText = readFileText(arPo);
    EXPECT_GT(poText.size(), 50000U);
    EXPECT_NE(poText.find("Language: ar"), std::string::npos);
    EXPECT_TRUE(containsArabicUtf8(poText)) << "po/ar.po does not contain Arabic UTF-8 translations";

    // Also validate compiled .mo/.gmo binary catalog when present
    const std::array<fs::path, 2> moCandidates = {
            fs::path(PROJECT_SOURCE_DIR) / "build" / "install" / "share" / "locale" / "ar" / "LC_MESSAGES" /
                    "sersif-board.mo",
            fs::path(PROJECT_SOURCE_DIR) / "build" / "po" / "ar.gmo",
    };
    for (const auto& moPath: moCandidates) {
        std::error_code ec;
        if (fs::is_regular_file(moPath, ec)) {
            const std::string moData = readFileText(moPath);
            ASSERT_GE(moData.size(), 28U) << "Invalid .mo file: " << moPath;
            const uint32_t magic = static_cast<uint8_t>(moData[0]) | (static_cast<uint32_t>(static_cast<uint8_t>(moData[1])) << 8) |
                                   (static_cast<uint32_t>(static_cast<uint8_t>(moData[2])) << 16) |
                                   (static_cast<uint32_t>(static_cast<uint8_t>(moData[3])) << 24);
            EXPECT_TRUE(magic == 0x950412deU || magic == 0xde120495U) << "Bad gettext .mo magic in " << moPath;
        }
    }
}

TEST(SersifFeaturesRegressionTest, BinarySize) {
    const fs::path buildDir = fs::path(PROJECT_SOURCE_DIR) / "build";
    const fs::path cacheFile = buildDir / "CMakeCache.txt";
    std::error_code ec;
    if (!fs::is_regular_file(cacheFile, ec)) {
        GTEST_SKIP() << "build/CMakeCache.txt not present yet; skipping Release BinarySize check.";
    }

    const std::string cacheText = readFileText(cacheFile);
    const bool isRelease = (cacheText.find("CMAKE_BUILD_TYPE:STRING=Release\n") != std::string::npos) ||
                           (cacheText.find("CMAKE_BUILD_TYPE:STRING=Release\r\n") != std::string::npos);
    if (!isRelease) {
        GTEST_SKIP() << "build/ is not configured as Release yet; skipping BinarySize check until M4 Release build.";
    }

    fs::path targetBinary;
#ifdef _WIN32
    const fs::path exePrimary = buildDir / "install" / "bin" / "SersifBoard.exe";
    const fs::path exeNew = buildDir / "install" / "bin" / "SersifBoard.exe.new";
    const bool hasPrimary = fs::is_regular_file(exePrimary, ec);
    const bool hasNew = fs::is_regular_file(exeNew, ec);
    if (hasPrimary && hasNew) {
        targetBinary = (fs::last_write_time(exeNew, ec) >= fs::last_write_time(exePrimary, ec)) ? exeNew : exePrimary;
    } else if (hasNew) {
        targetBinary = exeNew;
    } else if (hasPrimary) {
        targetBinary = exePrimary;
    }
#elif defined(__APPLE__)
    const std::array<fs::path, 2> macCandidates = {
            buildDir / "install" / "Sersif Board.app" / "Contents" / "MacOS" / "SersifBoard",
            buildDir / "install" / "bin" / "sersif-board",
    };
    for (const auto& cand: macCandidates) {
        if (fs::is_regular_file(cand, ec)) {
            targetBinary = cand;
            break;
        }
    }
#else
    const std::array<fs::path, 2> unixCandidates = {
            buildDir / "install" / "bin" / "sersif-board",
            buildDir / "install" / "bin" / "SersifBoard",
    };
    for (const auto& cand: unixCandidates) {
        if (fs::is_regular_file(cand, ec)) {
            targetBinary = cand;
            break;
        }
    }
#endif

    if (targetBinary.empty()) {
        GTEST_SKIP() << "No Release build/install binary artifact found yet.";
    }

    const uintmax_t sizeBytes = fs::file_size(targetBinary, ec);
    ASSERT_FALSE(ec) << "Failed to stat binary: " << targetBinary;
    constexpr uintmax_t MAX_RELEASE_BYTES = 20ULL * 1024ULL * 1024ULL;
    constexpr uintmax_t MIN_SANITY_BYTES = 1024ULL * 1024ULL;
    EXPECT_GT(sizeBytes, MIN_SANITY_BYTES) << "Binary unexpectedly tiny: " << targetBinary;
    EXPECT_LE(sizeBytes, MAX_RELEASE_BYTES)
            << "Release binary " << targetBinary << " is " << sizeBytes << " bytes (limit " << MAX_RELEASE_BYTES << ")";
}

TEST(SersifFeaturesRegressionTest, v100VersionAndLegalAttributionContract) {
    EXPECT_STREQ(PROJECT_VERSION, "1.0.0");
    EXPECT_STREQ(PROJECT_NAME, "sersif-board");
    EXPECT_STREQ(PROJECT_STRING, "sersif-board 1.0.0");
    EXPECT_STREQ(PROJECT_HOMEPAGE_URL, "https://taalim.sersifacademie.ma/");
    EXPECT_STREQ(PROJECT_CRASHREPORT, "https://github.com/ridasersif/sersifBoard/issues/new?template=crash_report.yml");

    const fs::path rootDir(PROJECT_SOURCE_DIR);

    const fs::path licensePath = rootDir / "LICENSE";
    ASSERT_TRUE(fs::is_regular_file(licensePath)) << "Missing LICENSE";
    const std::string licenseText = readFileText(licensePath);
    EXPECT_NE(licenseText.find("GNU GENERAL PUBLIC LICENSE"), std::string::npos);
    EXPECT_NE(licenseText.find("Version 2, June 1991"), std::string::npos);

    const fs::path authorsPath = rootDir / "AUTHORS";
    ASSERT_TRUE(fs::is_regular_file(authorsPath)) << "Missing AUTHORS";
    const std::string authorsText = readFileText(authorsPath);
    EXPECT_NE(authorsText.find("Rida Sersif"), std::string::npos);
    EXPECT_NE(authorsText.find("2026"), std::string::npos);
    EXPECT_NE(authorsText.find("Andreas Butti"), std::string::npos);
    EXPECT_NE(authorsText.find("Xournal++"), std::string::npos);

    const fs::path copyrightPath = rootDir / "copyright.txt";
    ASSERT_TRUE(fs::is_regular_file(copyrightPath)) << "Missing copyright.txt";
    const std::string copyrightText = readFileText(copyrightPath);
    EXPECT_NE(copyrightText.find("Rida Sersif"), std::string::npos);
    EXPECT_NE(copyrightText.find("2026"), std::string::npos);
    EXPECT_NE(copyrightText.find("GPL-2+"), std::string::npos);
    EXPECT_NE(copyrightText.find("Andreas Butti"), std::string::npos);

    const fs::path aboutGladePath = fs::path(GET_UI_FOLDER) / "about.glade";
    ASSERT_TRUE(fs::is_regular_file(aboutGladePath)) << "Missing ui/about.glade";
    const std::string aboutGladeText = readFileText(aboutGladePath);
    EXPECT_NE(aboutGladeText.find("Rida Sersif"), std::string::npos);
    EXPECT_NE(aboutGladeText.find("2026"), std::string::npos);
}

TEST(SersifFeaturesRegressionTest, multilingualPortalAndPagesWorkflowContract) {
    const fs::path rootDir(PROJECT_SOURCE_DIR);
    const fs::path docsDir = rootDir / "docs";

    const std::array<const char*, 6> requiredPortalFiles = {
            "index.html",
            "getting-started.html",
            "building.html",
            "assets/css/style.css",
            "assets/js/site.js",
            ".nojekyll",
    };
    for (const char* rel: requiredPortalFiles) {
        const fs::path p = docsDir / rel;
        EXPECT_TRUE(fs::is_regular_file(p)) << "Missing GitHub Pages portal file: " << p;
    }

    const std::string siteJs = readFileText(docsDir / "assets" / "js" / "site.js");
    ASSERT_FALSE(siteJs.empty());
    for (const char* token: {"sersif-lang", "rtl", "ltr", "measureNav", "1.0.0"}) {
        EXPECT_NE(siteJs.find(token), std::string::npos) << "Missing token in docs/assets/js/site.js: " << token;
    }

    const std::string indexHtml = readFileText(docsDir / "index.html");
    const std::string gettingStartedHtml = readFileText(docsDir / "getting-started.html");
    const std::string buildingHtml = readFileText(docsDir / "building.html");
    for (const std::string* page: {&indexHtml, &gettingStartedHtml, &buildingHtml}) {
        ASSERT_FALSE(page->empty());
        EXPECT_NE(page->find("style.css"), std::string::npos);
        EXPECT_NE(page->find("site.js"), std::string::npos);
    }

    const std::string portalCombined = indexHtml + gettingStartedHtml + buildingHtml + siteJs;
    EXPECT_NE(portalCombined.find("Rida Sersif"), std::string::npos);
    EXPECT_NE(portalCombined.find("1.0.0"), std::string::npos);

    const fs::path pagesYmlPath = rootDir / ".github" / "workflows" / "pages.yml";
    ASSERT_TRUE(fs::is_regular_file(pagesYmlPath)) << "Missing .github/workflows/pages.yml";
    const std::string pagesYml = readFileText(pagesYmlPath);
    EXPECT_NE(pagesYml.find("upload-pages-artifact"), std::string::npos);
    EXPECT_NE(pagesYml.find("deploy-pages"), std::string::npos);
    EXPECT_NE(pagesYml.find("./docs"), std::string::npos);
}

TEST(SersifFeaturesRegressionTest, windowsNsisV100Contract) {
    const fs::path winSetupDir = fs::path(PROJECT_SOURCE_DIR) / "windows-setup";
    const fs::path nsiPath = winSetupDir / "sersifboard.nsi";
    const fs::path pkgShPath = winSetupDir / "package.sh";
    ASSERT_TRUE(fs::is_regular_file(nsiPath)) << "Missing windows-setup/sersifboard.nsi";
    ASSERT_TRUE(fs::is_regular_file(pkgShPath)) << "Missing windows-setup/package.sh";

    const std::string nsiText = readFileText(nsiPath);
    for (const char* token: {
                 "Unicode true",
                 "ManifestDPIAware true",
                 "Rida Sersif",
                 "Sersif Board",
                 "1.0.0",
                 "MUI_LANGUAGE \"English\"",
                 "MUI_LANGUAGE \"French\"",
                 "MUI_LANGUAGE \"Arabic\"",
         }) {
        EXPECT_NE(nsiText.find(token), std::string::npos) << "Missing NSIS V1.0.0 directive/branding: " << token;
    }

    const size_t uninstallPos = nsiText.find("Section \"Uninstall\"");
    ASSERT_NE(uninstallPos, std::string::npos) << "Missing Section \"Uninstall\" in sersifboard.nsi";
    const size_t getFolderPos = nsiText.find("!insertmacro MUI_STARTMENU_GETFOLDER", uninstallPos);
    const size_t deleteRegKeyPos = nsiText.find("DeleteRegKey SHCTX \"Software\\SersifBoard\"", uninstallPos);
    ASSERT_NE(getFolderPos, std::string::npos) << "Missing MUI_STARTMENU_GETFOLDER in Section \"Uninstall\"";
    ASSERT_NE(deleteRegKeyPos, std::string::npos)
            << "Missing DeleteRegKey SHCTX \"Software\\SersifBoard\" in Section \"Uninstall\"";
    EXPECT_LT(getFolderPos, deleteRegKeyPos)
            << "MUI_STARTMENU_GETFOLDER must appear BEFORE DeleteRegKey SHCTX \"Software\\SersifBoard\" in Uninstall";

    for (const char* bmpName: {"wizard-sidebar.bmp", "wizard-header.bmp"}) {
        const fs::path bmpPath = winSetupDir / "assets" / bmpName;
        ASSERT_TRUE(fs::is_regular_file(bmpPath)) << "Missing NSIS wizard bitmap: " << bmpPath;
        const std::string bmpData = readFileText(bmpPath);
        ASSERT_GE(bmpData.size(), 54U) << "Invalid BMP size: " << bmpPath;
        EXPECT_EQ(bmpData[0], 'B') << bmpPath;
        EXPECT_EQ(bmpData[1], 'M') << bmpPath;
    }

    const fs::path icoPath = winSetupDir / "assets" / "sersifboard.ico";
    ASSERT_TRUE(fs::is_regular_file(icoPath)) << "Missing NSIS icon asset: " << icoPath;
    EXPECT_GT(fs::file_size(icoPath), 100U);
}
