#include "ExtensionDetailsDialog.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#include <gdk-pixbuf/gdk-pixbuf.h>
#include <gdk/gdkkeysyms.h>

#include "control/Control.h"
#include "control/settings/Settings.h"
#include "extensions/ExtensionInstaller.h"
#include "gui/Floating3DOverlayController.h"
#include "gui/MainWindow.h"
#include "util/HttpClient.h"
#include "util/gtk4_helper.h"
#include "util/i18n.h"

namespace {

std::string trLoc(std::string_view locale, const char* en, const char* ar, const char* fr) {
    if (locale.rfind("ar", 0) == 0) {
        return ar;
    }
    if (locale.rfind("fr", 0) == 0) {
        return fr;
    }
    return en;
}

void setLabelStartAlign(GtkWidget* lbl, bool rtl) {
    if (!lbl || !GTK_IS_LABEL(lbl)) {
        return;
    }
    gtk_widget_set_halign(lbl, GTK_ALIGN_FILL);
    gtk_label_set_xalign(GTK_LABEL(lbl), rtl ? 1.0f : 0.0f);
}

void setLabelEndAlign(GtkWidget* lbl, bool rtl) {
    if (!lbl || !GTK_IS_LABEL(lbl)) {
        return;
    }
    gtk_widget_set_halign(lbl, GTK_ALIGN_FILL);
    gtk_label_set_xalign(GTK_LABEL(lbl), rtl ? 0.0f : 1.0f);
}

void resetScrollTop(GtkWidget* sw) {
    if (!sw || !GTK_IS_SCROLLED_WINDOW(sw)) {
        return;
    }
    if (GtkAdjustment* vadj = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(sw))) {
        gtk_adjustment_set_value(vadj, gtk_adjustment_get_lower(vadj));
    }
}

std::string escapePango(std::string_view sv) {
    if (sv.empty()) {
        return {};
    }
    gchar* escaped = g_markup_escape_text(sv.data(), static_cast<gssize>(sv.size()));
    if (!escaped) {
        return {};
    }
    std::string out(escaped);
    g_free(escaped);
    return out;
}

std::string formatInlineMarkdown(std::string_view line) {
    std::string out;
    out.reserve(line.size() + 32);

    size_t i = 0;
    size_t plainStart = 0;
    auto flushPlain = [&](size_t endPos) {
        if (endPos > plainStart) {
            out += escapePango(line.substr(plainStart, endPos - plainStart));
        }
    };

    while (i < line.size()) {
        // Inline code: `code`
        if (line[i] == '`') {
            const size_t close = line.find('`', i + 1);
            if (close != std::string_view::npos && close > i + 1) {
                flushPlain(i);
                out += "<tt>";
                out += escapePango(line.substr(i + 1, close - i - 1));
                out += "</tt>";
                i = close + 1;
                plainStart = i;
                continue;
            }
        }

        // Bold: **text** or __text__
        if (i + 1 < line.size() &&
            ((line[i] == '*' && line[i + 1] == '*') || (line[i] == '_' && line[i + 1] == '_'))) {
            const std::string_view delim = line.substr(i, 2);
            const size_t close = line.find(delim, i + 2);
            if (close != std::string_view::npos && close > i + 2) {
                flushPlain(i);
                out += "<b>";
                out += formatInlineMarkdown(line.substr(i + 2, close - i - 2));
                out += "</b>";
                i = close + 2;
                plainStart = i;
                continue;
            }
        }

        // Italic: *text* (only when non-space inside delimiters)
        if (line[i] == '*' && i + 2 < line.size() && line[i + 1] != ' ' && line[i + 1] != '*') {
            const size_t close = line.find('*', i + 1);
            if (close != std::string_view::npos && close > i + 1 && line[close - 1] != ' ' &&
                (close + 1 >= line.size() || line[close + 1] != '*')) {
                flushPlain(i);
                out += "<i>";
                out += formatInlineMarkdown(line.substr(i + 1, close - i - 1));
                out += "</i>";
                i = close + 1;
                plainStart = i;
                continue;
            }
        }

        // Markdown link: [label](url)
        if (line[i] == '[') {
            const size_t closeBracket = line.find(']', i + 1);
            if (closeBracket != std::string_view::npos && closeBracket + 1 < line.size() &&
                line[closeBracket + 1] == '(') {
                const size_t closeParen = line.find(')', closeBracket + 2);
                if (closeParen != std::string_view::npos && closeBracket > i + 1) {
                    flushPlain(i);
                    out += "<u><b>";
                    out += escapePango(line.substr(i + 1, closeBracket - i - 1));
                    out += "</b></u>";
                    i = closeParen + 1;
                    plainStart = i;
                    continue;
                }
            }
        }

        ++i;
    }

    flushPlain(line.size());
    return out;
}

std::optional<std::string> readLocalUtf8File(const fs::path& filePath, size_t maxBytes = 512U * 1024U) {
    std::error_code ec;
    if (!fs::exists(filePath, ec) || !fs::is_regular_file(filePath, ec)) {
        return std::nullopt;
    }
    std::ifstream ifs(filePath, std::ios::binary);
    if (!ifs.is_open()) {
        return std::nullopt;
    }
    std::string content;
    char buf[4096];
    while (ifs.read(buf, sizeof(buf)) || ifs.gcount() > 0) {
        const size_t n = static_cast<size_t>(ifs.gcount());
        const size_t take = std::min(n, maxBytes - content.size());
        content.append(buf, take);
        if (content.size() >= maxBytes) {
            break;
        }
    }
    return content;
}

uint64_t computeDirectorySize(const fs::path& dir) {
    std::error_code ec;
    if (dir.empty() || !fs::exists(dir, ec)) {
        return 0;
    }
    uint64_t total = 0;
    for (const auto& entry: fs::recursive_directory_iterator(dir, fs::directory_options::skip_permission_denied, ec)) {
        if (entry.is_regular_file(ec)) {
            const auto sz = entry.file_size(ec);
            if (!ec) {
                total += static_cast<uint64_t>(sz);
            }
        }
    }
    return total;
}

GdkPixbuf* loadPixbufFromBytes(const std::string& bytes, int widthPx, int heightPx = 0) {
    if (bytes.empty()) {
        return nullptr;
    }
    GInputStream* stream = g_memory_input_stream_new_from_data(bytes.data(), static_cast<gssize>(bytes.size()), nullptr);
    if (!stream) {
        return nullptr;
    }
    GError* err = nullptr;
    const int targetH = (heightPx == 0) ? widthPx : heightPx;
    GdkPixbuf* pb = gdk_pixbuf_new_from_stream_at_scale(stream, widthPx, targetH, TRUE, nullptr, &err);
    if (err) {
        g_error_free(err);
    }
    g_object_unref(stream);
    return pb;
}

bool parseSafeMarkdownImageLine(std::string_view rawLine, std::string& outAlt, std::string& outSrc) {
    while (!rawLine.empty() && (rawLine.front() == ' ' || rawLine.front() == '\t')) {
        rawLine.remove_prefix(1);
    }
    while (!rawLine.empty() && (rawLine.back() == ' ' || rawLine.back() == '\t' || rawLine.back() == '\r')) {
        rawLine.remove_suffix(1);
    }
    if (rawLine.size() < 6 || rawLine[0] != '!' || rawLine[1] != '[' || rawLine.back() != ')') {
        return false;
    }
    const size_t sep = rawLine.find("](");
    if (sep == std::string_view::npos || sep + 2 >= rawLine.size() - 1) {
        return false;
    }
    const std::string_view src = rawLine.substr(sep + 2, rawLine.size() - sep - 3);
    if (src.empty() || src.front() == '/' || src.front() == '\\' || src.find(':') != std::string_view::npos ||
        src.find("..") != std::string_view::npos || src.find('\\') != std::string_view::npos) {
        return false;
    }
    outAlt.assign(rawLine.substr(2, sep - 2));
    outSrc.assign(src);
    return true;
}

std::string resolveUrlDirPrefix(const std::string& url) {
    const size_t slash = url.find_last_of("/\\");
    return (slash == std::string::npos) ? std::string{} : url.substr(0, slash + 1);
}

struct DetailsThemeColors {
    const char* bg;
    const char* headerBg;
    const char* surface;
    const char* surfaceAlt;
    const char* border;
    const char* text;
    const char* mutedText;
    const char* accent;
    const char* accentText;
    const char* activeBg;
    const char* activeBorder;
    const char* pillWell;
    const char* starGold;
    const char* okFg;
    const char* okBg;
};

DetailsThemeColors resolveThemeColors(Control* control) {
    std::string themeId = "eclipse";
    if (control && control->getSettings() && !control->getSettings()->getSersifTheme().empty()) {
        themeId = control->getSettings()->getSersifTheme();
    }
    if (control && control->getWindow()) {
        const bool winDark = control->getWindow()->isDarkTheme();
        const bool themeIsLight = (themeId == "light" || themeId == "sand" || themeId == "lavender");
        if (winDark && themeIsLight) {
            themeId = "eclipse";
        } else if (!winDark && !themeIsLight) {
            themeId = "light";
        }
    }

    if (themeId == "light") {
        return {"#F5F8FD", "#FAFBFD", "#FFFFFF", "#EEF4FB", "#D3DFEC", "#1E293B", "#64748B",
                "#038AFF", "#FFFFFF", "#D7EEFE", "#038AFF", "#E3EDF8", "#D97706", "#047857", "#D1FAE5"};
    }
    if (themeId == "sand") {
        return {"#FAF0E4", "#FDF3E9", "#FFF7EE", "#F4E7D7", "#DCC5AC", "#3B2412", "#7C5E44",
                "#A1642D", "#FFFFFF", "#F5D6AC", "#A1642D", "#EFE0CE", "#B45309", "#15803D", "#DCFCE7"};
    }
    if (themeId == "lavender") {
        return {"#EDE5FD", "#EEE4FC", "#F5EEFF", "#E4D7FB", "#C7B1EE", "#2E1A47", "#6D5494",
                "#7856E0", "#FFFFFF", "#D8B4FE", "#7856E0", "#E1D1FA", "#D97706", "#047857", "#D1FAE5"};
    }
    if (themeId == "ocean") {
        return {"#023F6B", "#024570", "#044C7A", "#01355A", "#1B6799", "#F8FAFC", "#BAE6FD",
                "#0098F8", "#FFFFFF", "#008EFE", "#56C2FF", "#0B5B8F", "#FBBF24", "#34D399", "rgba(16,185,129,0.20)"};
    }
    if (themeId == "forest") {
        return {"#003A21", "#034D2A", "#064E2D", "#02321C", "#186B45", "#F0FDF4", "#A7F3D0",
                "#04AF49", "#FFFFFF", "#08BC58", "#34D399", "#0D613B", "#FBBF24", "#6EE7B7", "rgba(16,185,129,0.22)"};
    }
    // Default: Eclipse dark
    return {"#141C29", "#151F2B", "#182231", "#111824", "#2A374B", "#F1F5F9", "#94A3B8",
            "#0189F9", "#FFFFFF", "#0082FE", "#38BDF8", "#243144", "#FBBF24", "#34D399", "rgba(16,185,129,0.18)"};
}

std::string buildStarString(double rating) {
    const int filled = std::clamp(static_cast<int>(std::lround(rating)), 0, 5);
    std::string stars;
    for (int i = 0; i < 5; ++i) {
        stars += (i < filled) ? "★" : "☆";
    }
    return stars;
}

std::string formatRatingDisplay(double rating, int64_t count) {
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.1f", rating);
    std::string out = buildStarString(rating) + " " + buf;
    if (count > 0) {
        out += " (" + std::to_string(count) + ")";
    }
    return out;
}

void clearContainer(GtkWidget* container) {
    if (!container) {
        return;
    }
    GList* children = gtk_container_get_children(GTK_CONTAINER(container));
    for (GList* l = children; l != nullptr; l = l->next) {
        gtk_widget_destroy(GTK_WIDGET(l->data));
    }
    g_list_free(children);
}

std::string localizeShapeCategoryTitle(std::string_view group) {
    if (group == "solids") return _("Solids & Polyhedra");
    if (group == "surfaces") return _("Math & Surfaces");
    if (group == "coords") return _("Vectors & Coords");
    if (group == "mechanics") return _("Mechanics");
    if (group == "thermo") return _("Thermo & Fluids");
    if (group == "em") return _("Electromagnetism");
    if (group == "optics") return _("Optics & Waves");
    if (group == "relativity") return _("Relativity & Nuclear");
    if (group == "atomic") return _("Atomic & Crystals");
    if (group == "custom") return _("Custom 3D Model");
    return std::string(group);
}

constexpr int kDetailsIconSize = 88;

}  // namespace

std::string ExtensionDetailsDialog::markdownToSafePangoMarkup(std::string_view markdown) {
    if (markdown.empty()) {
        return {};
    }

    gchar* validUtf8 = g_utf8_make_valid(markdown.data(), static_cast<gssize>(markdown.size()));
    if (!validUtf8) {
        return {};
    }
    std::string clean(validUtf8);
    g_free(validUtf8);

    std::string out;
    out.reserve(clean.size() + 128);

    bool inCodeBlock = false;
    bool firstLine = true;
    size_t pos = 0;

    while (pos <= clean.size()) {
        const size_t nl = clean.find('\n', pos);
        std::string_view rawLine = (nl == std::string::npos) ? std::string_view(clean).substr(pos)
                                                             : std::string_view(clean).substr(pos, nl - pos);
        if (!rawLine.empty() && rawLine.back() == '\r') {
            rawLine.remove_suffix(1);
        }

        if (!firstLine) {
            out.push_back('\n');
        }
        firstLine = false;

        // Trim up to 3 leading spaces for block detection
        std::string_view trimmed = rawLine;
        size_t leadingSpaces = 0;
        while (leadingSpaces < trimmed.size() && trimmed[leadingSpaces] == ' ') {
            ++leadingSpaces;
        }
        const std::string_view noLead = trimmed.substr(leadingSpaces);

        if (noLead.rfind("```", 0) == 0) {
            inCodeBlock = !inCodeBlock;
            if (nl == std::string::npos) {
                break;
            }
            pos = nl + 1;
            continue;
        }

        if (inCodeBlock) {
            out += "<tt>";
            out += escapePango(rawLine);
            out += "</tt>";
        } else if (noLead.empty()) {
            // Blank line preserved as newline spacer
        } else if (noLead == "---" || noLead == "***" || noLead == "___") {
            out += "<span alpha=\"45%\">────────────────────────</span>";
        } else if (noLead.rfind("### ", 0) == 0 || noLead.rfind("#### ", 0) == 0) {
            const size_t sp = noLead.find(' ');
            out += "<span size=\"11500\" weight=\"bold\">";
            out += formatInlineMarkdown(noLead.substr(sp + 1));
            out += "</span>";
        } else if (noLead.rfind("## ", 0) == 0) {
            out += "<span size=\"13500\" weight=\"bold\">";
            out += formatInlineMarkdown(noLead.substr(3));
            out += "</span>";
        } else if (noLead.rfind("# ", 0) == 0) {
            out += "<span size=\"16000\" weight=\"bold\">";
            out += formatInlineMarkdown(noLead.substr(2));
            out += "</span>";
        } else if (noLead.rfind("> ", 0) == 0 || noLead == ">") {
            const std::string_view body = (noLead.size() > 2) ? noLead.substr(2) : std::string_view{};
            out += "<span alpha=\"80%\">▎ <i>";
            out += formatInlineMarkdown(body);
            out += "</i></span>";
        } else if ((noLead.rfind("- ", 0) == 0 || noLead.rfind("* ", 0) == 0 || noLead.rfind("+ ", 0) == 0) &&
                   noLead.size() >= 2) {
            const size_t indent = leadingSpaces / 2;
            for (size_t k = 0; k < indent; ++k) {
                out += "  ";
            }
            out += "• ";
            out += formatInlineMarkdown(noLead.substr(2));
        } else {
            // Check numbered list e.g. "1. Item"
            size_t d = 0;
            while (d < noLead.size() && std::isdigit(static_cast<unsigned char>(noLead[d])) != 0) {
                ++d;
            }
            if (d > 0 && d + 1 < noLead.size() && noLead[d] == '.' && noLead[d + 1] == ' ') {
                out += "<b>";
                out += escapePango(noLead.substr(0, d + 2));
                out += "</b>";
                out += formatInlineMarkdown(noLead.substr(d + 2));
            } else {
                out += formatInlineMarkdown(rawLine);
            }
        }

        if (nl == std::string::npos) {
            break;
        }
        pos = nl + 1;
    }

    return out;
}

std::string ExtensionDetailsDialog::formatDownloadsCount(int64_t downloads) {
    if (downloads <= 0) {
        return "0";
    }
    if (downloads >= 1000000) {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%.1fM", static_cast<double>(downloads) / 1000000.0);
        std::string s(buf);
        if (s.size() > 3 && s.substr(s.size() - 3) == ".0M") {
            s.replace(s.size() - 3, 3, "M");
        }
        return s;
    }
    if (downloads >= 1000) {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%.1fK", static_cast<double>(downloads) / 1000.0);
        std::string s(buf);
        if (s.size() > 3 && s.substr(s.size() - 3) == ".0K") {
            s.replace(s.size() - 3, 3, "K");
        }
        return s;
    }
    return std::to_string(downloads);
}

std::string ExtensionDetailsDialog::formatBytesSize(uint64_t bytes) {
    if (bytes == 0) {
        return "—";
    }
    if (bytes >= 1024ULL * 1024ULL) {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%.2f MB", static_cast<double>(bytes) / (1024.0 * 1024.0));
        return buf;
    }
    if (bytes >= 1024ULL) {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%.1f KB", static_cast<double>(bytes) / 1024.0);
        return buf;
    }
    return std::to_string(bytes) + " B";
}

ExtensionDetailsDialog::ExtensionDetailsDialog(GtkWindow* parent, Control* control, ExtensionDetailsContext ctx):
        parentWindow(parent), control(control), context(std::move(ctx)), embeddedMode(false) {
    buildUi();
    applyThemeCss();
    populateAll(true);
}

ExtensionDetailsDialog::ExtensionDetailsDialog(GtkOverlay* hostOverlay, Control* control):
        hostOverlay(hostOverlay), control(control), embeddedMode(true) {
    if (!this->hostOverlay) {
        return;
    }
    buildEmbeddedUi();
    applyThemeCss();
}

ExtensionDetailsDialog::~ExtensionDetailsDialog() {
    if (this->alive) {
        this->alive->store(false);
    }
    setObscuredOverlay(false);
    if (this->cssProvider) {
        if (GdkScreen* screen = gdk_screen_get_default()) {
            gtk_style_context_remove_provider_for_screen(screen, GTK_STYLE_PROVIDER(this->cssProvider));
        }
        g_object_unref(this->cssProvider);
        this->cssProvider = nullptr;
    }
    if (this->eventBackdrop) {
        GtkWidget* eb = this->eventBackdrop;
        this->eventBackdrop = nullptr;
        gtk_widget_destroy(eb);
    }
    if (this->window) {
        if (this->destroySignalId != 0) {
            g_signal_handler_disconnect(this->window, this->destroySignalId);
            this->destroySignalId = 0;
        }
        GtkWidget* w = this->window;
        this->window = nullptr;
        gtk_widget_destroy(w);
    }
}

void ExtensionDetailsDialog::setObscuredOverlay(bool obscured) {
    if (!this->embeddedMode || this->obscuredOverlay == obscured) {
        return;
    }
    this->obscuredOverlay = obscured;
    Floating3DOverlayController::setExternalObscured(obscured);
}

bool ExtensionDetailsDialog::isOpen() const noexcept {
    if (this->embeddedMode) {
        return this->eventBackdrop && gtk_widget_get_visible(this->eventBackdrop);
    }
    return this->window && gtk_widget_get_visible(this->window);
}

std::string ExtensionDetailsDialog::getActiveExtensionId() const { return resolveExtensionId(); }

void ExtensionDetailsDialog::present() {
    if (this->embeddedMode) {
        if (!this->eventBackdrop) {
            return;
        }
        setObscuredOverlay(true);
        if (this->rootBox) {
            gtk_widget_show(this->rootBox);
        }
        gtk_widget_show(this->eventBackdrop);
        const std::string extId = resolveExtensionId();
        if (!this->actionInFlight.load() || this->activeActionExtId != extId) {
            gtk_widget_hide(this->actionProgressBar);
        }
        return;
    }
    if (!this->window) {
        return;
    }
    gtk_widget_show_all(this->window);
    if (!this->actionInFlight.load()) {
        gtk_widget_hide(this->actionProgressBar);
    }
    gtk_window_present(GTK_WINDOW(this->window));
}

void ExtensionDetailsDialog::open(ExtensionDetailsContext ctx) {
    const std::string prevId = this->lastDisplayedExtId;
    this->context = std::move(ctx);
    const std::string nextId = resolveExtensionId();
    const bool switchedExt = (prevId != nextId);
    this->lastDisplayedExtId = nextId;
    ++this->contentEpoch;

    if (switchedExt && this->actionStatusLbl) {
        gtk_label_set_text(GTK_LABEL(this->actionStatusLbl), "");
    }

    if (this->embeddedMode) {
        applyDirectionality();
        populateAll(switchedExt);
        present();
    } else {
        populateAll(switchedExt);
        present();
    }
}

void ExtensionDetailsDialog::close() {
    if (this->embeddedMode) {
        const bool wasOpen = isOpen();
        if (this->eventBackdrop) {
            gtk_widget_hide(this->eventBackdrop);
        }
        setObscuredOverlay(false);
        if (wasOpen && this->context.onClosed) {
            auto cb = this->context.onClosed;
            cb();
        }
        return;
    }
    if (this->window) {
        gtk_widget_destroy(this->window);
    }
}

void ExtensionDetailsDialog::updateTheme() { applyThemeCss(); }

void ExtensionDetailsDialog::refreshFromExternalState(std::optional<srb::ext::InstalledExtensionRecord> installed,
                                                      std::optional<srb::ext::MarketplaceExtensionEntry> catalogEntry) {
    if (!isOpen()) {
        return;
    }
    const bool prevInstalled = this->context.installed.has_value();
    const std::string prevVer = this->context.installed ? this->context.installed->manifest.version : "";
    const bool prevEnabled = this->context.installed ? this->context.installed->enabled : false;
    const bool prevCat = this->context.catalogEntry.has_value();
    const std::string prevCatVer = this->context.catalogEntry ? this->context.catalogEntry->version : "";

    this->context.installed = std::move(installed);
    if (catalogEntry.has_value()) {
        this->context.catalogEntry = std::move(catalogEntry);
    }

    if (!this->context.installed && !this->context.catalogEntry) {
        close();
        return;
    }

    const bool nextInstalled = this->context.installed.has_value();
    const std::string nextVer = this->context.installed ? this->context.installed->manifest.version : "";
    const bool nextEnabled = this->context.installed ? this->context.installed->enabled : false;
    const bool nextCat = this->context.catalogEntry.has_value();
    const std::string nextCatVer = this->context.catalogEntry ? this->context.catalogEntry->version : "";

    if (prevInstalled != nextInstalled || prevVer != nextVer || prevCat != nextCat || prevCatVer != nextCatVer) {
        ++this->contentEpoch;
        populateAll(false);
        if (this->embeddedMode && this->eventBackdrop) {
            gtk_widget_show(this->eventBackdrop);
            if (!this->actionInFlight.load() || this->activeActionExtId != resolveExtensionId()) {
                gtk_widget_hide(this->actionProgressBar);
            }
        }
    } else if (prevEnabled != nextEnabled) {
        populateTabBar();
        populateHeader();
        populateActionButtons();
        populateFeaturesTab();
    }
}

void ExtensionDetailsDialog::refreshFromExternalInstalled(std::optional<srb::ext::InstalledExtensionRecord> installed) {
    refreshFromExternalState(std::move(installed), std::nullopt);
}

std::string ExtensionDetailsDialog::currentLocale() const {
    if (control && control->getSettings() && !control->getSettings()->getPreferredLocale().empty()) {
        return control->getSettings()->getPreferredLocale();
    }
    return "en";
}

bool ExtensionDetailsDialog::isRtlLocale() const {
    const std::string loc = currentLocale();
    if (loc.rfind("ar", 0) == 0 || loc.rfind("he", 0) == 0) {
        return true;
    }
    if (this->rootBox) {
        return gtk_widget_get_direction(this->rootBox) == GTK_TEXT_DIR_RTL;
    }
    return gtk_widget_get_default_direction() == GTK_TEXT_DIR_RTL;
}

std::string ExtensionDetailsDialog::resolveExtensionId() const {
    if (context.installed) {
        return context.installed->manifest.id;
    }
    if (context.catalogEntry) {
        return context.catalogEntry->id;
    }
    return {};
}

std::string ExtensionDetailsDialog::resolveTitle() const {
    const std::string loc = currentLocale();
    if (context.installed) {
        return context.installed->manifest.displayName.resolve(loc);
    }
    if (context.catalogEntry) {
        return context.catalogEntry->displayName.resolve(loc);
    }
    return trLoc(loc, "Extension Details", "تفاصيل الإضافة", "Détails de l'extension");
}

std::string ExtensionDetailsDialog::resolveSummary() const {
    const std::string loc = currentLocale();
    if (context.installed) {
        const std::string s = context.installed->manifest.summary.resolve(loc);
        if (!s.empty()) {
            return s;
        }
    }
    if (context.catalogEntry) {
        return context.catalogEntry->summary.resolve(loc);
    }
    return {};
}

std::string ExtensionDetailsDialog::resolveVersion() const {
    if (context.installed) {
        return context.installed->manifest.version;
    }
    if (context.catalogEntry) {
        return context.catalogEntry->version;
    }
    return {};
}

std::string ExtensionDetailsDialog::resolvePublisher() const {
    if (context.installed && !context.installed->manifest.publisher.empty()) {
        return context.installed->manifest.publisher;
    }
    if (context.catalogEntry) {
        return context.catalogEntry->publisher;
    }
    return {};
}

std::string ExtensionDetailsDialog::resolveLicense() const {
    if (context.installed && !context.installed->manifest.license.empty()) {
        return context.installed->manifest.license;
    }
    if (context.catalogEntry) {
        return context.catalogEntry->license;
    }
    return "UNKNOWN";
}

std::string ExtensionDetailsDialog::resolveAttribution() const {
    if (context.installed && !context.installed->manifest.attribution.empty()) {
        return context.installed->manifest.attribution;
    }
    if (context.catalogEntry) {
        return context.catalogEntry->attribution;
    }
    return {};
}

std::string ExtensionDetailsDialog::resolveRepository() const {
    if (context.installed) {
        if (!context.installed->manifest.repository.empty()) {
            return context.installed->manifest.repository;
        }
        if (!context.installed->manifest.homepage.empty()) {
            return context.installed->manifest.homepage;
        }
    }
    if (context.catalogEntry) {
        if (!context.catalogEntry->repository.empty()) {
            return context.catalogEntry->repository;
        }
        if (!context.catalogEntry->sourceUrl.empty()) {
            return context.catalogEntry->sourceUrl;
        }
    }
    return {};
}

bool ExtensionDetailsDialog::resolveVerified() const {
    if (context.installed) {
        if (context.installed->manifest.verifiedSignature || context.installed->manifest.verifiedPublisher) {
            return true;
        }
    }
    if (context.catalogEntry) {
        if (context.catalogEntry->verified || context.catalogEntry->verifiedPublisher) {
            return true;
        }
    }
    return false;
}

void ExtensionDetailsDialog::applyDirectionality() {
    if (!this->embeddedMode || !this->eventBackdrop) {
        return;
    }
    const std::string loc = currentLocale();
    const bool rtl = (loc.rfind("ar", 0) == 0 || loc.rfind("he", 0) == 0);
    gtk_widget_set_direction(this->eventBackdrop, rtl ? GTK_TEXT_DIR_RTL : GTK_TEXT_DIR_LTR);
}

void ExtensionDetailsDialog::buildUi() {
    this->window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_widget_set_name(this->window, "sersifExtensionDetailsDialog");
    gtk_window_set_title(GTK_WINDOW(this->window), resolveTitle().c_str());
    gtk_window_set_default_size(GTK_WINDOW(this->window), 860, 600);
    gtk_window_set_resizable(GTK_WINDOW(this->window), TRUE);
    gtk_window_set_modal(GTK_WINDOW(this->window), TRUE);
    if (this->parentWindow) {
        gtk_window_set_transient_for(GTK_WINDOW(this->window), this->parentWindow);
        gtk_window_set_destroy_with_parent(GTK_WINDOW(this->window), TRUE);
    }

    this->destroySignalId = g_signal_connect(
            this->window, "destroy", G_CALLBACK(+[](GtkWidget*, gpointer data) {
                auto* self = static_cast<ExtensionDetailsDialog*>(data);
                self->window = nullptr;
                self->destroySignalId = 0;
                if (self->alive) {
                    self->alive->store(false);
                }
            }),
            this);

    g_signal_connect(
            this->window, "key-press-event", G_CALLBACK(+[](GtkWidget*, GdkEventKey* ev, gpointer data) -> gboolean {
                if (ev && ev->keyval == GDK_KEY_Escape) {
                    static_cast<ExtensionDetailsDialog*>(data)->close();
                    return TRUE;
                }
                return FALSE;
            }),
            this);

    this->rootBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_container_add(GTK_CONTAINER(this->window), this->rootBox);
    buildSharedBody(this->rootBox, true);
}

void ExtensionDetailsDialog::buildEmbeddedUi() {
    this->eventBackdrop = gtk_event_box_new();
    gtk_widget_set_name(this->eventBackdrop, "sersifExtensionDetailsPage");
    gtk_event_box_set_visible_window(GTK_EVENT_BOX(this->eventBackdrop), TRUE);
    gtk_widget_set_halign(this->eventBackdrop, GTK_ALIGN_FILL);
    gtk_widget_set_valign(this->eventBackdrop, GTK_ALIGN_FILL);
    gtk_widget_set_hexpand(this->eventBackdrop, TRUE);
    gtk_widget_set_vexpand(this->eventBackdrop, TRUE);
    gtk_widget_add_events(this->eventBackdrop,
                          GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK | GDK_SCROLL_MASK | GDK_SMOOTH_SCROLL_MASK);
    g_signal_connect(this->eventBackdrop, "button-press-event",
                     G_CALLBACK(+[](GtkWidget*, GdkEventButton*, gpointer) -> gboolean { return TRUE; }), nullptr);
    g_signal_connect(this->eventBackdrop, "button-release-event",
                     G_CALLBACK(+[](GtkWidget*, GdkEventButton*, gpointer) -> gboolean { return TRUE; }), nullptr);
    g_signal_connect(this->eventBackdrop, "scroll-event",
                     G_CALLBACK(+[](GtkWidget*, GdkEventScroll*, gpointer) -> gboolean { return TRUE; }), nullptr);

    this->rootBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_hexpand(this->rootBox, TRUE);
    gtk_widget_set_vexpand(this->rootBox, TRUE);
    gtk_container_add(GTK_CONTAINER(this->eventBackdrop), this->rootBox);

    // Top VS Code-style Editor Tab Bar (~34px)
    GtkWidget* tabBar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_add_css_class(tabBar, "sersif-ext-dlg-tabbar");

    GtkWidget* tabPill = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 7);
    gtk_widget_add_css_class(tabPill, "sersif-ext-dlg-tabbar-pill");

    this->topTabIcon = gtk_image_new_from_icon_name("sersif-act-extensions", GTK_ICON_SIZE_MENU);
    gtk_image_set_pixel_size(GTK_IMAGE(this->topTabIcon), 16);
    gtk_widget_set_valign(this->topTabIcon, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(tabPill), this->topTabIcon);

    this->topTabTitleLbl = gtk_label_new("");
    gtk_label_set_ellipsize(GTK_LABEL(this->topTabTitleLbl), PANGO_ELLIPSIZE_END);
    gtk_widget_add_css_class(this->topTabTitleLbl, "sersif-ext-dlg-tabbar-title");
    gtk_box_append(GTK_BOX(tabPill), this->topTabTitleLbl);

    GtkWidget* pillCloseBtn = gtk_button_new_with_label("×");
    gtk_widget_set_can_focus(pillCloseBtn, FALSE);
    gtk_widget_set_valign(pillCloseBtn, GTK_ALIGN_CENTER);
    gtk_widget_set_tooltip_text(pillCloseBtn, _("Close"));
    gtk_widget_add_css_class(pillCloseBtn, "sersif-ext-dlg-close-btn");
    g_signal_connect(
            pillCloseBtn, "clicked",
            G_CALLBACK(+[](GtkButton*, gpointer data) { static_cast<ExtensionDetailsDialog*>(data)->close(); }),
            this);
    gtk_box_append(GTK_BOX(tabPill), pillCloseBtn);
    gtk_box_append(GTK_BOX(tabBar), tabPill);

    GtkWidget* tabSpacer = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_hexpand(tabSpacer, TRUE);
    gtk_box_append(GTK_BOX(tabBar), tabSpacer);

    GtkWidget* farCloseBtn = gtk_button_new_with_label("✕");
    gtk_widget_set_can_focus(farCloseBtn, FALSE);
    gtk_widget_set_valign(farCloseBtn, GTK_ALIGN_CENTER);
    gtk_widget_set_tooltip_text(farCloseBtn, _("Close"));
    gtk_widget_add_css_class(farCloseBtn, "sersif-ext-dlg-close-btn");
    g_signal_connect(
            farCloseBtn, "clicked",
            G_CALLBACK(+[](GtkButton*, gpointer data) { static_cast<ExtensionDetailsDialog*>(data)->close(); }),
            this);
    gtk_box_append(GTK_BOX(tabBar), farCloseBtn);
    gtk_box_append(GTK_BOX(this->rootBox), tabBar);

    buildSharedBody(this->rootBox, false);

    gtk_widget_show_all(this->rootBox);
    gtk_widget_set_no_show_all(this->eventBackdrop, TRUE);
    gtk_widget_hide(this->eventBackdrop);
    gtk_overlay_add_overlay(this->hostOverlay, this->eventBackdrop);
}

void ExtensionDetailsDialog::buildSharedBody(GtkWidget* root, bool includeHeaderCloseBtn) {
    // 1. VS Code-style Hero Banner
    GtkWidget* headerWrap = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 16);
    gtk_widget_add_css_class(headerWrap, "sersif-ext-dlg-header");
    gtk_box_append(GTK_BOX(root), headerWrap);

    this->headerIcon = gtk_image_new_from_icon_name("sersif-act-extensions", GTK_ICON_SIZE_DIALOG);
    gtk_image_set_pixel_size(GTK_IMAGE(this->headerIcon), kDetailsIconSize);
    gtk_widget_set_size_request(this->headerIcon, kDetailsIconSize, kDetailsIconSize);
    gtk_widget_set_valign(this->headerIcon, GTK_ALIGN_START);
    gtk_widget_add_css_class(this->headerIcon, "sersif-ext-dlg-icon");
    gtk_box_append(GTK_BOX(headerWrap), this->headerIcon);

    GtkWidget* headerInfo = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_set_hexpand(headerInfo, TRUE);
    gtk_box_append(GTK_BOX(headerWrap), headerInfo);

    // Row 1: Title + Version pill + Status badge (+ Close X in standalone window)
    GtkWidget* titleRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    this->headerTitleLbl = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(this->headerTitleLbl), 0.0f);
    gtk_label_set_ellipsize(GTK_LABEL(this->headerTitleLbl), PANGO_ELLIPSIZE_END);
    gtk_widget_add_css_class(this->headerTitleLbl, "sersif-ext-dlg-title");
    gtk_box_append(GTK_BOX(titleRow), this->headerTitleLbl);

    this->headerVersionBadge = gtk_label_new("");
    gtk_widget_add_css_class(this->headerVersionBadge, "sersif-ext-dlg-version");
    gtk_box_append(GTK_BOX(titleRow), this->headerVersionBadge);

    this->headerStatusBadge = gtk_label_new("");
    gtk_widget_add_css_class(this->headerStatusBadge, "sersif-ext-dlg-status");
    gtk_box_append(GTK_BOX(titleRow), this->headerStatusBadge);

    GtkWidget* hdrSpacer = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_hexpand(hdrSpacer, TRUE);
    gtk_box_append(GTK_BOX(titleRow), hdrSpacer);

    if (includeHeaderCloseBtn) {
        GtkWidget* closeBtn = gtk_button_new_with_label("✕");
        gtk_widget_set_tooltip_text(closeBtn, _("Close"));
        gtk_widget_add_css_class(closeBtn, "sersif-ext-dlg-close-btn");
        g_signal_connect(
                closeBtn, "clicked",
                G_CALLBACK(+[](GtkButton*, gpointer data) { static_cast<ExtensionDetailsDialog*>(data)->close(); }),
                this);
        gtk_box_append(GTK_BOX(titleRow), closeBtn);
    }
    gtk_box_append(GTK_BOX(headerInfo), titleRow);

    // Row 2: Publisher + Verified + Downloads + Golden Stars
    GtkWidget* metaRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    this->headerPublisherLbl = gtk_label_new("");
    gtk_widget_add_css_class(this->headerPublisherLbl, "sersif-ext-dlg-publisher");
    gtk_box_append(GTK_BOX(metaRow), this->headerPublisherLbl);

    this->headerVerifiedBadge = gtk_label_new("");
    gtk_widget_add_css_class(this->headerVerifiedBadge, "sersif-ext-dlg-verified");
    gtk_box_append(GTK_BOX(metaRow), this->headerVerifiedBadge);

    this->headerDownloadsLbl = gtk_label_new("");
    gtk_widget_add_css_class(this->headerDownloadsLbl, "sersif-ext-dlg-downloads");
    gtk_box_append(GTK_BOX(metaRow), this->headerDownloadsLbl);

    this->headerRatingLbl = gtk_label_new("");
    gtk_widget_add_css_class(this->headerRatingLbl, "sersif-ext-dlg-stars");
    gtk_box_append(GTK_BOX(metaRow), this->headerRatingLbl);
    gtk_box_append(GTK_BOX(headerInfo), metaRow);

    // Row 3: 1-line summary
    this->headerSummaryLbl = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(this->headerSummaryLbl), 0.0f);
    gtk_label_set_ellipsize(GTK_LABEL(this->headerSummaryLbl), PANGO_ELLIPSIZE_END);
    gtk_label_set_line_wrap(GTK_LABEL(this->headerSummaryLbl), FALSE);
    gtk_widget_add_css_class(this->headerSummaryLbl, "sersif-ext-dlg-summary");
    gtk_box_append(GTK_BOX(headerInfo), this->headerSummaryLbl);

    // Row 4: Action buttons + progress + status
    GtkWidget* actionsWrap = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    this->headerActionsBox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_box_append(GTK_BOX(actionsWrap), this->headerActionsBox);

    this->actionProgressBar = gtk_progress_bar_new();
    gtk_widget_set_size_request(this->actionProgressBar, 140, -1);
    gtk_widget_set_valign(this->actionProgressBar, GTK_ALIGN_CENTER);
    gtk_widget_set_no_show_all(this->actionProgressBar, TRUE);
    gtk_widget_hide(this->actionProgressBar);
    gtk_box_append(GTK_BOX(actionsWrap), this->actionProgressBar);

    this->actionStatusLbl = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(this->actionStatusLbl), 0.0f);
    gtk_label_set_ellipsize(GTK_LABEL(this->actionStatusLbl), PANGO_ELLIPSIZE_END);
    gtk_widget_add_css_class(this->actionStatusLbl, "sersif-ext-dlg-muted");
    gtk_box_append(GTK_BOX(actionsWrap), this->actionStatusLbl);
    gtk_box_append(GTK_BOX(headerInfo), actionsWrap);

    // 2. Main Split Body (~70% Main Sub-tabs | ~30% / 260px Metadata Sidebar)
    GtkWidget* bodySplit = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_vexpand(bodySplit, TRUE);
    gtk_box_append(GTK_BOX(root), bodySplit);

    // Main column
    GtkWidget* leftCol = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_hexpand(leftCol, TRUE);
    gtk_widget_set_vexpand(leftCol, TRUE);
    gtk_box_append(GTK_BOX(bodySplit), leftCol);

    this->mainStack = gtk_stack_new();
    gtk_stack_set_transition_type(GTK_STACK(this->mainStack), GTK_STACK_TRANSITION_TYPE_CROSSFADE);
    gtk_stack_set_transition_duration(GTK_STACK(this->mainStack), 140);
    gtk_widget_set_vexpand(this->mainStack, TRUE);

    GtkWidget* switcher = gtk_stack_switcher_new();
    gtk_stack_switcher_set_stack(GTK_STACK_SWITCHER(switcher), GTK_STACK(this->mainStack));
    gtk_widget_add_css_class(switcher, "sersif-ext-dlg-tabs");
    gtk_box_append(GTK_BOX(leftCol), switcher);
    gtk_box_append(GTK_BOX(leftCol), this->mainStack);

    const std::string loc = currentLocale();

    // Sub-tab 1: Details (README.md + inline screenshots)
    this->detailsScrollWin = gtk_scrolled_window_new(nullptr, nullptr);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(this->detailsScrollWin), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    this->detailsBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_set_margin_top(this->detailsBox, 16);
    gtk_widget_set_margin_bottom(this->detailsBox, 18);
    gtk_widget_set_margin_start(this->detailsBox, 20);
    gtk_widget_set_margin_end(this->detailsBox, 20);
    gtk_container_add(GTK_CONTAINER(this->detailsScrollWin), this->detailsBox);
    gtk_stack_add_titled(GTK_STACK(this->mainStack), this->detailsScrollWin, "details",
                         trLoc(loc, "DETAILS", "التفاصيل", "DÉTAILS").c_str());

    // Sub-tab 2: Features
    this->featuresScrollWin = gtk_scrolled_window_new(nullptr, nullptr);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(this->featuresScrollWin), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    this->featuresBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_set_margin_top(this->featuresBox, 16);
    gtk_widget_set_margin_bottom(this->featuresBox, 18);
    gtk_widget_set_margin_start(this->featuresBox, 20);
    gtk_widget_set_margin_end(this->featuresBox, 20);
    gtk_container_add(GTK_CONTAINER(this->featuresScrollWin), this->featuresBox);
    gtk_stack_add_titled(GTK_STACK(this->mainStack), this->featuresScrollWin, "features",
                         trLoc(loc, "FEATURES", "الميزات", "FONCTIONNALITÉS").c_str());

    // Sub-tab 3: Changelog
    this->changelogScrollWin = gtk_scrolled_window_new(nullptr, nullptr);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(this->changelogScrollWin), GTK_POLICY_NEVER,
                                   GTK_POLICY_AUTOMATIC);
    this->changelogMarkupLbl = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(this->changelogMarkupLbl), 0.0f);
    gtk_label_set_yalign(GTK_LABEL(this->changelogMarkupLbl), 0.0f);
    gtk_label_set_line_wrap(GTK_LABEL(this->changelogMarkupLbl), TRUE);
    gtk_label_set_line_wrap_mode(GTK_LABEL(this->changelogMarkupLbl), PANGO_WRAP_WORD_CHAR);
    gtk_label_set_selectable(GTK_LABEL(this->changelogMarkupLbl), TRUE);
    gtk_widget_set_margin_top(this->changelogMarkupLbl, 16);
    gtk_widget_set_margin_bottom(this->changelogMarkupLbl, 18);
    gtk_widget_set_margin_start(this->changelogMarkupLbl, 20);
    gtk_widget_set_margin_end(this->changelogMarkupLbl, 20);
    gtk_widget_add_css_class(this->changelogMarkupLbl, "sersif-ext-dlg-markdown");
    gtk_container_add(GTK_CONTAINER(this->changelogScrollWin), this->changelogMarkupLbl);
    gtk_stack_add_titled(GTK_STACK(this->mainStack), this->changelogScrollWin, "changelog",
                         trLoc(loc, "CHANGELOG", "سجل التغييرات", "HISTORIQUE").c_str());

    // Metadata Sidebar (~30%, 260px)
    this->sideScrollWin = gtk_scrolled_window_new(nullptr, nullptr);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(this->sideScrollWin), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_size_request(this->sideScrollWin, 260, -1);
    gtk_widget_add_css_class(this->sideScrollWin, "sersif-ext-dlg-sidebar");
    gtk_box_append(GTK_BOX(bodySplit), this->sideScrollWin);

    this->metadataBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_set_margin_top(this->metadataBox, 16);
    gtk_widget_set_margin_bottom(this->metadataBox, 18);
    gtk_widget_set_margin_start(this->metadataBox, 14);
    gtk_widget_set_margin_end(this->metadataBox, 14);
    gtk_container_add(GTK_CONTAINER(this->sideScrollWin), this->metadataBox);
}

void ExtensionDetailsDialog::applyThemeCss() {
    const auto p = resolveThemeColors(this->control);
    if (!this->cssProvider) {
        this->cssProvider = gtk_css_provider_new();
        if (GdkScreen* screen = gdk_screen_get_default()) {
            gtk_style_context_add_provider_for_screen(screen, GTK_STYLE_PROVIDER(this->cssProvider),
                                                      GTK_STYLE_PROVIDER_PRIORITY_USER);
        }
    }

    static const char* const kCssFmt =
            "window#sersifExtensionDetailsDialog, #sersifExtensionDetailsPage { background-color: %s; color: %s; }\n"
            ".sersif-ext-dlg-tabbar { background-color: %s; border-bottom: 1px solid %s; min-height: 34px; padding: 0 8px; }\n"
            ".sersif-ext-dlg-tabbar-pill { background-color: %s; border-top: 2px solid %s; border-left: 1px solid %s; border-right: 1px solid %s; padding: 4px 10px; }\n"
            ".sersif-ext-dlg-tabbar-title { font-size: 12px; font-weight: 600; color: %s; }\n"
            ".sersif-ext-dlg-header { background-color: %s; border-bottom: 1px solid %s; padding: 18px 22px; }\n"
            ".sersif-ext-dlg-title { font-size: 18px; font-weight: 700; color: %s; }\n"
            ".sersif-ext-dlg-version { background-color: %s; color: %s; border: 1px solid %s; border-radius: 999px; padding: 2px 9px; font-size: 11px; font-weight: 600; }\n"
            ".sersif-ext-dlg-status { background-color: %s; color: %s; border: 1px solid %s; border-radius: 999px; padding: 2px 9px; font-size: 11px; font-weight: 600; }\n"
            ".sersif-ext-dlg-publisher { font-size: 12.5px; font-weight: 600; color: %s; }\n"
            ".sersif-ext-dlg-verified { background-color: %s; color: %s; border: 1px solid %s; border-radius: 999px; padding: 1px 8px; font-size: 11px; font-weight: 600; }\n"
            ".sersif-ext-dlg-downloads { font-size: 12px; color: %s; font-weight: 600; }\n"
            ".sersif-ext-dlg-stars { font-size: 12.5px; color: %s; font-weight: 700; }\n"
            ".sersif-ext-dlg-summary { font-size: 13px; color: %s; }\n"
            ".sersif-ext-dlg-muted { font-size: 12px; color: %s; }\n"
            ".sersif-ext-dlg-close-btn { background: transparent; background-image: none; border: 1px solid transparent; color: %s; border-radius: 6px; padding: 2px 8px; font-weight: 700; }\n"
            ".sersif-ext-dlg-close-btn:hover { background-color: %s; color: %s; }\n"
            ".sersif-ext-dlg-tabs { background-color: %s; border-bottom: 1px solid %s; padding: 0 16px; }\n"
            ".sersif-ext-dlg-tabs button { background: transparent; background-image: none; border: none; border-bottom: 2px solid transparent; border-radius: 0; padding: 8px 14px; color: %s; font-weight: 600; font-size: 12px; }\n"
            ".sersif-ext-dlg-tabs button:checked { color: %s; border-bottom: 2px solid %s; }\n"
            ".sersif-ext-dlg-sidebar { background-color: %s; border-left: 1px solid %s; }\n"
            ".sersif-ext-dlg-sidebar:dir(rtl) { border-left: none; border-right: 1px solid %s; }\n"
            ".sersif-ext-dlg-section-title { font-size: 11px; font-weight: 700; color: %s; }\n"
            ".sersif-ext-dlg-kv-key { font-size: 12px; color: %s; }\n"
            ".sersif-ext-dlg-kv-val { font-size: 12px; font-weight: 600; color: %s; }\n"
            ".sersif-ext-dlg-cat-pill { background-color: %s; color: %s; border: 1px solid %s; border-radius: 999px; padding: 2px 9px; font-size: 11px; }\n"
            ".sersif-ext-dlg-feature-card { background-color: %s; border: 1px solid %s; border-radius: 8px; padding: 10px 12px; }\n"
            ".sersif-ext-dlg-shot-card { background-color: %s; border: 1px solid %s; border-radius: 10px; padding: 8px; }\n"
            ".sersif-ext-dlg-markdown { font-size: 13px; color: %s; }\n"
            ".sersif-ext-dlg-btn { background-color: %s; background-image: none; border: 1px solid %s; color: %s; border-radius: 6px; padding: 5px 12px; font-weight: 600; font-size: 12px; }\n"
            ".sersif-ext-dlg-btn-primary { background-color: %s; background-image: none; border: 1px solid %s; color: %s; border-radius: 6px; padding: 5px 14px; font-weight: 700; font-size: 12px; }\n";

    gchar* css = g_strdup_printf(
            kCssFmt,
            p.bg, p.text,
            p.surfaceAlt, p.border,
            p.headerBg, p.accent, p.border, p.border,
            p.text,
            p.headerBg, p.border,
            p.text,
            p.pillWell, p.text, p.border,
            p.accent, p.accentText, p.accent,
            p.text,
            p.okBg, p.okFg, p.okFg,
            p.mutedText,
            p.starGold,
            p.mutedText,
            p.mutedText,
            p.mutedText,
            p.pillWell, p.text,
            p.headerBg, p.border,
            p.mutedText,
            p.text, p.accent,
            p.surfaceAlt, p.border,
            p.border,
            p.mutedText,
            p.mutedText,
            p.text,
            p.pillWell, p.text, p.border,
            p.surface, p.border,
            p.surface, p.border,
            p.text,
            p.surface, p.border, p.text,
            p.accent, p.accent, p.accentText);
    if (css) {
        gtk_css_provider_load_from_data(this->cssProvider, css, -1, nullptr);
        g_free(css);
    }
}

void ExtensionDetailsDialog::populateAll(bool resetTabAndScroll) {
    if (this->mainStack) {
        const std::string loc = currentLocale();
        if (this->detailsScrollWin) {
            gtk_container_child_set(GTK_CONTAINER(this->mainStack), this->detailsScrollWin, "title",
                                    trLoc(loc, "DETAILS", "التفاصيل", "DÉTAILS").c_str(), nullptr);
        }
        if (this->featuresScrollWin) {
            gtk_container_child_set(GTK_CONTAINER(this->mainStack), this->featuresScrollWin, "title",
                                    trLoc(loc, "FEATURES", "الميزات", "FONCTIONNALITÉS").c_str(), nullptr);
        }
        if (this->changelogScrollWin) {
            gtk_container_child_set(GTK_CONTAINER(this->mainStack), this->changelogScrollWin, "title",
                                    trLoc(loc, "CHANGELOG", "سجل التغييرات", "HISTORIQUE").c_str(), nullptr);
        }
        if (resetTabAndScroll) {
            gtk_stack_set_visible_child_name(GTK_STACK(this->mainStack), "details");
            resetScrollTop(this->detailsScrollWin);
            resetScrollTop(this->featuresScrollWin);
            resetScrollTop(this->changelogScrollWin);
            resetScrollTop(this->sideScrollWin);
        }
    }

    populateTabBar();
    populateHeader();
    populateActionButtons();
    populateDetailsTab();
    populateFeaturesTab();
    populateChangelogTab();
    populateMetadataSidebar();
    loadHeaderIcon();
}

void ExtensionDetailsDialog::populateTabBar() {
    if (!this->embeddedMode || !this->topTabTitleLbl) {
        return;
    }
    const std::string loc = currentLocale();
    const std::string prefix = trLoc(loc, "🧩 Extension: ", "🧩 الإضافة: ", "🧩 Extension : ");
    gtk_label_set_text(GTK_LABEL(this->topTabTitleLbl), (prefix + resolveTitle()).c_str());
}

void ExtensionDetailsDialog::populateHeader() {
    const std::string loc = currentLocale();
    const bool rtl = isRtlLocale();
    const std::string title = resolveTitle();
    if (this->window) {
        gtk_window_set_title(GTK_WINDOW(this->window), title.c_str());
    }
    gtk_label_set_text(GTK_LABEL(this->headerTitleLbl), title.c_str());
    setLabelStartAlign(this->headerTitleLbl, rtl);

    const std::string ver = resolveVersion();
    gtk_label_set_text(GTK_LABEL(this->headerVersionBadge), ver.empty() ? "" : ("v" + ver).c_str());
    gtk_widget_set_visible(this->headerVersionBadge, !ver.empty());

    if (context.installed) {
        gtk_label_set_text(GTK_LABEL(this->headerStatusBadge),
                           context.installed->enabled ? trLoc(loc, "Enabled", "مفعّلة", "Activée").c_str()
                                                      : trLoc(loc, "Disabled", "معطّلة", "Désactivée").c_str());
        gtk_widget_show(this->headerStatusBadge);
    } else {
        gtk_widget_hide(this->headerStatusBadge);
    }

    const std::string pub = resolvePublisher();
    gtk_label_set_text(GTK_LABEL(this->headerPublisherLbl), pub.c_str());

    if (resolveVerified()) {
        gtk_label_set_text(GTK_LABEL(this->headerVerifiedBadge),
                           (std::string("✓ ") + _("Verified")).c_str());
        gtk_widget_show(this->headerVerifiedBadge);
    } else {
        gtk_widget_hide(this->headerVerifiedBadge);
    }

    if (context.catalogEntry && context.catalogEntry->downloads > 0) {
        gtk_label_set_text(GTK_LABEL(this->headerDownloadsLbl),
                           ("⬇ " + formatDownloadsCount(context.catalogEntry->downloads)).c_str());
        gtk_widget_show(this->headerDownloadsLbl);
    } else {
        gtk_widget_hide(this->headerDownloadsLbl);
    }

    if (context.catalogEntry && (context.catalogEntry->rating > 0.0 || context.catalogEntry->ratingCount > 0)) {
        gtk_label_set_text(GTK_LABEL(this->headerRatingLbl),
                           formatRatingDisplay(context.catalogEntry->rating, context.catalogEntry->ratingCount).c_str());
        gtk_widget_show(this->headerRatingLbl);
    } else {
        gtk_widget_hide(this->headerRatingLbl);
    }

    const std::string summary = resolveSummary();
    gtk_label_set_text(GTK_LABEL(this->headerSummaryLbl), summary.c_str());
    setLabelStartAlign(this->headerSummaryLbl, rtl);
    gtk_widget_set_visible(this->headerSummaryLbl, !summary.empty());
    setLabelStartAlign(this->actionStatusLbl, rtl);
}

void ExtensionDetailsDialog::populateActionButtons() {
    clearContainer(this->headerActionsBox);
    const std::string extId = resolveExtensionId();
    const bool busy = this->actionInFlight.load() && (this->activeActionExtId.empty() || this->activeActionExtId == extId);

    if (context.installed) {
        const auto& rec = *context.installed;
        if (context.catalogEntry && context.catalogEntry->resolvePlatformPackage().has_value() &&
            context.catalogEntry->version != rec.manifest.version) {
            const std::string updLbl = std::string(_("Update")) + " (v" + context.catalogEntry->version + ")";
            GtkWidget* updBtn = gtk_button_new_with_label(updLbl.c_str());
            gtk_widget_set_can_focus(updBtn, FALSE);
            gtk_widget_add_css_class(updBtn, "sersif-ext-dlg-btn-primary");
            gtk_widget_set_sensitive(updBtn, !busy);
            g_signal_connect(
                    updBtn, "clicked",
                    G_CALLBACK(+[](GtkButton*, gpointer data) {
                        static_cast<ExtensionDetailsDialog*>(data)->triggerInstallOrUpdate();
                    }),
                    this);
            gtk_box_append(GTK_BOX(this->headerActionsBox), updBtn);
        }

        GtkWidget* toggleBtn = gtk_button_new_with_label(rec.enabled ? _("Disable") : _("Enable"));
        gtk_widget_set_can_focus(toggleBtn, FALSE);
        gtk_widget_add_css_class(toggleBtn, "sersif-ext-dlg-btn");
        gtk_widget_set_sensitive(toggleBtn, !busy);
        g_signal_connect(
                toggleBtn, "clicked",
                G_CALLBACK(+[](GtkButton*, gpointer data) {
                    static_cast<ExtensionDetailsDialog*>(data)->triggerToggleEnabled();
                }),
                this);
        gtk_box_append(GTK_BOX(this->headerActionsBox), toggleBtn);

        GtkWidget* uninstallBtn = gtk_button_new_with_label(_("Uninstall"));
        gtk_widget_set_can_focus(uninstallBtn, FALSE);
        gtk_widget_add_css_class(uninstallBtn, "destructive-action");
        gtk_widget_set_sensitive(uninstallBtn, !busy);
        g_signal_connect(
                uninstallBtn, "clicked",
                G_CALLBACK(+[](GtkButton*, gpointer data) {
                    static_cast<ExtensionDetailsDialog*>(data)->triggerUninstall();
                }),
                this);
        gtk_box_append(GTK_BOX(this->headerActionsBox), uninstallBtn);
    } else if (context.catalogEntry) {
        const bool compatible = context.catalogEntry->resolvePlatformPackage().has_value();
        GtkWidget* installBtn = gtk_button_new_with_label(compatible ? _("Install") : _("Incompatible"));
        gtk_widget_set_can_focus(installBtn, FALSE);
        gtk_widget_add_css_class(installBtn, compatible ? "sersif-ext-dlg-btn-primary" : "sersif-ext-dlg-btn");
        gtk_widget_set_sensitive(installBtn, compatible && !busy);
        g_signal_connect(
                installBtn, "clicked",
                G_CALLBACK(+[](GtkButton*, gpointer data) {
                    static_cast<ExtensionDetailsDialog*>(data)->triggerInstallOrUpdate();
                }),
                this);
        gtk_box_append(GTK_BOX(this->headerActionsBox), installBtn);
    }

    gtk_widget_show_all(this->headerActionsBox);
}

void ExtensionDetailsDialog::renderDetailsMarkdown(const std::string& markdown, const fs::path& localBaseDir,
                                                   const std::string& remoteBaseUrl) {
    if (!this->detailsBox) {
        return;
    }
    clearContainer(this->detailsBox);
    const bool rtl = isRtlLocale();

    auto flushText = [&](std::string& chunk) {
        if (chunk.find_first_not_of(" \t\r\n") == std::string::npos) {
            chunk.clear();
            return;
        }
        GtkWidget* lbl = gtk_label_new("");
        setLabelStartAlign(lbl, rtl);
        gtk_label_set_yalign(GTK_LABEL(lbl), 0.0f);
        gtk_label_set_line_wrap(GTK_LABEL(lbl), TRUE);
        gtk_label_set_line_wrap_mode(GTK_LABEL(lbl), PANGO_WRAP_WORD_CHAR);
        gtk_label_set_selectable(GTK_LABEL(lbl), TRUE);
        gtk_widget_add_css_class(lbl, "sersif-ext-dlg-markdown");
        gtk_label_set_markup(GTK_LABEL(lbl), markdownToSafePangoMarkup(chunk).c_str());
        gtk_box_append(GTK_BOX(this->detailsBox), lbl);
        chunk.clear();
    };

    std::string textBuf;
    size_t pos = 0;
    while (pos <= markdown.size()) {
        const size_t nl = markdown.find('\n', pos);
        const std::string_view line = (nl == std::string::npos) ? std::string_view(markdown).substr(pos)
                                                                : std::string_view(markdown).substr(pos, nl - pos);
        std::string alt;
        std::string src;
        if (parseSafeMarkdownImageLine(line, alt, src)) {
            flushText(textBuf);

            GtkWidget* card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
            gtk_widget_add_css_class(card, "sersif-ext-dlg-shot-card");
            gtk_widget_set_halign(card, GTK_ALIGN_START);

            GtkWidget* img = gtk_image_new();
            gtk_box_append(GTK_BOX(card), img);

            if (!alt.empty()) {
                GtkWidget* cap = gtk_label_new(alt.c_str());
                setLabelStartAlign(cap, rtl);
                gtk_label_set_line_wrap(GTK_LABEL(cap), TRUE);
                gtk_widget_add_css_class(cap, "sersif-ext-dlg-muted");
                gtk_box_append(GTK_BOX(card), cap);
            }
            gtk_box_append(GTK_BOX(this->detailsBox), card);

            bool loadedLocal = false;
            if (!localBaseDir.empty()) {
                if (auto imgPath = srb::ext::resolveSafeExtensionAssetPath(localBaseDir, src)) {
                    std::error_code ec;
                    if (fs::exists(*imgPath, ec)) {
                        const auto u8 = imgPath->u8string();
                        const std::string pStr(reinterpret_cast<const char*>(u8.data()), u8.size());
                        if (GdkPixbuf* pb = gdk_pixbuf_new_from_file_at_scale(pStr.c_str(), 680, -1, TRUE, nullptr)) {
                            gtk_image_set_from_pixbuf(GTK_IMAGE(img), pb);
                            g_object_unref(pb);
                            loadedLocal = true;
                        }
                    }
                }
            }
            if (!loadedLocal && !remoteBaseUrl.empty()) {
                const std::string imgUrl = remoteBaseUrl + src;
                auto aliveFlag = this->alive;
                const uint64_t epoch = this->contentEpoch;
                GtkImage* targetImg = GTK_IMAGE(img);
                std::thread([this, imgUrl, aliveFlag, epoch, targetImg]() {
                    srb::net::HttpRequestOptions opts;
                    opts.maxBytes = 4U * 1024U * 1024U;
                    opts.allowFileUrl = srb::net::isLocalPathOrFileUrl(imgUrl);
                    opts.computeSha256 = false;
                    auto res = srb::net::HttpClient::getString(imgUrl, opts);
                    if (!res.ok || res.body.empty()) {
                        return;
                    }
                    struct ShotMsg {
                        ExtensionDetailsDialog* self;
                        std::shared_ptr<std::atomic_bool> alive;
                        uint64_t epoch;
                        GtkImage* img;
                        std::string bytes;
                    };
                    g_idle_add(
                            +[](gpointer data) -> gboolean {
                                auto* m = static_cast<ShotMsg*>(data);
                                if (m->alive && m->alive->load() && m->self && m->epoch == m->self->contentEpoch &&
                                    m->img) {
                                    if (GdkPixbuf* pb = loadPixbufFromBytes(m->bytes, 680, -1)) {
                                        gtk_image_set_from_pixbuf(m->img, pb);
                                        g_object_unref(pb);
                                    }
                                }
                                delete m;
                                return G_SOURCE_REMOVE;
                            },
                            new ShotMsg{this, aliveFlag, epoch, targetImg, std::move(res.body)});
                }).detach();
            }
        } else {
            if (!textBuf.empty()) {
                textBuf.push_back('\n');
            }
            textBuf.append(line.data(), line.size());
        }

        if (nl == std::string::npos) {
            break;
        }
        pos = nl + 1;
    }
    flushText(textBuf);
    gtk_widget_show_all(this->detailsBox);
}

void ExtensionDetailsDialog::populateDetailsTab() {
    const std::string remoteBase =
            (context.catalogEntry && !context.catalogEntry->readmeUrl.empty())
                    ? resolveUrlDirPrefix(context.catalogEntry->readmeUrl)
                    : std::string{};

    if (context.installed && !context.installed->manifest.readme.empty()) {
        if (auto p = srb::ext::resolveSafeExtensionAssetPath(context.installed->manifest.installDir,
                                                             context.installed->manifest.readme)) {
            if (auto md = readLocalUtf8File(*p)) {
                renderDetailsMarkdown(*md, context.installed->manifest.installDir, remoteBase);
                return;
            }
        }
    }

    std::string fallback = "# " + resolveTitle() + "\n\n" + resolveSummary();
    if (context.catalogEntry && !context.catalogEntry->readmeUrl.empty()) {
        renderDetailsMarkdown(std::string(_("Loading README...")), {}, {});
        fetchRemoteTextAsync(context.catalogEntry->readmeUrl, nullptr, std::move(fallback), true);
        return;
    }

    renderDetailsMarkdown(fallback, {}, remoteBase);
}

void ExtensionDetailsDialog::populateFeaturesTab() {
    clearContainer(this->featuresBox);
    const bool rtl = isRtlLocale();

    auto addSectionCard = [&](const std::string& title, const std::vector<std::string>& lines) {
        if (lines.empty()) {
            return;
        }
        GtkWidget* card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
        gtk_widget_add_css_class(card, "sersif-ext-dlg-feature-card");

        GtkWidget* hdr = gtk_label_new(title.c_str());
        setLabelStartAlign(hdr, rtl);
        gtk_widget_add_css_class(hdr, "sersif-ext-dlg-section-title");
        gtk_box_append(GTK_BOX(card), hdr);

        for (const auto& line: lines) {
            GtkWidget* row = gtk_label_new(("• " + line).c_str());
            setLabelStartAlign(row, rtl);
            gtk_label_set_line_wrap(GTK_LABEL(row), TRUE);
            gtk_box_append(GTK_BOX(card), row);
        }
        gtk_box_append(GTK_BOX(this->featuresBox), card);
    };

    const std::string loc = currentLocale();
    if (context.installed) {
        const auto& m = context.installed->manifest;
        const auto& c = m.contributes;

        std::vector<std::string> toolLines;
        for (const auto& t: c.toolbarTools) {
            std::string s = t.label.resolve(loc) + " (" + t.defaultToolbar + ")";
            const std::string desc = t.description.resolve(loc);
            if (!desc.empty()) {
                s += " — " + desc;
            }
            toolLines.push_back(std::move(s));
        }
        addSectionCard(_("Toolbar Tools"), toolLines);

        if (!c.shapesMenu.empty()) {
            GtkWidget* shapesCard = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
            gtk_widget_add_css_class(shapesCard, "sersif-ext-dlg-feature-card");

            const std::string hdrTxt = std::string(_("Shapes Menu")) + " (" + std::to_string(c.shapesMenu.size()) + ")";
            GtkWidget* hdr = gtk_label_new(hdrTxt.c_str());
            setLabelStartAlign(hdr, rtl);
            gtk_widget_add_css_class(hdr, "sersif-ext-dlg-section-title");
            gtk_box_append(GTK_BOX(shapesCard), hdr);

            std::map<std::string, std::vector<std::string>> grouped;
            std::vector<std::string> groupOrder;
            for (const auto& sh: c.shapesMenu) {
                const std::string g = sh.group.empty() ? m.name : sh.group;
                if (grouped.find(g) == grouped.end()) {
                    groupOrder.push_back(g);
                }
                grouped[g].push_back(sh.label.resolve(loc));
            }

            for (const auto& g: groupOrder) {
                const auto& items = grouped[g];
                const std::string catHdr = localizeShapeCategoryTitle(g) + " (" + std::to_string(items.size()) + ")";
                GtkWidget* gLbl = gtk_label_new(catHdr.c_str());
                setLabelStartAlign(gLbl, rtl);
                gtk_widget_add_css_class(gLbl, "sersif-ext-dlg-kv-val");
                gtk_box_append(GTK_BOX(shapesCard), gLbl);

                GtkWidget* flow = gtk_flow_box_new();
                gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(flow), GTK_SELECTION_NONE);
                gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(flow), 4);
                gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(flow), 6);
                for (const auto& label: items) {
                    GtkWidget* pill = gtk_label_new(label.c_str());
                    gtk_widget_add_css_class(pill, "sersif-ext-dlg-cat-pill");
                    gtk_container_add(GTK_CONTAINER(flow), pill);
                }
                gtk_box_append(GTK_BOX(shapesCard), flow);
            }
            gtk_box_append(GTK_BOX(this->featuresBox), shapesCard);
        }

        std::vector<std::string> cmdLines;
        for (const auto& cmd: c.commandPalette) {
            std::string s = cmd.title.resolve(loc);
            if (!cmd.keybinding.empty()) {
                s += " [" + cmd.keybinding + "]";
            }
            cmdLines.push_back(std::move(s));
        }
        addSectionCard(_("Command Palette"), cmdLines);

        std::vector<std::string> selLines;
        for (const auto& sa: c.selectionBarActions) {
            selLines.push_back(sa.tooltip.resolve(loc) + " (" + sa.id + ")");
        }
        addSectionCard(_("Selection Bar Actions"), selLines);

        std::vector<std::string> pdfLines;
        for (const auto& pa: c.pdfDockActions) {
            pdfLines.push_back(pa.label.resolve(loc) + " (" + pa.location + ")");
        }
        addSectionCard(_("PDF Dock Actions"), pdfLines);

        std::vector<std::string> panelLines;
        for (const auto& sp: c.sidePanels) {
            panelLines.push_back(sp.title.resolve(loc) + " (" + sp.kind + ")");
        }
        addSectionCard(_("Side Panels"), panelLines);

        std::vector<std::string> capLines;
        capLines.push_back(std::string(_("Network")) + ": " +
                           (m.capabilities.network == "none" ? std::string(_("Offline only (none)"))
                                                             : m.capabilities.network));
        capLines.push_back(std::string(_("Filesystem")) + ": " + m.capabilities.filesystem);
        if (!m.capabilities.boardWrite.empty()) {
            std::string bw;
            for (size_t i = 0; i < m.capabilities.boardWrite.size(); ++i) {
                if (i > 0) bw += ", ";
                bw += m.capabilities.boardWrite[i];
            }
            capLines.push_back(std::string(_("Board Write")) + ": " + bw);
        }
        capLines.push_back(std::string(_("Clipboard")) + ": " +
                           (m.capabilities.clipboard ? std::string(_("Allowed")) : std::string(_("Disabled"))));
        addSectionCard(_("Capabilities & Permissions"), capLines);
    } else if (context.catalogEntry) {
        std::vector<std::string> previewLines;
        previewLines.push_back(std::string(_("Runtime")) + ": " + context.catalogEntry->runtimeKind);
        previewLines.push_back(std::string(_("Platform")) + ": " +
                               (context.catalogEntry->resolvePlatformPackage()
                                        ? context.catalogEntry->resolvePlatformPackage()->targetPlatform
                                        : std::string(_("Incompatible"))));
        previewLines.push_back(_("Install this extension to view its full contributed tools, shapes, and permissions."));
        addSectionCard(_("Extension Overview"), previewLines);
    }

    gtk_widget_show_all(this->featuresBox);
}

void ExtensionDetailsDialog::populateChangelogTab() {
    const bool rtl = isRtlLocale();
    setLabelStartAlign(this->changelogMarkupLbl, rtl);

    if (context.installed && !context.installed->manifest.changelog.empty()) {
        if (auto p = srb::ext::resolveSafeExtensionAssetPath(context.installed->manifest.installDir,
                                                             context.installed->manifest.changelog)) {
            if (auto md = readLocalUtf8File(*p)) {
                gtk_label_set_markup(GTK_LABEL(this->changelogMarkupLbl), markdownToSafePangoMarkup(*md).c_str());
                return;
            }
        }
    }

    std::string fallback = std::string("## v") + resolveVersion() + "\n\n" + _("No changelog entries provided.");
    if (context.catalogEntry && !context.catalogEntry->changelogUrl.empty()) {
        gtk_label_set_markup(GTK_LABEL(this->changelogMarkupLbl),
                             markdownToSafePangoMarkup(std::string(_("Loading changelog..."))).c_str());
        fetchRemoteTextAsync(context.catalogEntry->changelogUrl, this->changelogMarkupLbl, std::move(fallback));
        return;
    }

    gtk_label_set_markup(GTK_LABEL(this->changelogMarkupLbl), markdownToSafePangoMarkup(fallback).c_str());
}

void ExtensionDetailsDialog::populateMetadataSidebar() {
    clearContainer(this->metadataBox);
    const std::string loc = currentLocale();
    const bool rtl = isRtlLocale();

    auto addSectionHeader = [&](const char* title) {
        GtkWidget* lbl = gtk_label_new(title);
        setLabelStartAlign(lbl, rtl);
        gtk_widget_add_css_class(lbl, "sersif-ext-dlg-section-title");
        gtk_box_append(GTK_BOX(this->metadataBox), lbl);
    };

    auto addKvRow = [&](const char* key, const std::string& val) {
        if (val.empty()) {
            return;
        }
        GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
        GtkWidget* kLbl = gtk_label_new(key);
        setLabelStartAlign(kLbl, rtl);
        gtk_widget_add_css_class(kLbl, "sersif-ext-dlg-kv-key");
        gtk_box_append(GTK_BOX(row), kLbl);

        GtkWidget* vLbl = gtk_label_new(val.c_str());
        setLabelEndAlign(vLbl, rtl);
        gtk_label_set_ellipsize(GTK_LABEL(vLbl), PANGO_ELLIPSIZE_MIDDLE);
        gtk_label_set_selectable(GTK_LABEL(vLbl), TRUE);
        gtk_widget_set_hexpand(vLbl, TRUE);
        gtk_widget_add_css_class(vLbl, "sersif-ext-dlg-kv-val");
        gtk_box_append(GTK_BOX(row), vLbl);

        gtk_box_append(GTK_BOX(this->metadataBox), row);
    };

    // 1. Installation
    addSectionHeader(_("INSTALLATION"));
    addKvRow(_("Identifier"), resolveExtensionId());
    addKvRow(_("Version"), resolveVersion());

    uint64_t sizeBytes = 0;
    std::string platformStr = "universal";
    if (context.catalogEntry) {
        if (auto pkg = context.catalogEntry->resolvePlatformPackage()) {
            platformStr = pkg->targetPlatform;
            sizeBytes = pkg->unpackedSizeBytes > 0 ? pkg->unpackedSizeBytes : pkg->sizeBytes;
        }
    }
    if (context.installed) {
        platformStr = context.installed->manifest.targetPlatform;
        if (sizeBytes == 0) {
            sizeBytes = computeDirectorySize(context.installed->manifest.installDir);
        }
    }
    addKvRow(_("Size"), formatBytesSize(sizeBytes));
    addKvRow(_("Platform"), platformStr);

    // 2. Marketplace
    addSectionHeader(_("MARKETPLACE"));
    const std::string pubDate = (context.catalogEntry && !context.catalogEntry->publishedAt.empty())
                                        ? context.catalogEntry->publishedAt
                                        : "—";
    const std::string updDate = (context.catalogEntry && !context.catalogEntry->updatedAt.empty())
                                        ? context.catalogEntry->updatedAt
                                        : "—";
    addKvRow(_("Published"), pubDate);
    addKvRow(trLoc(loc, "Last Released", "آخر إصدار", "Dernière version").c_str(), updDate);
    addKvRow(_("Downloads"),
             context.catalogEntry && context.catalogEntry->downloads > 0
                     ? formatDownloadsCount(context.catalogEntry->downloads)
                     : "—");
    addKvRow(_("Rating"),
             context.catalogEntry && (context.catalogEntry->rating > 0.0 || context.catalogEntry->ratingCount > 0)
                     ? formatRatingDisplay(context.catalogEntry->rating, context.catalogEntry->ratingCount)
                     : "—");

    // 3. Categories
    std::vector<std::string> cats;
    if (context.installed && !context.installed->manifest.categories.empty()) {
        cats = context.installed->manifest.categories;
    } else if (context.catalogEntry) {
        cats = context.catalogEntry->categories;
    }
    if (!cats.empty()) {
        addSectionHeader(_("CATEGORIES"));
        GtkWidget* flow = gtk_flow_box_new();
        gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(flow), GTK_SELECTION_NONE);
        gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(flow), 4);
        gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(flow), 6);
        for (const auto& cat: cats) {
            GtkWidget* pill = gtk_label_new(cat.c_str());
            gtk_widget_add_css_class(pill, "sersif-ext-dlg-cat-pill");
            gtk_container_add(GTK_CONTAINER(flow), pill);
        }
        gtk_box_append(GTK_BOX(this->metadataBox), flow);
    }

    // 4. License & Resources
    addSectionHeader(trLoc(loc, "LICENSE & RESOURCES", "الترخيص والموارد", "LICENCE & RESSOURCES").c_str());
    addKvRow(_("License"), resolveLicense());

    const std::string attr = resolveAttribution();
    if (!attr.empty()) {
        GtkWidget* attrLbl = gtk_label_new(attr.c_str());
        setLabelStartAlign(attrLbl, rtl);
        gtk_label_set_line_wrap(GTK_LABEL(attrLbl), TRUE);
        gtk_label_set_selectable(GTK_LABEL(attrLbl), TRUE);
        gtk_widget_add_css_class(attrLbl, "sersif-ext-dlg-muted");
        gtk_box_append(GTK_BOX(this->metadataBox), attrLbl);
    }

    const std::string repo = resolveRepository();
    if (!repo.empty()) {
        if (repo.rfind("https://", 0) == 0 || repo.rfind("http://", 0) == 0) {
            GtkWidget* linkBtn = gtk_link_button_new_with_label(repo.c_str(), _("Repository / Homepage"));
            gtk_widget_set_halign(linkBtn, GTK_ALIGN_START);
            gtk_box_append(GTK_BOX(this->metadataBox), linkBtn);
        } else {
            addKvRow(_("Repository"), repo);
        }
    }

    if (context.catalogEntry && !context.catalogEntry->noticeUrl.empty()) {
        const std::string& notice = context.catalogEntry->noticeUrl;
        const std::string noticeLabel = trLoc(loc, "Third-Party Notices", "إشعارات الجهات الخارجية", "Mentions légales");
        if (notice.rfind("https://", 0) == 0 || notice.rfind("http://", 0) == 0) {
            GtkWidget* noticeBtn = gtk_link_button_new_with_label(notice.c_str(), noticeLabel.c_str());
            gtk_widget_set_halign(noticeBtn, GTK_ALIGN_START);
            gtk_box_append(GTK_BOX(this->metadataBox), noticeBtn);
        } else {
            addKvRow(trLoc(loc, "Notices", "الإشعارات", "Mentions").c_str(), notice);
        }
    }

    gtk_widget_show_all(this->metadataBox);
}

void ExtensionDetailsDialog::loadHeaderIcon() {
    auto setDefaultIcon = [&]() {
        if (this->headerIcon) {
            gtk_image_set_from_icon_name(GTK_IMAGE(this->headerIcon), "sersif-act-extensions", GTK_ICON_SIZE_DIALOG);
            gtk_image_set_pixel_size(GTK_IMAGE(this->headerIcon), kDetailsIconSize);
        }
        if (this->topTabIcon) {
            gtk_image_set_from_icon_name(GTK_IMAGE(this->topTabIcon), "sersif-act-extensions", GTK_ICON_SIZE_MENU);
            gtk_image_set_pixel_size(GTK_IMAGE(this->topTabIcon), 16);
        }
    };

    if (context.installed && !context.installed->manifest.icon.empty()) {
        if (auto icoPath = srb::ext::resolveSafeExtensionAssetPath(context.installed->manifest.installDir,
                                                                   context.installed->manifest.icon)) {
            std::error_code ec;
            if (fs::exists(*icoPath, ec)) {
                const auto u8 = icoPath->u8string();
                const std::string pStr(reinterpret_cast<const char*>(u8.data()), u8.size());
                GError* err = nullptr;
                GdkPixbuf* pb = gdk_pixbuf_new_from_file_at_scale(pStr.c_str(), kDetailsIconSize, kDetailsIconSize, TRUE,
                                                                 &err);
                if (err) {
                    g_error_free(err);
                }
                if (pb) {
                    gtk_image_set_from_pixbuf(GTK_IMAGE(this->headerIcon), pb);
                    g_object_unref(pb);
                    if (this->topTabIcon) {
                        if (GdkPixbuf* sm = gdk_pixbuf_new_from_file_at_scale(pStr.c_str(), 16, 16, TRUE, nullptr)) {
                            gtk_image_set_from_pixbuf(GTK_IMAGE(this->topTabIcon), sm);
                            g_object_unref(sm);
                        }
                    }
                    return;
                }
            }
        }
    }

    setDefaultIcon();

    if (context.catalogEntry && !context.catalogEntry->iconUrl.empty()) {
        const std::string url = context.catalogEntry->iconUrl;
        auto aliveFlag = this->alive;
        const uint64_t epoch = this->contentEpoch;
        GtkImage* imgWidget = GTK_IMAGE(this->headerIcon);
        GtkImage* tabImgWidget = this->topTabIcon ? GTK_IMAGE(this->topTabIcon) : nullptr;
        std::thread([this, url, aliveFlag, epoch, imgWidget, tabImgWidget]() {
            srb::net::HttpRequestOptions opts;
            opts.maxBytes = 4U * 1024U * 1024U;
            opts.allowFileUrl = srb::net::isLocalPathOrFileUrl(url);
            opts.computeSha256 = false;
            auto res = srb::net::HttpClient::getString(url, opts);
            if (!res.ok || res.body.empty()) {
                return;
            }
            struct IconMsg {
                ExtensionDetailsDialog* self;
                std::shared_ptr<std::atomic_bool> alive;
                uint64_t epoch;
                GtkImage* img;
                GtkImage* tabImg;
                std::string bytes;
            };
            g_idle_add(
                    +[](gpointer data) -> gboolean {
                        auto* m = static_cast<IconMsg*>(data);
                        if (m->alive && m->alive->load() && m->self && m->epoch == m->self->contentEpoch) {
                            if (m->img) {
                                if (GdkPixbuf* pb = loadPixbufFromBytes(m->bytes, kDetailsIconSize)) {
                                    gtk_image_set_from_pixbuf(m->img, pb);
                                    g_object_unref(pb);
                                }
                            }
                            if (m->tabImg) {
                                if (GdkPixbuf* sm = loadPixbufFromBytes(m->bytes, 16)) {
                                    gtk_image_set_from_pixbuf(m->tabImg, sm);
                                    g_object_unref(sm);
                                }
                            }
                        }
                        delete m;
                        return G_SOURCE_REMOVE;
                    },
                    new IconMsg{this, aliveFlag, epoch, imgWidget, tabImgWidget, std::move(res.body)});
        }).detach();
    }
}

void ExtensionDetailsDialog::fetchRemoteTextAsync(const std::string& url, GtkWidget* targetLabel,
                                                  std::string fallbackText, bool renderAsDetails) {
    if (url.empty() || (!targetLabel && !renderAsDetails)) {
        return;
    }
    auto aliveFlag = this->alive;
    const uint64_t epoch = this->contentEpoch;
    const std::string remoteBase = renderAsDetails ? resolveUrlDirPrefix(url) : std::string{};
    std::thread([this, url, aliveFlag, epoch, targetLabel, renderAsDetails, remoteBase,
                 fallbackText = std::move(fallbackText)]() mutable {
        srb::net::HttpRequestOptions opts;
        opts.maxBytes = 1024U * 1024U;
        opts.allowFileUrl = srb::net::isLocalPathOrFileUrl(url);
        opts.computeSha256 = false;
        auto res = srb::net::HttpClient::getString(url, opts);

        struct TextMsg {
            ExtensionDetailsDialog* self;
            std::shared_ptr<std::atomic_bool> alive;
            uint64_t epoch;
            GtkWidget* label;
            bool renderAsDetails;
            std::string remoteBase;
            std::string markdown;
        };
        std::string md = (res.ok && !res.body.empty()) ? std::move(res.body) : std::move(fallbackText);
        g_idle_add(
                +[](gpointer data) -> gboolean {
                    auto* m = static_cast<TextMsg*>(data);
                    if (m->alive && m->alive->load() && m->self && m->epoch == m->self->contentEpoch) {
                        if (m->renderAsDetails) {
                            m->self->renderDetailsMarkdown(m->markdown, {}, m->remoteBase);
                        } else if (m->label) {
                            const std::string markup = markdownToSafePangoMarkup(m->markdown);
                            gtk_label_set_markup(GTK_LABEL(m->label), markup.c_str());
                        }
                    }
                    delete m;
                    return G_SOURCE_REMOVE;
                },
                new TextMsg{this, aliveFlag, epoch, targetLabel, renderAsDetails, remoteBase, std::move(md)});
    }).detach();
}

void ExtensionDetailsDialog::refreshFromService() {
    ++this->contentEpoch;
    if (this->control && this->control->getExtensionService()) {
        this->context.installed = this->control->getExtensionService()->findExtension(resolveExtensionId());
    }
    populateAll(false);
    if (this->context.onStateChanged) {
        this->context.onStateChanged();
    }
}

void ExtensionDetailsDialog::triggerInstallOrUpdate() {
    if (!this->control || !this->control->getExtensionInstaller() || !this->context.catalogEntry) {
        return;
    }
    if (this->actionInFlight.exchange(true)) {
        return;
    }
    const auto entry = *this->context.catalogEntry;
    this->activeActionExtId = entry.id;
    populateActionButtons();
    gtk_label_set_text(GTK_LABEL(this->actionStatusLbl), _("Downloading and verifying package..."));
    gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(this->actionProgressBar), 0.0);
    gtk_widget_show(this->actionProgressBar);

    auto* installer = this->control->getExtensionInstaller();
    auto aliveFlag = this->alive;
    const auto pkgOpt = entry.resolvePlatformPackage();
    const bool allowFile = pkgOpt && srb::net::isLocalPathOrFileUrl(pkgOpt->downloadUrl);

    std::thread([this, installer, aliveFlag, entry, allowFile]() {
        srb::ext::InstallOptions opts;
        opts.allowFileUrl = allowFile;
        opts.onProgress = [this, aliveFlag, extId = entry.id](uint64_t dl, uint64_t total) {
            const double frac = (total > 0) ? std::clamp(static_cast<double>(dl) / static_cast<double>(total), 0.0, 1.0)
                                            : 0.5;
            struct ProgMsg {
                ExtensionDetailsDialog* self;
                std::shared_ptr<std::atomic_bool> alive;
                std::string extId;
                double frac;
            };
            g_idle_add(
                    +[](gpointer data) -> gboolean {
                        auto* m = static_cast<ProgMsg*>(data);
                        if (m->alive && m->alive->load() && m->self &&
                            m->self->resolveExtensionId() == m->extId) {
                            gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(m->self->actionProgressBar), m->frac);
                        }
                        delete m;
                        return G_SOURCE_REMOVE;
                    },
                    new ProgMsg{this, aliveFlag, extId, frac});
        };

        auto res = installer->installFromMarketplace(entry, opts);
        struct DoneMsg {
            ExtensionDetailsDialog* self;
            std::shared_ptr<std::atomic_bool> alive;
            std::string extId;
            srb::ext::InstallResult res;
        };
        g_idle_add(
                +[](gpointer data) -> gboolean {
                    auto* m = static_cast<DoneMsg*>(data);
                    if (m->alive && m->alive->load() && m->self) {
                        m->self->actionInFlight.store(false);
                        m->self->activeActionExtId.clear();
                        gtk_widget_hide(m->self->actionProgressBar);
                        if (m->self->resolveExtensionId() == m->extId) {
                            if (m->res.ok) {
                                const std::string msg =
                                        std::string(_("Installed: ")) + m->res.extensionId + " v" + m->res.version;
                                gtk_label_set_text(GTK_LABEL(m->self->actionStatusLbl), msg.c_str());
                                m->self->refreshFromService();
                            } else {
                                gtk_label_set_text(GTK_LABEL(m->self->actionStatusLbl), m->res.errorMessage.c_str());
                                m->self->populateActionButtons();
                            }
                        } else if (m->self->context.onStateChanged) {
                            m->self->context.onStateChanged();
                        }
                    }
                    delete m;
                    return G_SOURCE_REMOVE;
                },
                new DoneMsg{this, aliveFlag, entry.id, std::move(res)});
    }).detach();
}

void ExtensionDetailsDialog::triggerToggleEnabled() {
    if (!this->control || !this->control->getExtensionService() || !this->context.installed) {
        return;
    }
    const bool nextEnabled = !this->context.installed->enabled;
    if (this->control->getExtensionService()->setExtensionEnabled(this->context.installed->manifest.id, nextEnabled)) {
        gtk_label_set_text(GTK_LABEL(this->actionStatusLbl),
                           nextEnabled ? _("Extension enabled.") : _("Extension disabled."));
        refreshFromService();
    }
}

void ExtensionDetailsDialog::triggerUninstall() {
    if (!this->control || !this->control->getExtensionInstaller() || !this->context.installed) {
        return;
    }
    std::string err;
    const std::string extId = this->context.installed->manifest.id;
    if (!this->control->getExtensionInstaller()->uninstall(extId, false, &err)) {
        gtk_label_set_text(GTK_LABEL(this->actionStatusLbl), err.c_str());
        return;
    }
    gtk_label_set_text(GTK_LABEL(this->actionStatusLbl), _("Extension uninstalled."));
    this->context.installed.reset();
    if (this->context.catalogEntry) {
        refreshFromService();
    } else {
        if (this->context.onStateChanged) {
            this->context.onStateChanged();
        }
        close();
    }
}
