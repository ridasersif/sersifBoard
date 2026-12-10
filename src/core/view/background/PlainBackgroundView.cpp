#include "PlainBackgroundView.h"

#include <algorithm>  // for max, min, any_of
#include <cmath>      // for hypot, lround
#include <cstdint>
#include <deque>
#include <mutex>
#include <vector>

#include <gdk-pixbuf/gdk-pixbuf.h>
#include <gdk/gdk.h>

#include "util/PathUtil.h"
#include "util/StringUtils.h"
#include "util/raii/CairoWrappers.h"
#include "util/raii/GObjectSPtr.h"
#include "util/safe_casts.h"                 // for ceil_cast, floor_cast
#include "view/background/BackgroundView.h"  // for BackgroundView, view

using namespace srb::view;

namespace {
constexpr Color CHALK_GREEN_COLOR{0x074b38U};
constexpr Color CHALK_BLACK_COLOR{0x13161cU};
constexpr Color CHALK_SLATE_COLOR{0x1c1e22U};
constexpr Color CHALK_NAVY_COLOR{0x193347U};
constexpr Color CHALK_GRAPHITE_COLOR{0x2e3334U};
constexpr Color CRUMPLED_PAPER_COLOR{0xf4f5f7U};
constexpr int CHALK_TEX_W = 1024;
constexpr int CHALK_TEX_H = 724;
constexpr size_t MAX_SCALED_CACHE_ENTRIES = 4;
constexpr int MAX_SCALED_EDGE = 2560;

double nextRand01(uint32_t& state) {
    state = state * 1664525U + 1013904223U;
    return static_cast<double>(state >> 8) / static_cast<double>(0x00FFFFFFU);
}

srb::util::CairoSurfaceSPtr buildChalkboardSurface(Color baseColor, uint32_t seed) {
    srb::util::CairoSurfaceSPtr surf(
            cairo_image_surface_create(CAIRO_FORMAT_RGB24, CHALK_TEX_W, CHALK_TEX_H), srb::util::adopt);
    {
        srb::util::CairoSPtr cr(cairo_create(surf.get()), srb::util::adopt);

        // 1. Matte chalkboard base slate
        Util::cairo_set_source_rgbi(cr.get(), baseColor);
        cairo_paint(cr.get());

        const bool isGreen = (baseColor == CHALK_GREEN_COLOR);
        const double crR = isGreen ? 0.88 : 0.90;
        const double crG = isGreen ? 0.96 : 0.92;
        const double crB = isGreen ? 0.92 : 0.95;

        // 2. Subtle center chalk wear & dark edge vignette
        {
            cairo_pattern_t* vig = cairo_pattern_create_radial(
                    CHALK_TEX_W * 0.50, CHALK_TEX_H * 0.48, CHALK_TEX_W * 0.12,
                    CHALK_TEX_W * 0.50, CHALK_TEX_H * 0.50, CHALK_TEX_W * 0.66);
            cairo_pattern_add_color_stop_rgba(vig, 0.0, crR, crG, crB, 0.045);
            cairo_pattern_add_color_stop_rgba(vig, 0.55, 0.0, 0.0, 0.0, 0.0);
            cairo_pattern_add_color_stop_rgba(vig, 1.0, 0.0, 0.0, 0.0, 0.18);
            cairo_set_source(cr.get(), vig);
            cairo_paint(cr.get());
            cairo_pattern_destroy(vig);
        }

        uint32_t rng = seed;

        // 3. Soft chalk-dust smudges from repeatedly writing and erasing
        for (int i = 0; i < 24; ++i) {
            const double cx = (0.10 + 0.80 * nextRand01(rng)) * CHALK_TEX_W;
            const double cy = (0.12 + 0.76 * nextRand01(rng)) * CHALK_TEX_H;
            const double rx = (70.0 + 135.0 * nextRand01(rng));
            const double ry = (38.0 + 82.0 * nextRand01(rng));
            const double alpha = 0.015 + 0.026 * nextRand01(rng);

            cairo_save(cr.get());
            cairo_translate(cr.get(), cx, cy);
            cairo_rotate(cr.get(), -0.35 + 0.70 * nextRand01(rng));
            cairo_scale(cr.get(), 1.0, ry / rx);
            cairo_pattern_t* bloom = cairo_pattern_create_radial(0.0, 0.0, 0.0, 0.0, 0.0, rx);
            cairo_pattern_add_color_stop_rgba(bloom, 0.0, crR, crG, crB, alpha);
            cairo_pattern_add_color_stop_rgba(bloom, 0.6, crR, crG, crB, alpha * 0.42);
            cairo_pattern_add_color_stop_rgba(bloom, 1.0, crR, crG, crB, 0.0);
            cairo_set_source(cr.get(), bloom);
            cairo_arc(cr.get(), 0.0, 0.0, rx, 0.0, 6.2831853);
            cairo_fill(cr.get());
            cairo_pattern_destroy(bloom);
            cairo_restore(cr.get());
        }

        // 4. Sweeping chalkboard eraser / sponge wipe arcs
        cairo_set_line_cap(cr.get(), CAIRO_LINE_CAP_ROUND);
        for (int i = 0; i < 16; ++i) {
            const double x0 = (0.08 + 0.65 * nextRand01(rng)) * CHALK_TEX_W;
            const double y0 = (0.14 + 0.72 * nextRand01(rng)) * CHALK_TEX_H;
            const double dx = (140.0 + 240.0 * nextRand01(rng));
            const double dy = -55.0 + 110.0 * nextRand01(rng);
            const double cx1 = x0 + dx * 0.35;
            const double cy1 = y0 + dy * 0.15 + (-45.0 + 90.0 * nextRand01(rng));
            const double cx2 = x0 + dx * 0.70;
            const double cy2 = y0 + dy * 0.85 + (-45.0 + 90.0 * nextRand01(rng));
            cairo_set_source_rgba(cr.get(), crR, crG, crB, 0.014 + 0.018 * nextRand01(rng));
            cairo_set_line_width(cr.get(), 24.0 + 34.0 * nextRand01(rng));
            cairo_move_to(cr.get(), x0, y0);
            cairo_curve_to(cr.get(), cx1, cy1, cx2, cy2, x0 + dx, y0 + dy);
            cairo_stroke(cr.get());
        }

        // 5. Faint ghosted chalk residue streaks where lines of text/formulas were erased
        for (int i = 0; i < 10; ++i) {
            const double x0 = (0.08 + 0.45 * nextRand01(rng)) * CHALK_TEX_W;
            const double y0 = (0.16 + 0.68 * nextRand01(rng)) * CHALK_TEX_H;
            const double len = 90.0 + 220.0 * nextRand01(rng);
            cairo_set_source_rgba(cr.get(), crR, crG, crB, 0.012 + 0.014 * nextRand01(rng));
            cairo_set_line_width(cr.get(), 6.0 + 8.0 * nextRand01(rng));
            cairo_move_to(cr.get(), x0, y0);
            cairo_line_to(cr.get(), x0 + len, y0 + (-4.0 + 8.0 * nextRand01(rng)));
            cairo_stroke(cr.get());
        }

        // 6. Fine chalk dust micro-grain across the board
        for (int i = 0; i < 650; ++i) {
            const double px = nextRand01(rng) * CHALK_TEX_W;
            const double py = nextRand01(rng) * CHALK_TEX_H;
            const double r = 0.5 + 1.15 * nextRand01(rng);
            cairo_set_source_rgba(cr.get(), crR, crG, crB, 0.02 + 0.055 * nextRand01(rng));
            cairo_arc(cr.get(), px, py, r, 0.0, 6.2831853);
            cairo_fill(cr.get());
        }
    }

    cairo_surface_flush(surf.get());
    return surf;
}

srb::util::CairoSurfaceSPtr loadBrandPhotoSurface(const char* filename, Color fallbackColor, uint32_t fallbackSeed) {
    std::vector<fs::path> candidates = {
            Util::getDataSubfolder("ui/branding") / filename,
            fs::current_path() / "ui" / "branding" / filename,
            fs::current_path() / "share" / "sersif-board" / "ui" / "branding" / filename,
    };
    for (const auto& candidate: candidates) {
        std::error_code ec;
        if (!fs::exists(candidate, ec)) {
            continue;
        }
        GError* err = nullptr;
        srb::util::GObjectSPtr<GdkPixbuf> pb(
                gdk_pixbuf_new_from_file(char_cast(candidate.u8string()).data(), &err), srb::util::adopt);
        if (err) {
            g_error_free(err);
        }
        if (pb) {
            const int w = gdk_pixbuf_get_width(pb.get());
            const int h = gdk_pixbuf_get_height(pb.get());
            srb::util::CairoSurfaceSPtr surf(cairo_image_surface_create(CAIRO_FORMAT_RGB24, w, h), srb::util::adopt);
            {
                srb::util::CairoSPtr cr(cairo_create(surf.get()), srb::util::adopt);
                gdk_cairo_set_source_pixbuf(cr.get(), pb.get(), 0.0, 0.0);
                cairo_set_operator(cr.get(), CAIRO_OPERATOR_SOURCE);
                cairo_paint(cr.get());
            }
            cairo_surface_flush(surf.get());
            return surf;
        }
    }
    return buildChalkboardSurface(fallbackColor, fallbackSeed);
}

constexpr bool sameRgb(Color a, Color b) {
    return a.red == b.red && a.green == b.green && a.blue == b.blue;
}

struct BaseTextureEntry {
    Color color{};
    srb::util::CairoSurfaceSPtr surf;
};

struct ScaledEntry {
    const cairo_surface_t* src = nullptr;
    int w = 0;
    int h = 0;
    bool rotated = false;
    size_t bytes = 0;
    srb::util::CairoSurfaceSPtr surf;
};

struct ChalkboardCacheState {
    std::mutex mtx;
    std::vector<BaseTextureEntry> baseTextures;
    std::deque<ScaledEntry> scaledCache;
    size_t scaledBytes = 0;
};

ChalkboardCacheState& getCacheState() {
    static ChalkboardCacheState state;
    return state;
}

bool isChalkboardColor(Color c, const char*& filename, Color& canonicalColor, uint32_t& seed, bool& proceduralOnly) {
    proceduralOnly = false;
    if (sameRgb(c, CHALK_GREEN_COLOR)) {
        filename = "board-vert-craie.jpg";
        canonicalColor = CHALK_GREEN_COLOR;
        seed = 0x53451FU;
        return true;
    }
    if (sameRgb(c, CHALK_BLACK_COLOR)) {
        filename = nullptr;
        canonicalColor = CHALK_BLACK_COLOR;
        seed = 0xB1AC9U;
        proceduralOnly = true;
        return true;
    }
    if (sameRgb(c, CHALK_SLATE_COLOR)) {
        filename = "board-ardoise-craie.jpg";
        canonicalColor = CHALK_SLATE_COLOR;
        seed = 0xA4D015U;
        return true;
    }
    if (sameRgb(c, CHALK_NAVY_COLOR)) {
        filename = "board-bleu-craie.jpg";
        canonicalColor = CHALK_NAVY_COLOR;
        seed = 0xB1E9C4U;
        return true;
    }
    if (sameRgb(c, CHALK_GRAPHITE_COLOR)) {
        filename = "board-graphite-craie.jpg";
        canonicalColor = CHALK_GRAPHITE_COLOR;
        seed = 0x6A91FEU;
        return true;
    }
    if (sameRgb(c, CRUMPLED_PAPER_COLOR)) {
        filename = "board-papier-froisse.jpg";
        canonicalColor = CRUMPLED_PAPER_COLOR;
        seed = 0x3A17C9U;
        return true;
    }
    return false;
}

srb::util::CairoSurfaceSPtr getCachedChalkboardTexture(Color c) {
    const char* filename = nullptr;
    Color canonicalColor{};
    uint32_t seed = 0;
    bool proceduralOnly = false;
    if (!isChalkboardColor(c, filename, canonicalColor, seed, proceduralOnly)) {
        return nullptr;
    }

    ChalkboardCacheState& state = getCacheState();
    {
        std::lock_guard lock(state.mtx);
        for (const auto& entry: state.baseTextures) {
            if (sameRgb(entry.color, canonicalColor)) {
                return entry.surf;
            }
        }
    }

    srb::util::CairoSurfaceSPtr built =
            proceduralOnly ? buildChalkboardSurface(canonicalColor, seed) :
                             loadBrandPhotoSurface(filename, canonicalColor, seed);

    std::lock_guard lock(state.mtx);
    for (const auto& entry: state.baseTextures) {
        if (sameRgb(entry.color, canonicalColor)) {
            return entry.surf;
        }
    }
    state.baseTextures.push_back({canonicalColor, built});
    return built;
}

srb::util::CairoSurfaceSPtr getCachedScaledSurface(cairo_surface_t* src, double pageW, double pageH, bool rotate,
                                                   int dstW, int dstH) {
    ChalkboardCacheState& state = getCacheState();

    {
        std::lock_guard lock(state.mtx);
        for (auto it = state.scaledCache.begin(); it != state.scaledCache.end(); ++it) {
            if (it->src == src && it->w == dstW && it->h == dstH && it->rotated == rotate) {
                if (it != state.scaledCache.begin()) {
                    ScaledEntry promoted = std::move(*it);
                    state.scaledCache.erase(it);
                    state.scaledCache.push_front(std::move(promoted));
                    return state.scaledCache.front().surf;
                }
                return it->surf;
            }
        }
    }

    const int texW = std::max(1, cairo_image_surface_get_width(src));
    const int texH = std::max(1, cairo_image_surface_get_height(src));
    srb::util::CairoSurfaceSPtr scaled(cairo_image_surface_create(CAIRO_FORMAT_RGB24, dstW, dstH), srb::util::adopt);
    {
        srb::util::CairoSPtr scr(cairo_create(scaled.get()), srb::util::adopt);
        cairo_scale(scr.get(), static_cast<double>(dstW) / pageW, static_cast<double>(dstH) / pageH);
        if (rotate) {
            cairo_translate(scr.get(), pageW, 0.0);
            cairo_rotate(scr.get(), 1.5707963267948966);
            cairo_scale(scr.get(), pageH / static_cast<double>(texW), pageW / static_cast<double>(texH));
        } else {
            cairo_scale(scr.get(), pageW / static_cast<double>(texW), pageH / static_cast<double>(texH));
        }
        cairo_set_source_surface(scr.get(), src, 0.0, 0.0);
        cairo_pattern_set_filter(cairo_get_source(scr.get()), CAIRO_FILTER_BILINEAR);
        cairo_pattern_set_extend(cairo_get_source(scr.get()), CAIRO_EXTEND_PAD);
        cairo_set_operator(scr.get(), CAIRO_OPERATOR_SOURCE);
        cairo_paint(scr.get());
    }
    cairo_surface_flush(scaled.get());

    const int stride = cairo_image_surface_get_stride(scaled.get());
    const int height = cairo_image_surface_get_height(scaled.get());
    const size_t entryBytes =
            (stride > 0 && height > 0) ? (static_cast<size_t>(stride) * static_cast<size_t>(height)) : 0;

    if (entryBytes > 0 && entryBytes <= PlainBackgroundView::MAX_SCALED_CACHE_BYTES) {
        std::lock_guard lock(state.mtx);
        const bool baseStillCached =
                std::any_of(state.baseTextures.begin(), state.baseTextures.end(),
                            [src](const BaseTextureEntry& entry) { return entry.surf.get() == src; });
        if (baseStillCached) {
            for (auto it = state.scaledCache.begin(); it != state.scaledCache.end(); ++it) {
                if (it->src == src && it->w == dstW && it->h == dstH && it->rotated == rotate) {
                    if (it != state.scaledCache.begin()) {
                        ScaledEntry promoted = std::move(*it);
                        state.scaledCache.erase(it);
                        state.scaledCache.push_front(std::move(promoted));
                        return state.scaledCache.front().surf;
                    }
                    return it->surf;
                }
            }

            while (!state.scaledCache.empty() &&
                   (state.scaledCache.size() >= MAX_SCALED_CACHE_ENTRIES ||
                    state.scaledBytes + entryBytes > PlainBackgroundView::MAX_SCALED_CACHE_BYTES)) {
                state.scaledBytes -= state.scaledCache.back().bytes;
                state.scaledCache.pop_back();
            }
            state.scaledCache.push_front({src, dstW, dstH, rotate, entryBytes, scaled});
            state.scaledBytes += entryBytes;
        }
    }

    return scaled;
}
}  // namespace

PlainBackgroundView::PlainBackgroundView(double pageWidth, double pageHeight, Color backgroundColor):
        BackgroundView(pageWidth, pageHeight), backgroundColor(backgroundColor) {}

void PlainBackgroundView::clearCaches() {
    ChalkboardCacheState& state = getCacheState();
    std::lock_guard lock(state.mtx);
    state.scaledCache.clear();
    state.scaledBytes = 0;
    state.baseTextures.clear();
}

size_t PlainBackgroundView::getScaledCacheBytes() {
    ChalkboardCacheState& state = getCacheState();
    std::lock_guard lock(state.mtx);
    return state.scaledBytes;
}

void PlainBackgroundView::draw(cairo_t* cr) const {
    if (srb::util::CairoSurfaceSPtr chalkTex = getCachedChalkboardTexture(this->backgroundColor)) {
        const double texW = static_cast<double>(std::max(1, cairo_image_surface_get_width(chalkTex.get())));
        const double texH = static_cast<double>(std::max(1, cairo_image_surface_get_height(chalkTex.get())));
        const bool rotate = (texW > texH && this->pageHeight > this->pageWidth);

        cairo_surface_t* target = cairo_get_target(cr);
        const bool isImageTarget =
                (target != nullptr && cairo_surface_get_type(target) == CAIRO_SURFACE_TYPE_IMAGE);

        cairo_matrix_t ctm{};
        cairo_get_matrix(cr, &ctm);
        double devScaleX = 1.0;
        double devScaleY = 1.0;
        if (target != nullptr) {
            cairo_surface_get_device_scale(target, &devScaleX, &devScaleY);
        }
        const double sx = std::hypot(ctm.xx, ctm.yx) * devScaleX;
        const double sy = std::hypot(ctm.xy, ctm.yy) * devScaleY;
        const int rawDstW = static_cast<int>(std::lround(this->pageWidth * sx));
        const int rawDstH = static_cast<int>(std::lround(this->pageHeight * sy));

        cairo_save(cr);
        if (isImageTarget && rawDstW >= 8 && rawDstH >= 8) {
            int cacheW = rawDstW;
            int cacheH = rawDstH;
            if (cacheW > MAX_SCALED_EDGE || cacheH > MAX_SCALED_EDGE) {
                const double clampScale =
                        static_cast<double>(MAX_SCALED_EDGE) / static_cast<double>(std::max(cacheW, cacheH));
                cacheW = std::max(8, static_cast<int>(std::lround(cacheW * clampScale)));
                cacheH = std::max(8, static_cast<int>(std::lround(cacheH * clampScale)));
            }

            // Paint from bounded LRU RGB24 surface so thumbnails & stroke repaints do 1:1 blits
            srb::util::CairoSurfaceSPtr pre =
                    getCachedScaledSurface(chalkTex.get(), this->pageWidth, this->pageHeight, rotate, cacheW, cacheH);
            cairo_scale(cr, this->pageWidth / static_cast<double>(cacheW),
                        this->pageHeight / static_cast<double>(cacheH));
            cairo_set_source_surface(cr, pre.get(), 0.0, 0.0);
            cairo_pattern_set_filter(
                    cairo_get_source(cr),
                    (cacheW == rawDstW && cacheH == rawDstH) ? CAIRO_FILTER_NEAREST : CAIRO_FILTER_FAST);
            cairo_paint(cr);
        } else {
            if (rotate) {
                cairo_translate(cr, this->pageWidth, 0.0);
                cairo_rotate(cr, 1.5707963267948966);
                cairo_scale(cr, this->pageHeight / texW, this->pageWidth / texH);
            } else {
                cairo_scale(cr, this->pageWidth / texW, this->pageHeight / texH);
            }
            cairo_set_source_surface(cr, chalkTex.get(), 0.0, 0.0);
            cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_BILINEAR);
            cairo_paint(cr);
        }
        cairo_restore(cr);
        return;
    }
    Util::cairo_set_source_rgbi(cr, this->backgroundColor);
    cairo_paint(cr);
}

std::pair<int, int> PlainBackgroundView::getIndexBounds(double min, double max, double step, double margin,
                                                        double length) {
    return {ceil_cast<int>(std::max(min, margin) / step), floor_cast<int>(std::min(max, length - margin) / step)};
}
