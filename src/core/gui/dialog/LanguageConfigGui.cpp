#include "LanguageConfigGui.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string_view>
#include <utility>

#include <cairo.h>
#include <glib-object.h>
#include <glib.h>

#include "control/settings/Settings.h"
#include "util/PathUtil.h"
#include "util/StringUtils.h"
#include "util/SrbMsgBox.h"
#include "util/gtk4_helper.h"
#include "util/i18n.h"
#include "util/raii/CStringWrapper.h"
#include "util/raii/CairoWrappers.h"

#include "config.h"
#include "filesystem.h"

namespace {

struct LocaleDisplayMeta {
    const char* locale;
    const char* nativeName;
    const char* englishName;
};

constexpr LocaleDisplayMeta LOCALE_META_TABLE[] = {
        {"af_ZA", "Afrikaans", "Afrikaans (South Africa)"},
        {"ar", "العربية (المغرب)", "Arabic (Morocco)"},
        {"bn_BD", "বাংলা", "Bengali (Bangladesh)"},
        {"ca", "Català", "Catalan"},
        {"cs", "Čeština", "Czech"},
        {"da", "Dansk", "Danish"},
        {"de", "Deutsch", "German"},
        {"el", "Ελληνικά", "Greek"},
        {"en", "English", "English (US)"},
        {"en_GB", "English (UK)", "English (United Kingdom)"},
        {"eo_UY", "Esperanto", "Esperanto"},
        {"es", "Español", "Spanish"},
        {"eu", "Euskara", "Basque"},
        {"fi", "Suomi", "Finnish"},
        {"fr", "Français", "French"},
        {"gl", "Galego", "Galician"},
        {"he", "עברית", "Hebrew"},
        {"hi", "हिन्दी", "Hindi"},
        {"hu", "Magyar", "Hungarian"},
        {"id", "Bahasa Indonesia", "Indonesian"},
        {"it", "Italiano", "Italian"},
        {"ja", "日本語", "Japanese"},
        {"ka_GE", "ქართული", "Georgian"},
        {"ko", "한국어", "Korean"},
        {"ml_IN", "മലയാളം", "Malayalam (India)"},
        {"nl", "Nederlands", "Dutch"},
        {"no", "Norsk", "Norwegian"},
        {"pl", "Polski", "Polish"},
        {"pt_BR", "Português (Brasil)", "Portuguese (Brazil)"},
        {"pt_PT", "Português (Portugal)", "Portuguese (Portugal)"},
        {"ro", "Română", "Romanian"},
        {"ru", "Русский", "Russian"},
        {"si_LK", "සිංහල", "Sinhala (Sri Lanka)"},
        {"sl_SI", "Slovenščina", "Slovenian"},
        {"sv", "Svenska", "Swedish"},
        {"ta_IN", "தமிழ்", "Tamil (India)"},
        {"th", "ไทย", "Thai"},
        {"tr", "Türkçe", "Turkish"},
        {"uk_UA", "Українська", "Ukrainian"},
        {"vi", "Tiếng Việt", "Vietnamese"},
        {"zh_CN", "中文 (简体)", "Chinese (Simplified)"},
        {"zh_HK", "中文 (香港)", "Chinese (Hong Kong)"},
        {"zh_TW", "中文 (繁體)", "Chinese (Traditional)"},
};

const LocaleDisplayMeta* findLocaleMeta(std::string_view locale) {
    for (const auto& entry: LOCALE_META_TABLE) {
        if (locale == entry.locale) {
            return &entry;
        }
    }
    return nullptr;
}

std::string utf8Casefold(std::string_view input) {
    if (input.empty()) {
        return {};
    }
    srb::util::OwnedCString folded =
            srb::util::OwnedCString::assumeOwnership(g_utf8_casefold(input.data(), static_cast<gssize>(input.size())));
    return folded ? std::string(folded.get()) : std::string(input);
}

std::vector<std::string> tokenizeUtf8Query(std::string_view query) {
    std::string folded = utf8Casefold(query);
    std::vector<std::string> tokens;
    std::string cur;
    const char* p = folded.c_str();
    while (*p != '\0') {
        const gunichar ch = g_utf8_get_char(p);
        const char* next = g_utf8_next_char(p);
        if (g_unichar_isspace(ch)) {
            if (!cur.empty()) {
                tokens.push_back(std::move(cur));
                cur.clear();
            }
        } else {
            cur.append(p, static_cast<size_t>(next - p));
        }
        p = next;
    }
    if (!cur.empty()) {
        tokens.push_back(std::move(cur));
    }
    return tokens;
}

void setDirectionAwareXAlign(GtkWidget* label) {
    if (!label) {
        return;
    }
    const bool isRtl = (gtk_widget_get_direction(label) == GTK_TEXT_DIR_RTL);
    gtk_label_set_xalign(GTK_LABEL(label), isRtl ? 1.0f : 0.0f);
}

void setSourceHex(cairo_t* cr, uint32_t rgb, double alpha = 1.0) {
    const double r = static_cast<double>((rgb >> 16) & 0xFFU) / 255.0;
    const double g = static_cast<double>((rgb >> 8) & 0xFFU) / 255.0;
    const double b = static_cast<double>(rgb & 0xFFU) / 255.0;
    cairo_set_source_rgba(cr, r, g, b, alpha);
}

void fillRectHex(cairo_t* cr, double x, double y, double w, double h, uint32_t rgb) {
    setSourceHex(cr, rgb);
    cairo_rectangle(cr, x, y, w, h);
    cairo_fill(cr);
}

void appendRoundedRect(cairo_t* cr, double x, double y, double w, double h, double r) {
    const double rad = std::min(r, std::min(w, h) * 0.5);
    constexpr double deg = 0.017453292519943295;
    cairo_new_sub_path(cr);
    cairo_arc(cr, x + w - rad, y + rad, rad, -90.0 * deg, 0.0 * deg);
    cairo_arc(cr, x + w - rad, y + h - rad, rad, 0.0 * deg, 90.0 * deg);
    cairo_arc(cr, x + rad, y + h - rad, rad, 90.0 * deg, 180.0 * deg);
    cairo_arc(cr, x + rad, y + rad, rad, 180.0 * deg, 270.0 * deg);
    cairo_close_path(cr);
}

void drawFilledStar5(cairo_t* cr, double cx, double cy, double outerR, double innerR, uint32_t rgb) {
    constexpr double pi = 3.14159265358979323846;
    setSourceHex(cr, rgb);
    cairo_new_sub_path(cr);
    for (int i = 0; i < 10; ++i) {
        const double angle = -pi * 0.5 + i * (pi / 5.0);
        const double rad = (i % 2 == 0) ? outerR : innerR;
        const double px = cx + rad * std::cos(angle);
        const double py = cy + rad * std::sin(angle);
        if (i == 0) {
            cairo_move_to(cr, px, py);
        } else {
            cairo_line_to(cr, px, py);
        }
    }
    cairo_close_path(cr);
    cairo_fill(cr);
}

void drawTricolorH(cairo_t* cr, double w, double h, uint32_t top, uint32_t mid, uint32_t bot) {
    fillRectHex(cr, 0, 0, w, h / 3.0, top);
    fillRectHex(cr, 0, h / 3.0, w, h / 3.0, mid);
    fillRectHex(cr, 0, 2.0 * h / 3.0, w, h / 3.0, bot);
}

void drawTricolorV(cairo_t* cr, double w, double h, uint32_t left, uint32_t mid, uint32_t right) {
    fillRectHex(cr, 0, 0, w / 3.0, h, left);
    fillRectHex(cr, w / 3.0, 0, w / 3.0, h, mid);
    fillRectHex(cr, 2.0 * w / 3.0, 0, w / 3.0, h, right);
}

void drawNordicCross(cairo_t* cr, double w, double h, uint32_t bg, uint32_t fg, uint32_t inner = 0,
                     bool hasInner = false) {
    fillRectHex(cr, 0, 0, w, h, bg);
    const double cx = w * 0.36;
    const double cy = h * 0.50;
    const double arm = hasInner ? 3.4 : 2.6;
    fillRectHex(cr, cx - arm * 0.5, 0, arm, h, fg);
    fillRectHex(cr, 0, cy - arm * 0.5, w, arm, fg);
    if (hasInner) {
        const double iArm = 1.7;
        fillRectHex(cr, cx - iArm * 0.5, 0, iArm, h, inner);
        fillRectHex(cr, 0, cy - iArm * 0.5, w, iArm, inner);
    }
}

void drawIndianFlag(cairo_t* cr, double w, double h) {
    drawTricolorH(cr, w, h, 0xFF9933U, 0xFFFFFFU, 0x138808U);
    setSourceHex(cr, 0x000080U);
    cairo_set_line_width(cr, 0.85);
    cairo_arc(cr, w * 0.5, h * 0.5, 1.9, 0.0, 6.2831853);
    cairo_stroke(cr);
    cairo_arc(cr, w * 0.5, h * 0.5, 0.55, 0.0, 6.2831853);
    cairo_fill(cr);
}

void drawUnionJack(cairo_t* cr, double w, double h) {
    fillRectHex(cr, 0, 0, w, h, 0x012169U);
    setSourceHex(cr, 0xFFFFFFU);
    cairo_set_line_width(cr, 2.6);
    cairo_move_to(cr, 0, 0);
    cairo_line_to(cr, w, h);
    cairo_move_to(cr, w, 0);
    cairo_line_to(cr, 0, h);
    cairo_stroke(cr);

    setSourceHex(cr, 0xC8102EU);
    cairo_set_line_width(cr, 1.15);
    cairo_move_to(cr, 0, 0);
    cairo_line_to(cr, w, h);
    cairo_move_to(cr, w, 0);
    cairo_line_to(cr, 0, h);
    cairo_stroke(cr);

    fillRectHex(cr, w * 0.5 - 2.0, 0, 4.0, h, 0xFFFFFFU);
    fillRectHex(cr, 0, h * 0.5 - 2.0, w, 4.0, 0xFFFFFFU);
    fillRectHex(cr, w * 0.5 - 1.15, 0, 2.3, h, 0xC8102EU);
    fillRectHex(cr, 0, h * 0.5 - 1.15, w, 2.3, 0xC8102EU);
}

srb::util::CairoSurfaceSPtr renderLocaleFlagSurface(std::string_view locale) {
    constexpr double W = 22.0;
    constexpr double H = 15.0;
    constexpr int SCALE = 2;
    srb::util::CairoSurfaceSPtr surf(
            cairo_image_surface_create(CAIRO_FORMAT_ARGB32, static_cast<int>(W * SCALE), static_cast<int>(H * SCALE)),
            srb::util::adopt);
    cairo_surface_set_device_scale(surf.get(), SCALE, SCALE);
    srb::util::CairoSPtr cr(cairo_create(surf.get()), srb::util::adopt);

    cairo_save(cr.get());
    appendRoundedRect(cr.get(), 0.0, 0.0, W, H, 2.5);
    cairo_clip(cr.get());

    if (locale.empty()) {
        // System Default: crisp Cairo globe
        fillRectHex(cr.get(), 0, 0, W, H, 0x1E3A5FU);
        setSourceHex(cr.get(), 0x2563EBU);
        cairo_arc(cr.get(), W * 0.5, H * 0.5, 5.4, 0.0, 6.2831853);
        cairo_fill(cr.get());

        setSourceHex(cr.get(), 0xE0F2FEU, 0.92);
        cairo_set_line_width(cr.get(), 0.85);
        cairo_arc(cr.get(), W * 0.5, H * 0.5, 5.4, 0.0, 6.2831853);
        cairo_stroke(cr.get());
        cairo_move_to(cr.get(), W * 0.5 - 5.2, H * 0.5);
        cairo_line_to(cr.get(), W * 0.5 + 5.2, H * 0.5);
        cairo_move_to(cr.get(), W * 0.5, H * 0.5 - 5.4);
        cairo_line_to(cr.get(), W * 0.5, H * 0.5 + 5.4);
        cairo_stroke(cr.get());

        cairo_save(cr.get());
        cairo_translate(cr.get(), W * 0.5, H * 0.5);
        cairo_scale(cr.get(), 0.52, 1.0);
        cairo_arc(cr.get(), 0.0, 0.0, 5.4, 0.0, 6.2831853);
        cairo_restore(cr.get());
        setSourceHex(cr.get(), 0xE0F2FEU, 0.92);
        cairo_set_line_width(cr.get(), 0.75);
        cairo_stroke(cr.get());
    } else if (locale == "ar") {
        // Moroccan Flag: rich red #C1272D field with centered green #006233 5-pointed interlaced pentagram
        fillRectHex(cr.get(), 0, 0, W, H, 0xC1272DU);
        constexpr double pi = 3.14159265358979323846;
        const double cx = W * 0.5;
        const double cy = H * 0.5;
        const double r = 4.6;
        double vx[5]{};
        double vy[5]{};
        for (int k = 0; k < 5; ++k) {
            const double angle = -pi * 0.5 + k * (2.0 * pi / 5.0);
            vx[k] = cx + r * std::cos(angle);
            vy[k] = cy + r * std::sin(angle);
        }
        setSourceHex(cr.get(), 0x006233U);
        cairo_set_line_width(cr.get(), 1.35);
        cairo_set_line_join(cr.get(), CAIRO_LINE_JOIN_MITER);
        cairo_move_to(cr.get(), vx[0], vy[0]);
        for (int step = 1; step <= 5; ++step) {
            const int idx = (step * 2) % 5;
            cairo_line_to(cr.get(), vx[idx], vy[idx]);
        }
        cairo_close_path(cr.get());
        cairo_stroke(cr.get());
    } else if (locale == "fr") {
        drawTricolorV(cr.get(), W, H, 0x0055A4U, 0xFFFFFFU, 0xEF4135U);
    } else if (locale == "en") {
        fillRectHex(cr.get(), 0, 0, W, H, 0xFFFFFFU);
        const double sh = H / 7.0;
        for (int i = 0; i < 7; i += 2) {
            fillRectHex(cr.get(), 0, i * sh, W, sh, 0xB22234U);
        }
        fillRectHex(cr.get(), 0, 0, W * 0.46, sh * 4.0, 0x3C3B6EU);
        setSourceHex(cr.get(), 0xFFFFFFU);
        for (int r = 0; r < 3; ++r) {
            for (int c = 0; c < 4; ++c) {
                cairo_arc(cr.get(), 1.8 + c * 2.1, 1.8 + r * 2.3, 0.5, 0.0, 6.2831853);
                cairo_fill(cr.get());
            }
        }
    } else if (locale == "en_GB") {
        drawUnionJack(cr.get(), W, H);
    } else if (locale == "af_ZA") {
        fillRectHex(cr.get(), 0, 0, W, H * 0.5, 0xE03C31U);
        fillRectHex(cr.get(), 0, H * 0.5, W, H * 0.5, 0x001489U);
        setSourceHex(cr.get(), 0xFFFFFFU);
        cairo_set_line_width(cr.get(), 4.2);
        cairo_move_to(cr.get(), 0, 0);
        cairo_line_to(cr.get(), W * 0.45, H * 0.5);
        cairo_line_to(cr.get(), W, H * 0.5);
        cairo_move_to(cr.get(), 0, H);
        cairo_line_to(cr.get(), W * 0.45, H * 0.5);
        cairo_stroke(cr.get());

        setSourceHex(cr.get(), 0x007749U);
        cairo_set_line_width(cr.get(), 2.6);
        cairo_move_to(cr.get(), 0, 0);
        cairo_line_to(cr.get(), W * 0.45, H * 0.5);
        cairo_line_to(cr.get(), W, H * 0.5);
        cairo_move_to(cr.get(), 0, H);
        cairo_line_to(cr.get(), W * 0.45, H * 0.5);
        cairo_stroke(cr.get());

        setSourceHex(cr.get(), 0xFFB81CU);
        cairo_move_to(cr.get(), 0, 1.5);
        cairo_line_to(cr.get(), 7.2, H * 0.5);
        cairo_line_to(cr.get(), 0, H - 1.5);
        cairo_close_path(cr.get());
        cairo_fill(cr.get());

        setSourceHex(cr.get(), 0x000000U);
        cairo_move_to(cr.get(), 0, 2.8);
        cairo_line_to(cr.get(), 5.5, H * 0.5);
        cairo_line_to(cr.get(), 0, H - 2.8);
        cairo_close_path(cr.get());
        cairo_fill(cr.get());
    } else if (locale == "bn_BD") {
        fillRectHex(cr.get(), 0, 0, W, H, 0x006A4EU);
        setSourceHex(cr.get(), 0xF42A41U);
        cairo_arc(cr.get(), W * 0.45, H * 0.5, 4.3, 0.0, 6.2831853);
        cairo_fill(cr.get());
    } else if (locale == "ca") {
        const double sh = H / 9.0;
        for (int i = 0; i < 9; ++i) {
            fillRectHex(cr.get(), 0, i * sh, W, sh + 0.1, (i % 2 == 0) ? 0xFCDD09U : 0xDA121AU);
        }
    } else if (locale == "cs") {
        fillRectHex(cr.get(), 0, 0, W, H * 0.5, 0xFFFFFFU);
        fillRectHex(cr.get(), 0, H * 0.5, W, H * 0.5, 0xD7141AU);
        setSourceHex(cr.get(), 0x11457EU);
        cairo_move_to(cr.get(), 0, 0);
        cairo_line_to(cr.get(), W * 0.48, H * 0.5);
        cairo_line_to(cr.get(), 0, H);
        cairo_close_path(cr.get());
        cairo_fill(cr.get());
    } else if (locale == "da") {
        drawNordicCross(cr.get(), W, H, 0xC8102EU, 0xFFFFFFU);
    } else if (locale == "de") {
        drawTricolorH(cr.get(), W, H, 0x000000U, 0xDD0000U, 0xFFCE00U);
    } else if (locale == "el") {
        const double sh = H / 9.0;
        for (int i = 0; i < 9; ++i) {
            fillRectHex(cr.get(), 0, i * sh, W, sh + 0.1, (i % 2 == 0) ? 0x0D5EAFU : 0xFFFFFFU);
        }
        const double cw = sh * 5.0;
        fillRectHex(cr.get(), 0, 0, cw, cw, 0x0D5EAFU);
        fillRectHex(cr.get(), cw * 0.5 - 0.85, 0, 1.7, cw, 0xFFFFFFU);
        fillRectHex(cr.get(), 0, cw * 0.5 - 0.85, cw, 1.7, 0xFFFFFFU);
    } else if (locale == "eo_UY") {
        fillRectHex(cr.get(), 0, 0, W, H, 0x009900U);
        fillRectHex(cr.get(), 0, 0, W * 0.42, H * 0.55, 0xFFFFFFU);
        drawFilledStar5(cr.get(), W * 0.21, H * 0.275, 2.7, 1.05, 0x009900U);
    } else if (locale == "es") {
        fillRectHex(cr.get(), 0, 0, W, H * 0.25, 0xAA151BU);
        fillRectHex(cr.get(), 0, H * 0.25, W, H * 0.50, 0xF1BF00U);
        fillRectHex(cr.get(), 0, H * 0.75, W, H * 0.25, 0xAA151BU);
        fillRectHex(cr.get(), W * 0.26, H * 0.36, 2.6, 3.8, 0xAA151BU);
        fillRectHex(cr.get(), W * 0.28, H * 0.42, 1.6, 2.0, 0xF1BF00U);
    } else if (locale == "eu") {
        fillRectHex(cr.get(), 0, 0, W, H, 0xD52B1EU);
        setSourceHex(cr.get(), 0x009B48U);
        cairo_set_line_width(cr.get(), 2.2);
        cairo_move_to(cr.get(), 0, 0);
        cairo_line_to(cr.get(), W, H);
        cairo_move_to(cr.get(), W, 0);
        cairo_line_to(cr.get(), 0, H);
        cairo_stroke(cr.get());
        fillRectHex(cr.get(), W * 0.5 - 1.3, 0, 2.6, H, 0xFFFFFFU);
        fillRectHex(cr.get(), 0, H * 0.5 - 1.3, W, 2.6, 0xFFFFFFU);
    } else if (locale == "fi") {
        drawNordicCross(cr.get(), W, H, 0xFFFFFFU, 0x003580U);
    } else if (locale == "gl") {
        fillRectHex(cr.get(), 0, 0, W, H, 0xFFFFFFU);
        setSourceHex(cr.get(), 0x0099CCU);
        cairo_set_line_width(cr.get(), 3.2);
        cairo_move_to(cr.get(), 0, 0);
        cairo_line_to(cr.get(), W, H);
        cairo_stroke(cr.get());
    } else if (locale == "he") {
        fillRectHex(cr.get(), 0, 0, W, H, 0xFFFFFFU);
        fillRectHex(cr.get(), 0, 1.8, W, 2.2, 0x0038B8U);
        fillRectHex(cr.get(), 0, H - 4.0, W, 2.2, 0x0038B8U);
        setSourceHex(cr.get(), 0x0038B8U);
        cairo_set_line_width(cr.get(), 0.75);
        const double cx = W * 0.5;
        const double cy = H * 0.5;
        cairo_move_to(cr.get(), cx, cy - 2.6);
        cairo_line_to(cr.get(), cx + 2.25, cy + 1.3);
        cairo_line_to(cr.get(), cx - 2.25, cy + 1.3);
        cairo_close_path(cr.get());
        cairo_stroke(cr.get());
        cairo_move_to(cr.get(), cx, cy + 2.6);
        cairo_line_to(cr.get(), cx + 2.25, cy - 1.3);
        cairo_line_to(cr.get(), cx - 2.25, cy - 1.3);
        cairo_close_path(cr.get());
        cairo_stroke(cr.get());
    } else if (locale == "hi" || locale == "ml_IN" || locale == "ta_IN") {
        drawIndianFlag(cr.get(), W, H);
    } else if (locale == "hu") {
        drawTricolorH(cr.get(), W, H, 0xCE2939U, 0xFFFFFFU, 0x477050U);
    } else if (locale == "id") {
        fillRectHex(cr.get(), 0, 0, W, H * 0.5, 0xCE1126U);
        fillRectHex(cr.get(), 0, H * 0.5, W, H * 0.5, 0xFFFFFFU);
    } else if (locale == "it") {
        drawTricolorV(cr.get(), W, H, 0x009246U, 0xFFFFFFU, 0xCE2B37U);
    } else if (locale == "ja") {
        fillRectHex(cr.get(), 0, 0, W, H, 0xFFFFFFU);
        setSourceHex(cr.get(), 0xBC002DU);
        cairo_arc(cr.get(), W * 0.5, H * 0.5, 4.1, 0.0, 6.2831853);
        cairo_fill(cr.get());
    } else if (locale == "ka_GE") {
        fillRectHex(cr.get(), 0, 0, W, H, 0xFFFFFFU);
        fillRectHex(cr.get(), W * 0.5 - 1.3, 0, 2.6, H, 0xFF0000U);
        fillRectHex(cr.get(), 0, H * 0.5 - 1.3, W, 2.6, 0xFF0000U);
        const double qx[4] = {W * 0.24, W * 0.76, W * 0.24, W * 0.76};
        const double qy[4] = {H * 0.24, H * 0.24, H * 0.76, H * 0.76};
        for (int k = 0; k < 4; ++k) {
            fillRectHex(cr.get(), qx[k] - 0.45, qy[k] - 1.3, 0.9, 2.6, 0xFF0000U);
            fillRectHex(cr.get(), qx[k] - 1.3, qy[k] - 0.45, 2.6, 0.9, 0xFF0000U);
        }
    } else if (locale == "ko") {
        fillRectHex(cr.get(), 0, 0, W, H, 0xFFFFFFU);
        const double cx = W * 0.5;
        const double cy = H * 0.5;
        setSourceHex(cr.get(), 0xCD2E3AU);
        cairo_arc(cr.get(), cx, cy, 3.6, 3.1415926, 6.2831853);
        cairo_fill(cr.get());
        setSourceHex(cr.get(), 0x0047A0U);
        cairo_arc(cr.get(), cx, cy, 3.6, 0.0, 3.1415926);
        cairo_fill(cr.get());
        setSourceHex(cr.get(), 0x000000U);
        cairo_set_line_width(cr.get(), 0.9);
        cairo_move_to(cr.get(), 3.2, 4.4);
        cairo_line_to(cr.get(), 5.4, 2.4);
        cairo_move_to(cr.get(), W - 5.4, 2.4);
        cairo_line_to(cr.get(), W - 3.2, 4.4);
        cairo_move_to(cr.get(), 3.2, H - 4.4);
        cairo_line_to(cr.get(), 5.4, H - 2.4);
        cairo_move_to(cr.get(), W - 5.4, H - 2.4);
        cairo_line_to(cr.get(), W - 3.2, H - 4.4);
        cairo_stroke(cr.get());
    } else if (locale == "nl") {
        drawTricolorH(cr.get(), W, H, 0xAE1C28U, 0xFFFFFFU, 0x21468BU);
    } else if (locale == "no") {
        drawNordicCross(cr.get(), W, H, 0xBA0C2FU, 0xFFFFFFU, 0x00205BU, true);
    } else if (locale == "pl") {
        fillRectHex(cr.get(), 0, 0, W, H * 0.5, 0xFFFFFFU);
        fillRectHex(cr.get(), 0, H * 0.5, W, H * 0.5, 0xDC143CU);
    } else if (locale == "pt_BR") {
        fillRectHex(cr.get(), 0, 0, W, H, 0x009C3BU);
        setSourceHex(cr.get(), 0xFFDF00U);
        cairo_move_to(cr.get(), W * 0.5, 2.0);
        cairo_line_to(cr.get(), W - 2.6, H * 0.5);
        cairo_line_to(cr.get(), W * 0.5, H - 2.0);
        cairo_line_to(cr.get(), 2.6, H * 0.5);
        cairo_close_path(cr.get());
        cairo_fill(cr.get());
        setSourceHex(cr.get(), 0x002776U);
        cairo_arc(cr.get(), W * 0.5, H * 0.5, 3.0, 0.0, 6.2831853);
        cairo_fill(cr.get());
    } else if (locale == "pt_PT") {
        fillRectHex(cr.get(), 0, 0, W * 0.40, H, 0x006600U);
        fillRectHex(cr.get(), W * 0.40, 0, W * 0.60, H, 0xFF0000U);
        setSourceHex(cr.get(), 0xFFCC00U);
        cairo_arc(cr.get(), W * 0.40, H * 0.5, 2.8, 0.0, 6.2831853);
        cairo_fill(cr.get());
        fillRectHex(cr.get(), W * 0.40 - 1.1, H * 0.5 - 1.3, 2.2, 2.6, 0xFFFFFFU);
    } else if (locale == "ro") {
        drawTricolorV(cr.get(), W, H, 0x002B7FU, 0xFCD116U, 0xCE1126U);
    } else if (locale == "ru") {
        drawTricolorH(cr.get(), W, H, 0xFFFFFFU, 0x0039A6U, 0xD52B1EU);
    } else if (locale == "si_LK") {
        fillRectHex(cr.get(), 0, 0, W, H, 0xFFBE29U);
        fillRectHex(cr.get(), 1.2, 1.2, 3.0, H - 2.4, 0x00534EU);
        fillRectHex(cr.get(), 4.2, 1.2, 3.0, H - 2.4, 0xEB7400U);
        fillRectHex(cr.get(), 8.2, 1.2, W - 9.4, H - 2.4, 0x8D153AU);
        setSourceHex(cr.get(), 0xFFBE29U);
        cairo_arc(cr.get(), 14.4, H * 0.5, 2.4, 0.0, 6.2831853);
        cairo_fill(cr.get());
    } else if (locale == "sl_SI") {
        drawTricolorH(cr.get(), W, H, 0xFFFFFFU, 0x005DA4U, 0xED1C24U);
        fillRectHex(cr.get(), 4.0, H * 0.25, 3.4, 4.2, 0x005DA4U);
        setSourceHex(cr.get(), 0xFFFFFFU);
        cairo_move_to(cr.get(), 4.5, H * 0.48);
        cairo_line_to(cr.get(), 5.7, H * 0.30);
        cairo_line_to(cr.get(), 6.9, H * 0.48);
        cairo_close_path(cr.get());
        cairo_fill(cr.get());
    } else if (locale == "sv") {
        drawNordicCross(cr.get(), W, H, 0x006AA7U, 0xFECC02U);
    } else if (locale == "th") {
        fillRectHex(cr.get(), 0, 0, W, H, 0xA51931U);
        fillRectHex(cr.get(), 0, H / 6.0, W, 4.0 * H / 6.0, 0xF4F5F8U);
        fillRectHex(cr.get(), 0, 2.0 * H / 6.0, W, 2.0 * H / 6.0, 0x2D2A4AU);
    } else if (locale == "tr") {
        fillRectHex(cr.get(), 0, 0, W, H, 0xE30A17U);
        setSourceHex(cr.get(), 0xFFFFFFU);
        cairo_arc(cr.get(), W * 0.40, H * 0.5, 3.6, 0.0, 6.2831853);
        cairo_fill(cr.get());
        setSourceHex(cr.get(), 0xE30A17U);
        cairo_arc(cr.get(), W * 0.45, H * 0.5, 2.9, 0.0, 6.2831853);
        cairo_fill(cr.get());
        drawFilledStar5(cr.get(), W * 0.64, H * 0.5, 1.8, 0.72, 0xFFFFFFU);
    } else if (locale == "uk_UA") {
        fillRectHex(cr.get(), 0, 0, W, H * 0.5, 0x0057B7U);
        fillRectHex(cr.get(), 0, H * 0.5, W, H * 0.5, 0xFFD700U);
    } else if (locale == "vi") {
        fillRectHex(cr.get(), 0, 0, W, H, 0xDA251DU);
        drawFilledStar5(cr.get(), W * 0.5, H * 0.5, 4.3, 1.65, 0xFFFF00U);
    } else if (locale == "zh_CN") {
        fillRectHex(cr.get(), 0, 0, W, H, 0xDE2910U);
        drawFilledStar5(cr.get(), 4.5, 4.6, 2.5, 0.95, 0xFFDE00U);
        const double sx[4] = {8.2, 9.2, 9.2, 8.2};
        const double sy[4] = {2.1, 3.6, 5.6, 7.1};
        setSourceHex(cr.get(), 0xFFDE00U);
        for (int k = 0; k < 4; ++k) {
            cairo_arc(cr.get(), sx[k], sy[k], 0.7, 0.0, 6.2831853);
            cairo_fill(cr.get());
        }
    } else if (locale == "zh_HK") {
        fillRectHex(cr.get(), 0, 0, W, H, 0xDE2910U);
        constexpr double pi = 3.14159265358979323846;
        setSourceHex(cr.get(), 0xFFFFFFU);
        for (int k = 0; k < 5; ++k) {
            const double angle = -pi * 0.5 + k * (2.0 * pi / 5.0);
            cairo_arc(cr.get(), W * 0.5 + 2.4 * std::cos(angle), H * 0.5 + 2.4 * std::sin(angle), 1.4, 0.0, 6.2831853);
            cairo_fill(cr.get());
        }
        setSourceHex(cr.get(), 0xDE2910U);
        cairo_arc(cr.get(), W * 0.5, H * 0.5, 1.0, 0.0, 6.2831853);
        cairo_fill(cr.get());
    } else if (locale == "zh_TW") {
        fillRectHex(cr.get(), 0, 0, W, H, 0xFE0000U);
        fillRectHex(cr.get(), 0, 0, W * 0.5, H * 0.52, 0x000095U);
        setSourceHex(cr.get(), 0xFFFFFFU);
        cairo_arc(cr.get(), W * 0.25, H * 0.26, 2.2, 0.0, 6.2831853);
        cairo_fill(cr.get());
    } else {
        // Fallback badge with 2-letter uppercase code
        fillRectHex(cr.get(), 0, 0, W, H, 0x334155U);
        std::string code;
        for (size_t i = 0; i < locale.size() && code.size() < 2; ++i) {
            if (std::isalpha(static_cast<unsigned char>(locale[i]))) {
                code.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(locale[i]))));
            }
        }
        if (code.empty()) {
            code = "??";
        }
        cairo_select_font_face(cr.get(), "Sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
        cairo_set_font_size(cr.get(), 8.0);
        cairo_text_extents_t te{};
        cairo_text_extents(cr.get(), code.c_str(), &te);
        setSourceHex(cr.get(), 0xF8FAFCU);
        cairo_move_to(cr.get(), W * 0.5 - (te.width * 0.5 + te.x_bearing), H * 0.5 - (te.height * 0.5 + te.y_bearing));
        cairo_show_text(cr.get(), code.c_str());
    }

    cairo_restore(cr.get());

    // Crisp 1px inner border
    appendRoundedRect(cr.get(), 0.5, 0.5, W - 1.0, H - 1.0, 2.0);
    cairo_set_source_rgba(cr.get(), 0.0, 0.0, 0.0, 0.20);
    cairo_set_line_width(cr.get(), 1.0);
    cairo_stroke(cr.get());

    return surf;
}

std::string formatCodePill(std::string_view locale) {
    return locale.empty() ? std::string("AUTO") : std::string(locale);
}

}  // namespace

LanguageConfigGui::LanguageConfigGui(GtkBox* parent, Settings* settings):
        settings(settings), menuButton(gtk_menu_button_new(), srb::util::adopt) {
    gtk_widget_add_css_class(menuButton.get(), "sersif-lang-btn");
    gtk_widget_set_can_focus(menuButton.get(), FALSE);
    gtk_widget_set_size_request(menuButton.get(), 260, -1);

    GtkWidget* trigBox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    this->triggerFlagImg = gtk_image_new();
    gtk_widget_set_size_request(this->triggerFlagImg, 22, 15);
    gtk_widget_set_valign(this->triggerFlagImg, GTK_ALIGN_CENTER);

    this->triggerNameLbl = gtk_label_new("");
    gtk_widget_set_hexpand(this->triggerNameLbl, TRUE);
    gtk_widget_set_halign(this->triggerNameLbl, GTK_ALIGN_FILL);
    gtk_label_set_ellipsize(GTK_LABEL(this->triggerNameLbl), PANGO_ELLIPSIZE_END);
    setDirectionAwareXAlign(this->triggerNameLbl);

    this->triggerCodeLbl = gtk_label_new("");
    gtk_widget_add_css_class(this->triggerCodeLbl, "sersif-lang-code");
    gtk_widget_set_valign(this->triggerCodeLbl, GTK_ALIGN_CENTER);

    GtkWidget* arrowImg = gtk_image_new_from_icon_name("pan-down-symbolic", GTK_ICON_SIZE_MENU);
    gtk_widget_set_valign(arrowImg, GTK_ALIGN_CENTER);

    gtk_box_append(GTK_BOX(trigBox), this->triggerFlagImg);
    gtk_box_append(GTK_BOX(trigBox), this->triggerNameLbl);
    gtk_box_append(GTK_BOX(trigBox), this->triggerCodeLbl);
    gtk_box_append(GTK_BOX(trigBox), arrowImg);
    gtk_button_set_child(GTK_BUTTON(menuButton.get()), trigBox);

    gtk_box_append(parent, menuButton.get());
    gtk_widget_show_all(menuButton.get());

    // Fetch available locales
    std::vector<std::string> discoveredLocales;
    try {
        fs::path baseLocaleDir = Util::getGettextFilepath(Util::getLocalePath());
        for (auto const& d: fs::directory_iterator(baseLocaleDir)) {
            if (auto mofile = (d.path() / "LC_MESSAGES" / GETTEXT_PACKAGE) += ".mo"; fs::exists(mofile)) {
                auto u8path = d.path().filename().u8string();
                auto casted = char_cast(u8path);
                discoveredLocales.emplace_back(casted.begin(), casted.end());
            }
        }
    } catch (const fs::filesystem_error& e) {
        g_warning("Failed to fetch available locales:\n%s", e.what());
    }
    std::sort(discoveredLocales.begin(), discoveredLocales.end());
    discoveredLocales.erase(std::unique(discoveredLocales.begin(), discoveredLocales.end()), discoveredLocales.end());

    // Always include "en" (exact check so "en_GB" never suppresses "en")
    if (std::find(discoveredLocales.begin(), discoveredLocales.end(), "en") == discoveredLocales.end()) {
        discoveredLocales.emplace_back("en");
    }

    // Build sorted locale entries with "" (System Default) pinned first
    for (const auto& loc: discoveredLocales) {
        LocaleEntry entry;
        entry.locale = loc;
        if (const LocaleDisplayMeta* meta = findLocaleMeta(loc)) {
            entry.nativeName = meta->nativeName;
            entry.englishName = meta->englishName;
        } else {
            entry.nativeName = loc;
            entry.englishName = loc;
        }
        entry.searchBlob = utf8Casefold(entry.nativeName + " " + entry.englishName + " " + entry.locale);
        entries.push_back(std::move(entry));
    }
    std::sort(entries.begin(), entries.end(), [](const LocaleEntry& a, const LocaleEntry& b) {
        return a.englishName < b.englishName;
    });

    LocaleEntry sysEntry;
    sysEntry.locale = "";
    sysEntry.nativeName = _("System Default");
    sysEntry.englishName = "System Default";
    sysEntry.searchBlob = utf8Casefold(sysEntry.nativeName + " system default auto");
    entries.insert(entries.begin(), std::move(sysEntry));

    // Determine active locale
    std::string preferred = settings ? settings->getPreferredLocale() : std::string{};
    if (!preferred.empty()) {
        auto it = std::find_if(entries.begin(), entries.end(),
                               [&](const LocaleEntry& e) { return e.locale == preferred; });
        if (it == entries.end()) {
            SrbMsgBox::showErrorToUser(nullptr, _("Previously selected language not available anymore!"));
            preferred.clear();
        }
    }
    this->selectedLocale = preferred;

    // Build bounded popover UI
    this->popover = gtk_popover_new(menuButton.get());
    gtk_widget_add_css_class(this->popover, "sersif-lang-popover");
    gtk_popover_set_modal(GTK_POPOVER(this->popover), TRUE);
    gtk_popover_set_constrain_to(GTK_POPOVER(this->popover), GTK_POPOVER_CONSTRAINT_WINDOW);
    gtk_popover_set_position(GTK_POPOVER(this->popover), GTK_POS_BOTTOM);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(menuButton.get()), this->popover);

    GtkWidget* popBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_set_margin_start(popBox, 10);
    gtk_widget_set_margin_end(popBox, 10);
    gtk_widget_set_margin_top(popBox, 10);
    gtk_widget_set_margin_bottom(popBox, 10);

    this->searchEntry = gtk_search_entry_new();
    gtk_widget_add_css_class(this->searchEntry, "sersif-lang-search");
    gtk_entry_set_placeholder_text(GTK_ENTRY(this->searchEntry), _("Search languages..."));
    gtk_box_append(GTK_BOX(popBox), this->searchEntry);

    this->noMatchLbl = gtk_label_new(_("No matching language"));
    gtk_widget_add_css_class(this->noMatchLbl, "sersif-pen-sub");
    gtk_widget_set_halign(this->noMatchLbl, GTK_ALIGN_CENTER);
    gtk_widget_set_margin_top(this->noMatchLbl, 12);
    gtk_widget_set_margin_bottom(this->noMatchLbl, 12);
    gtk_widget_set_no_show_all(this->noMatchLbl, TRUE);
    gtk_widget_set_visible(this->noMatchLbl, FALSE);
    gtk_box_append(GTK_BOX(popBox), this->noMatchLbl);

    GtkWidget* scroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_min_content_height(GTK_SCROLLED_WINDOW(scroll), 140);
    gtk_scrolled_window_set_max_content_height(GTK_SCROLLED_WINDOW(scroll), 320);
    gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(scroll), TRUE);
    gtk_widget_set_size_request(scroll, 300, -1);
    this->scrollWidget = scroll;

    this->listBox = gtk_list_box_new();
    gtk_widget_add_css_class(this->listBox, "sersif-lang-list");
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(this->listBox), GTK_SELECTION_SINGLE);
    gtk_list_box_set_activate_on_single_click(GTK_LIST_BOX(this->listBox), TRUE);

    for (auto& entry: this->entries) {
        const bool isSelected = (entry.locale == this->selectedLocale);

        GtkWidget* row = gtk_list_box_row_new();
        gtk_widget_add_css_class(row, "sersif-lang-row");

        GtkWidget* rowBox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
        srb::util::CairoSurfaceSPtr flagSurf = renderLocaleFlagSurface(entry.locale);
        GtkWidget* flagImg = gtk_image_new_from_surface(flagSurf.get());
        gtk_widget_set_size_request(flagImg, 22, 15);
        gtk_widget_set_valign(flagImg, GTK_ALIGN_CENTER);

        GtkWidget* nameLbl = gtk_label_new(entry.nativeName.c_str());
        gtk_widget_set_hexpand(nameLbl, TRUE);
        gtk_widget_set_halign(nameLbl, GTK_ALIGN_FILL);
        gtk_label_set_ellipsize(GTK_LABEL(nameLbl), PANGO_ELLIPSIZE_END);
        setDirectionAwareXAlign(nameLbl);

        GtkWidget* codeLbl = gtk_label_new(formatCodePill(entry.locale).c_str());
        gtk_widget_add_css_class(codeLbl, "sersif-lang-code");
        gtk_widget_set_valign(codeLbl, GTK_ALIGN_CENTER);

        GtkWidget* checkLbl = gtk_label_new("✓");
        gtk_widget_add_css_class(checkLbl, "sersif-lang-check");
        gtk_widget_set_valign(checkLbl, GTK_ALIGN_CENTER);
        gtk_widget_set_no_show_all(checkLbl, TRUE);
        gtk_widget_set_visible(checkLbl, isSelected ? TRUE : FALSE);

        gtk_box_append(GTK_BOX(rowBox), flagImg);
        gtk_box_append(GTK_BOX(rowBox), nameLbl);
        gtk_box_append(GTK_BOX(rowBox), codeLbl);
        gtk_box_append(GTK_BOX(rowBox), checkLbl);
        gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), rowBox);
        gtk_list_box_append(GTK_LIST_BOX(this->listBox), row);

        entry.row = row;
        entry.checkLabel = checkLbl;

        if (isSelected) {
            gtk_list_box_select_row(GTK_LIST_BOX(this->listBox), GTK_LIST_BOX_ROW(row));
        }
    }

    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), this->listBox);
    gtk_box_append(GTK_BOX(popBox), scroll);
    gtk_widget_show_all(popBox);
    gtk_container_add(GTK_CONTAINER(this->popover), popBox);

    // Weak pointers for safe teardown
    g_object_add_weak_pointer(G_OBJECT(this->triggerFlagImg), reinterpret_cast<gpointer*>(&this->triggerFlagImg));
    g_object_add_weak_pointer(G_OBJECT(this->triggerNameLbl), reinterpret_cast<gpointer*>(&this->triggerNameLbl));
    g_object_add_weak_pointer(G_OBJECT(this->triggerCodeLbl), reinterpret_cast<gpointer*>(&this->triggerCodeLbl));
    g_object_add_weak_pointer(G_OBJECT(this->popover), reinterpret_cast<gpointer*>(&this->popover));
    g_object_add_weak_pointer(G_OBJECT(this->searchEntry), reinterpret_cast<gpointer*>(&this->searchEntry));
    g_object_add_weak_pointer(G_OBJECT(this->scrollWidget), reinterpret_cast<gpointer*>(&this->scrollWidget));
    g_object_add_weak_pointer(G_OBJECT(this->listBox), reinterpret_cast<gpointer*>(&this->listBox));
    g_object_add_weak_pointer(G_OBJECT(this->noMatchLbl), reinterpret_cast<gpointer*>(&this->noMatchLbl));

    g_signal_connect(this->searchEntry, "search-changed", G_CALLBACK(+[](GtkSearchEntry* entry, gpointer d) {
                         auto* self = static_cast<LanguageConfigGui*>(d);
                         if (self && !self->syncGuard) {
                             self->filterRows(gtk_editable_get_text(GTK_EDITABLE(entry)));
                         }
                     }),
                     this);

    g_signal_connect(this->listBox, "row-activated",
                     G_CALLBACK(+[](GtkListBox*, GtkListBoxRow* row, gpointer d) {
                         auto* self = static_cast<LanguageConfigGui*>(d);
                         if (!self || !row) {
                             return;
                         }
                         for (const auto& entry: self->entries) {
                             if (entry.row == GTK_WIDGET(row)) {
                                 self->selectLocale(entry.locale, true, true);
                                 break;
                             }
                         }
                     }),
                     this);

    g_signal_connect(this->popover, "notify::visible",
                     G_CALLBACK(+[](GObject* pop, GParamSpec*, gpointer d) {
                         auto* self = static_cast<LanguageConfigGui*>(d);
                         if (!self || !gtk_widget_get_visible(GTK_WIDGET(pop))) {
                             return;
                         }
                         if (self->searchEntry) {
                             self->syncGuard = true;
                             gtk_editable_set_text(GTK_EDITABLE(self->searchEntry), "");
                             self->syncGuard = false;
                             self->filterRows("");
                             gtk_widget_grab_focus(self->searchEntry);
                         }
                         if (self->listBox) {
                             for (const auto& entry: self->entries) {
                                 if (entry.locale == self->selectedLocale && entry.row) {
                                     gtk_list_box_select_row(GTK_LIST_BOX(self->listBox), GTK_LIST_BOX_ROW(entry.row));
                                     break;
                                 }
                             }
                         }
                     }),
                     this);

    refreshTriggerButton();
}

LanguageConfigGui::~LanguageConfigGui() {
    auto disconnectAndUnrefWeak = [this](GtkWidget*& ptr) {
        if (ptr) {
            g_signal_handlers_disconnect_by_data(ptr, this);
            g_object_remove_weak_pointer(G_OBJECT(ptr), reinterpret_cast<gpointer*>(&ptr));
            ptr = nullptr;
        }
    };
    disconnectAndUnrefWeak(this->popover);
    disconnectAndUnrefWeak(this->searchEntry);
    disconnectAndUnrefWeak(this->scrollWidget);
    disconnectAndUnrefWeak(this->listBox);
    disconnectAndUnrefWeak(this->noMatchLbl);
    disconnectAndUnrefWeak(this->triggerFlagImg);
    disconnectAndUnrefWeak(this->triggerNameLbl);
    disconnectAndUnrefWeak(this->triggerCodeLbl);
}

bool LanguageConfigGui::isPopoverVisible() const {
    return this->popover && gtk_widget_get_visible(this->popover) == TRUE;
}

void LanguageConfigGui::popdownPopover() {
    if (this->popover) {
        gtk_popover_popdown(GTK_POPOVER(this->popover));
    }
}

void LanguageConfigGui::selectLocale(const std::string& locale, bool persistNow, bool closePopover) {
    this->selectedLocale = locale;
    for (const auto& entry: this->entries) {
        const bool isSel = (entry.locale == this->selectedLocale);
        if (entry.checkLabel) {
            gtk_widget_set_visible(entry.checkLabel, isSel ? TRUE : FALSE);
        }
        if (isSel && entry.row && this->listBox) {
            gtk_list_box_select_row(GTK_LIST_BOX(this->listBox), GTK_LIST_BOX_ROW(entry.row));
        }
    }
    refreshTriggerButton();
    if (persistNow && this->settings) {
        this->settings->setPreferredLocale(this->selectedLocale);
        this->settings->customSettingsChanged();
    }
    if (closePopover) {
        popdownPopover();
    }
}

void LanguageConfigGui::filterRows(const char* rawQuery) {
    const std::vector<std::string> tokens = tokenizeUtf8Query(rawQuery ? rawQuery : "");
    size_t matchCount = 0;
    for (const auto& entry: this->entries) {
        bool matched = true;
        for (const auto& tok: tokens) {
            if (entry.searchBlob.find(tok) == std::string::npos) {
                matched = false;
                break;
            }
        }
        if (entry.row) {
            gtk_widget_set_visible(entry.row, matched ? TRUE : FALSE);
        }
        if (matched) {
            ++matchCount;
        }
    }
    if (this->noMatchLbl) {
        gtk_widget_set_visible(this->noMatchLbl, matchCount == 0 ? TRUE : FALSE);
    }
    if (this->scrollWidget) {
        gtk_widget_set_visible(this->scrollWidget, matchCount > 0 ? TRUE : FALSE);
    }
}

void LanguageConfigGui::refreshTriggerButton() {
    const std::string* displayName = nullptr;
    for (const auto& entry: this->entries) {
        if (entry.locale == this->selectedLocale) {
            displayName = &entry.nativeName;
            break;
        }
    }
    const std::string fallbackName = this->selectedLocale.empty() ? _("System Default") : this->selectedLocale;
    const std::string& nameText = displayName ? *displayName : fallbackName;

    if (this->triggerFlagImg) {
        srb::util::CairoSurfaceSPtr surf = renderLocaleFlagSurface(this->selectedLocale);
        gtk_image_set_from_surface(GTK_IMAGE(this->triggerFlagImg), surf.get());
    }
    if (this->triggerNameLbl) {
        gtk_label_set_text(GTK_LABEL(this->triggerNameLbl), nameText.c_str());
        setDirectionAwareXAlign(this->triggerNameLbl);
    }
    if (this->triggerCodeLbl) {
        gtk_label_set_text(GTK_LABEL(this->triggerCodeLbl), formatCodePill(this->selectedLocale).c_str());
    }
}

void LanguageConfigGui::saveSettings() {
    if (!this->settings) {
        return;
    }
    this->settings->setPreferredLocale(this->selectedLocale);
    this->settings->customSettingsChanged();
#ifdef _WIN32
    _putenv_s("LANGUAGE", this->settings->getPreferredLocale().c_str());
#else
    setenv("LANGUAGE", this->settings->getPreferredLocale().c_str(), 1);
#endif
}
