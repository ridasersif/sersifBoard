#include "SmartInkService.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <map>
#include <mutex>
#include <sstream>
#include <thread>
#include <unordered_set>
#include <utility>
#include <vector>

#include <cairo.h>
#include <fontconfig/fontconfig.h>
#include <glib.h>
#include <json/json.h>

#include "control/Control.h"
#include "control/shaperecognizer/ShapeRecognizer.h"
#include "control/tools/EditSelection.h"
#include "gui/MainWindow.h"
#include "gui/XournalView.h"
#include "model/Document.h"
#include "model/Font.h"
#include "model/Layer.h"
#include "model/LineStyle.h"
#include "model/Point.h"
#include "model/Stroke.h"
#include "model/StrokeStyle.h"
#include "model/Text.h"
#include "model/XojPage.h"
#include "undo/DeleteUndoAction.h"
#include "undo/GroupUndoAction.h"
#include "undo/InsertUndoAction.h"
#include "undo/UndoRedoHandler.h"
#include "util/Color.h"
#include "util/PathUtil.h"
#include "util/raii/GObjectSPtr.h"

#include <curl/curl.h>

#ifdef _WIN32
#include <windows.h>
#include <msinkaut.h>
#include <msinkaut_i.c>
#include <spellcheck.h>
#ifdef DELETE
#undef DELETE
#endif
#endif

namespace sersif::service {

namespace {

struct StrokeSnapshot {
    const Stroke* ptr = nullptr;
    size_t pageIdx = 0;
    Layer* layer = nullptr;
    std::vector<Point> points;
    uint32_t color = 0x38bdf8U;
    double width = 2.0;
    StrokeTool tool = StrokeTool::PEN;
    std::vector<double> dashes;
    double minX = 0.0;
    double minY = 0.0;
    double maxX = 0.0;
    double maxY = 0.0;

    double w() const { return maxX - minX; }
    double h() const { return maxY - minY; }
    double cx() const { return (minX + maxX) * 0.5; }
    double cy() const { return (minY + maxY) * 0.5; }
};

struct LineBlock {
    size_t pageIdx = 0;
    Layer* layer = nullptr;
    std::vector<size_t> strokeIndices;
    double minX = 0.0;
    double minY = 0.0;
    double maxX = 0.0;
    double maxY = 0.0;
    double alignedX = 0.0;
    uint32_t color = 0x38bdf8U;
    double fontSize = 18.0;
    std::string recognizedText;
    size_t spellFixes = 0;
};

struct ShapeReplacement {
    size_t pageIdx = 0;
    Layer* layer = nullptr;
    const Stroke* origPtr = nullptr;
    std::vector<Point> newPoints;
    uint32_t color = 0x38bdf8U;
    double width = 2.0;
    StrokeTool tool = StrokeTool::PEN;
    std::vector<double> dashes;
};

struct WorkerJob {
    Control* control = nullptr;
    SmartInkScope scope = SmartInkScope::Selection;
    SmartInkConfig cfg;
    std::vector<StrokeSnapshot> snapshots;
    std::function<void(SmartInkResult)> callback;
};

struct IdleApplyPayload {
    Control* control = nullptr;
    SmartInkScope scope = SmartInkScope::Selection;
    SmartInkConfig cfg;
    std::vector<StrokeSnapshot> snapshots;
    std::vector<ShapeReplacement> shapeReplacements;
    std::vector<LineBlock> textLines;
    bool usedAiVision = false;
    std::string aiNotice;
    std::function<void(SmartInkResult)> callback;
};

uint32_t harmonizeBoardColor(uint32_t rgb, bool darkPageHint) {
    uint32_t r = (rgb >> 16) & 0xFFU;
    uint32_t g = (rgb >> 8) & 0xFFU;
    uint32_t b = rgb & 0xFFU;
    double lum = 0.299 * r + 0.587 * g + 0.114 * b;
    if (std::max({r, g, b}) - std::min({r, g, b}) < 36U) {
        if (darkPageHint) {
            return (lum < 140.0) ? 0xf8fafcU : 0xe2e8f0U;
        }
        return (lum > 180.0) ? 0x0f172aU : 0x1e293bU;
    }
    if (b >= r && b >= g) {
        return darkPageHint ? 0x38bdf8U : 0x0284c7U;
    }
    if (g >= r && g >= b) {
        return darkPageHint ? 0x34d399U : 0x059669U;
    }
    if (r >= g && r >= b) {
        if (g > 130U) {
            return darkPageHint ? 0xfbbf24U : 0xd97706U;
        }
        return darkPageHint ? 0xfb7185U : 0xdc2626U;
    }
    return rgb;
}

uint32_t resolveOutputColor(uint32_t origRgb, const SmartInkConfig& cfg, bool darkPageHint) {
    if (cfg.colorMode == "fixed") {
        return cfg.fixedColor;
    }
    if (cfg.colorMode == "harmonize") {
        return harmonizeBoardColor(origRgb, darkPageHint);
    }
    return origRgb;
}

std::string trimCopy(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) {
        return "";
    }
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

#ifdef _WIN32
static const GUID kClsidInkRecognizers = {0x9FD4E808, 0xF6E6, 0x4E65, {0x98, 0xD3, 0xAA, 0x39, 0x05, 0x4C, 0x12, 0x55}};
static const GUID kClsidInkDisp = {0x937C1A34, 0x151D, 0x4610, {0x9C, 0xA6, 0xA8, 0xCC, 0x9B, 0xDB, 0x5D, 0x83}};

std::string wideToUtf8(const wchar_t* ws) {
    if (!ws || !*ws) {
        return "";
    }
    int len = WideCharToMultiByte(CP_UTF8, 0, ws, -1, nullptr, 0, nullptr, nullptr);
    if (len <= 1) {
        return "";
    }
    std::string out(static_cast<size_t>(len - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, ws, -1, out.data(), len, nullptr, nullptr);
    return out;
}

std::wstring utf8ToWide(const std::string& s) {
    if (s.empty()) {
        return L"";
    }
    int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    if (len <= 1) {
        return L"";
    }
    std::wstring out(static_cast<size_t>(len - 1), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, out.data(), len);
    return out;
}

HRESULT dispCall(IDispatch* p, LPCOLESTR name, WORD flags, VARIANT* args, UINT cArgs, VARIANT* res) {
    if (!p) {
        return E_POINTER;
    }
    DISPID id = 0;
    LPOLESTR n = const_cast<LPOLESTR>(name);
    HRESULT hr = p->GetIDsOfNames(IID_NULL, &n, 1, LOCALE_USER_DEFAULT, &id);
    if (FAILED(hr)) {
        return hr;
    }
    DISPPARAMS dp{};
    dp.rgvarg = args;
    dp.cArgs = cArgs;
    DISPID putId = DISPID_PROPERTYPUT;
    if (flags & (DISPATCH_PROPERTYPUT | DISPATCH_PROPERTYPUTREF)) {
        dp.cNamedArgs = 1;
        dp.rgdispidNamedArgs = &putId;
    }
    return p->Invoke(id, IID_NULL, LOCALE_USER_DEFAULT, flags, &dp, res, nullptr, nullptr);
}

VARIANT makePointVariant(const std::vector<LONG>& xy) {
    SAFEARRAY* psa = SafeArrayCreateVector(VT_I4, 0, static_cast<ULONG>(xy.size()));
    LONG* pd = nullptr;
    if (psa && SUCCEEDED(SafeArrayAccessData(psa, reinterpret_cast<void**>(&pd)))) {
        for (size_t i = 0; i < xy.size(); ++i) {
            pd[i] = xy[i];
        }
        SafeArrayUnaccessData(psa);
    }
    VARIANT v;
    VariantInit(&v);
    v.vt = VT_ARRAY | VT_I4;
    v.parray = psa;
    return v;
}

class WinInkEngine {
public:
    WinInkEngine() = default;
    ~WinInkEngine() { cleanup(); }

    bool init(const std::string& langPref) {
        if (initialized) {
            return ctxDisp != nullptr;
        }
        initialized = true;
        IDispatch* pRecs = nullptr;
        if (FAILED(CoCreateInstance(kClsidInkRecognizers, nullptr, CLSCTX_INPROC_SERVER, IID_IDispatch,
                                    reinterpret_cast<void**>(&pRecs))) ||
            !pRecs) {
            return false;
        }

        VARIANT cnt{};
        VariantInit(&cnt);
        dispCall(pRecs, L"Count", DISPATCH_PROPERTYGET, nullptr, 0, &cnt);
        LONG total = (cnt.vt == VT_I4) ? cnt.lVal : 0;
        VariantClear(&cnt);

        IDispatch* chosen = nullptr;
        IDispatch* fallbackText = nullptr;

        for (LONG i = 0; i < total; ++i) {
            VARIANT arg;
            VariantInit(&arg);
            arg.vt = VT_I4;
            arg.lVal = i;
            VARIANT item{};
            VariantInit(&item);
            if (SUCCEEDED(dispCall(pRecs, L"Item", DISPATCH_METHOD, &arg, 1, &item)) && item.pdispVal) {
                VARIANT nm{};
                VariantInit(&nm);
                dispCall(item.pdispVal, L"Name", DISPATCH_PROPERTYGET, nullptr, 0, &nm);
                std::wstring wname = (nm.vt == VT_BSTR && nm.bstrVal) ? nm.bstrVal : L"";
                VariantClear(&nm);

                const bool isGesture = (wname.find(L"Gesture") != std::wstring::npos);
                if (!isGesture) {
                    if (!fallbackText) {
                        fallbackText = item.pdispVal;
                        fallbackText->AddRef();
                    }
                    bool wantFr = (langPref == "fr-FR" || langPref == "auto");
                    bool matchFr = (wname.find(L"Fran") != std::wstring::npos ||
                                    wname.find(L"French") != std::wstring::npos);
                    bool matchEn = (wname.find(L"English") != std::wstring::npos);
                    if ((wantFr && matchFr) || (!wantFr && matchEn)) {
                        chosen = item.pdispVal;
                        chosen->AddRef();
                        VariantClear(&item);
                        break;
                    }
                }
            }
            VariantClear(&item);
        }

        IDispatch* targetRec = chosen ? chosen : fallbackText;
        if (targetRec) {
            VARIANT ctxV{};
            VariantInit(&ctxV);
            if (SUCCEEDED(dispCall(targetRec, L"CreateRecognizerContext", DISPATCH_METHOD, nullptr, 0, &ctxV)) &&
                ctxV.pdispVal) {
                ctxDisp = ctxV.pdispVal;
                ctxDisp->AddRef();
            }
            VariantClear(&ctxV);
        }
        if (chosen) {
            chosen->Release();
        }
        if (fallbackText) {
            fallbackText->Release();
        }
        pRecs->Release();
        return ctxDisp != nullptr;
    }

    std::string recognizeLine(const std::vector<const StrokeSnapshot*>& strokes, double originX, double originY) {
        if (!ctxDisp || strokes.empty()) {
            return "";
        }
        IInkDisp* pInk = nullptr;
        if (FAILED(CoCreateInstance(kClsidInkDisp, nullptr, CLSCTX_INPROC_SERVER, IID_IInkDisp,
                                    reinterpret_cast<void**>(&pInk))) ||
            !pInk) {
            return "";
        }

        const double kScale = 32.0;
        VARIANT empty;
        VariantInit(&empty);
        for (const StrokeSnapshot* s: strokes) {
            if (!s || s->points.empty()) {
                continue;
            }
            std::vector<LONG> coords;
            coords.reserve(s->points.size() * 2 + 2);
            for (const Point& pt: s->points) {
                LONG hx = static_cast<LONG>(std::round((pt.x - originX) * kScale)) + 200;
                LONG hy = static_cast<LONG>(std::round((pt.y - originY) * kScale)) + 200;
                coords.push_back(hx);
                coords.push_back(hy);
            }
            if (coords.size() == 2) {
                coords.push_back(coords[0] + 15);
                coords.push_back(coords[1] + 15);
            }
            VARIANT pts = makePointVariant(coords);
            IInkStrokeDisp* stDisp = nullptr;
            pInk->CreateStroke(pts, empty, &stDisp);
            VariantClear(&pts);
            if (stDisp) {
                stDisp->Release();
            }
        }

        std::string recognized;
        IInkStrokes* pInkStrokes = nullptr;
        if (SUCCEEDED(pInk->get_Strokes(&pInkStrokes)) && pInkStrokes) {
            VARIANT sArg;
            VariantInit(&sArg);
            sArg.vt = VT_DISPATCH;
            sArg.pdispVal = pInkStrokes;
            if (SUCCEEDED(dispCall(ctxDisp, L"Strokes", DISPATCH_PROPERTYPUTREF, &sArg, 1, nullptr))) {
                dispCall(ctxDisp, L"EndInkInput", DISPATCH_METHOD, nullptr, 0, nullptr);
                LONG status = 0;
                VARIANT stVar;
                VariantInit(&stVar);
                stVar.vt = VT_I4 | VT_BYREF;
                stVar.plVal = &status;
                VARIANT resVar;
                VariantInit(&resVar);
                if (SUCCEEDED(dispCall(ctxDisp, L"Recognize", DISPATCH_METHOD, &stVar, 1, &resVar)) &&
                    resVar.pdispVal) {
                    IInkRecognitionResult* pRes = nullptr;
                    if (SUCCEEDED(resVar.pdispVal->QueryInterface(IID_IInkRecognitionResult,
                                                                  reinterpret_cast<void**>(&pRes))) &&
                        pRes) {
                        BSTR top = nullptr;
                        if (SUCCEEDED(pRes->get_TopString(&top)) && top) {
                            recognized = trimCopy(wideToUtf8(top));
                            SysFreeString(top);
                        }
                        pRes->Release();
                    }
                    VariantClear(&resVar);
                }
            }
            VARIANT nullArg;
            VariantInit(&nullArg);
            nullArg.vt = VT_DISPATCH;
            nullArg.pdispVal = nullptr;
            dispCall(ctxDisp, L"Strokes", DISPATCH_PROPERTYPUTREF, &nullArg, 1, nullptr);
            pInkStrokes->Release();
        }
        pInk->Release();
        return recognized;
    }

private:
    void cleanup() {
        if (ctxDisp) {
            ctxDisp->Release();
            ctxDisp = nullptr;
        }
    }

    bool initialized = false;
    IDispatch* ctxDisp = nullptr;
};

class WinSpellEngine {
public:
    WinSpellEngine() = default;
    ~WinSpellEngine() { cleanup(); }

    bool init(const std::string& langPref) {
        if (initialized) {
            return checker != nullptr;
        }
        initialized = true;
        ISpellCheckerFactory* pFact = nullptr;
        if (FAILED(CoCreateInstance(__uuidof(SpellCheckerFactory), nullptr, CLSCTX_INPROC_SERVER,
                                    __uuidof(ISpellCheckerFactory), reinterpret_cast<void**>(&pFact))) ||
            !pFact) {
            return false;
        }
        std::wstring lang = (langPref == "en-US") ? L"en-US" : L"fr-FR";
        BOOL supp = FALSE;
        pFact->IsSupported(lang.c_str(), &supp);
        if (!supp) {
            lang = L"en-US";
            pFact->IsSupported(lang.c_str(), &supp);
        }
        if (supp) {
            pFact->CreateSpellChecker(lang.c_str(), &checker);
        }
        pFact->Release();
        return checker != nullptr;
    }

    std::string fixSpelling(const std::string& utf8Text, size_t& fixCountOut) {
        fixCountOut = 0;
        if (!checker || utf8Text.empty()) {
            return utf8Text;
        }
        std::wstring wText = utf8ToWide(utf8Text);
        if (wText.empty()) {
            return utf8Text;
        }

        IEnumSpellingError* pErrs = nullptr;
        if (FAILED(checker->Check(wText.c_str(), &pErrs)) || !pErrs) {
            return utf8Text;
        }

        struct FixSpan {
            ULONG start = 0;
            ULONG len = 0;
            std::wstring replacement;
        };
        std::vector<FixSpan> fixes;

        ISpellingError* pErr = nullptr;
        while (pErrs->Next(&pErr) == S_OK && pErr) {
            CORRECTIVE_ACTION act = CORRECTIVE_ACTION_NONE;
            pErr->get_CorrectiveAction(&act);
            ULONG s = 0;
            ULONG l = 0;
            pErr->get_StartIndex(&s);
            pErr->get_Length(&l);

            if (s + l <= wText.size() && l >= 2) {
                std::wstring orig = wText.substr(s, l);
                bool hasDigitOrSym = false;
                bool allUpper = true;
                for (wchar_t ch: orig) {
                    if (iswdigit(ch) || ch == L'=' || ch == L'+' || ch == L'/' || ch == L'_') {
                        hasDigitOrSym = true;
                    }
                    if (!iswupper(ch)) {
                        allUpper = false;
                    }
                }
                if (!hasDigitOrSym && !allUpper) {
                    std::wstring rep;
                    if (act == CORRECTIVE_ACTION_REPLACE) {
                        LPWSTR r = nullptr;
                        if (SUCCEEDED(pErr->get_Replacement(&r)) && r) {
                            rep = r;
                            CoTaskMemFree(r);
                        }
                    } else if (act == CORRECTIVE_ACTION_GET_SUGGESTIONS) {
                        IEnumString* pSug = nullptr;
                        if (SUCCEEDED(checker->Suggest(orig.c_str(), &pSug)) && pSug) {
                            LPWSTR top = nullptr;
                            if (pSug->Next(1, &top, nullptr) == S_OK && top) {
                                rep = top;
                                CoTaskMemFree(top);
                            }
                            pSug->Release();
                        }
                    }
                    if (!rep.empty() && rep != orig) {
                        if (iswupper(orig[0]) && iswlower(rep[0])) {
                            rep[0] = static_cast<wchar_t>(towupper(rep[0]));
                        }
                        fixes.push_back({s, l, std::move(rep)});
                    }
                }
            }
            pErr->Release();
        }
        pErrs->Release();

        if (fixes.empty()) {
            return utf8Text;
        }
        std::sort(fixes.begin(), fixes.end(),
                  [](const FixSpan& a, const FixSpan& b) { return a.start > b.start; });
        for (const auto& f: fixes) {
            if (f.start + f.len <= wText.size()) {
                wText.replace(f.start, f.len, f.replacement);
                fixCountOut++;
            }
        }
        return wideToUtf8(wText.c_str());
    }

private:
    void cleanup() {
        if (checker) {
            checker->Release();
            checker = nullptr;
        }
    }

    bool initialized = false;
    ISpellChecker* checker = nullptr;
};
#endif

cairo_status_t pngWriteCallback(void* closure, const unsigned char* data, unsigned int length) {
    auto* buf = static_cast<std::vector<unsigned char>*>(closure);
    buf->insert(buf->end(), data, data + length);
    return CAIRO_STATUS_SUCCESS;
}

size_t curlWriteCallback(void* contents, size_t size, size_t nmemb, void* userp) {
    auto* out = static_cast<std::string*>(userp);
    out->append(static_cast<const char*>(contents), size * nmemb);
    return size * nmemb;
}

std::string renderBlocksToPngBase64(const std::vector<LineBlock>& blocks, const std::vector<StrokeSnapshot>& snapshots,
                                    const std::vector<size_t>& blockIndices) {
    if (blockIndices.empty()) {
        return "";
    }

    const double scale = 2.0;
    const double badgeW = 68.0;
    const double padY = 22.0;
    const double rowGap = 28.0;

    double maxRowW = 240.0;
    double totalH = padY;
    for (size_t bi: blockIndices) {
        const auto& blk = blocks[bi];
        double bw = std::max(40.0, blk.maxX - blk.minX);
        double bh = std::max(24.0, blk.maxY - blk.minY);
        maxRowW = std::max(maxRowW, bw);
        totalH += bh * scale + rowGap;
    }

    int imgW = std::clamp(static_cast<int>(std::ceil(badgeW + maxRowW * scale + 48.0)), 320, 2200);
    int imgH = std::clamp(static_cast<int>(std::ceil(totalH + 16.0)), 140, 2800);
    double drawScale = scale;
    if (badgeW + maxRowW * scale + 48.0 > 2200.0) {
        drawScale = (2200.0 - badgeW - 48.0) / maxRowW;
    }

    cairo_surface_t* surf = cairo_image_surface_create(CAIRO_FORMAT_RGB24, imgW, imgH);
    cairo_t* cr = cairo_create(surf);

    cairo_set_source_rgb(cr, 1.0, 1.0, 1.0);
    cairo_paint(cr);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
    cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
    cairo_set_font_size(cr, 17.0);

    double curY = padY;
    for (size_t k = 0; k < blockIndices.size(); ++k) {
        const auto& blk = blocks[blockIndices[k]];
        double bh = std::max(24.0, blk.maxY - blk.minY) * drawScale;

        // Clear left row number badge [1], [2]...
        cairo_set_source_rgb(cr, 0.78, 0.14, 0.14);
        std::string badge = "[" + std::to_string(k + 1) + "]";
        cairo_move_to(cr, 12.0, curY + bh * 0.62);
        cairo_show_text(cr, badge.c_str());

        // Crisp dark strokes on pure white background for optimal Vision OCR
        cairo_set_source_rgb(cr, 0.05, 0.07, 0.10);
        for (size_t si: blk.strokeIndices) {
            const auto& s = snapshots[si];
            if (s.points.empty()) {
                continue;
            }
            cairo_set_line_width(cr, std::max(2.8, s.width * drawScale * 0.9));
            cairo_new_path(cr);
            for (size_t pi = 0; pi < s.points.size(); ++pi) {
                double px = badgeW + (s.points[pi].x - blk.minX) * drawScale;
                double py = curY + (s.points[pi].y - blk.minY) * drawScale;
                if (pi == 0) {
                    cairo_move_to(cr, px, py);
                } else {
                    cairo_line_to(cr, px, py);
                }
            }
            if (s.points.size() == 1) {
                double px = badgeW + (s.points[0].x - blk.minX) * drawScale;
                double py = curY + (s.points[0].y - blk.minY) * drawScale;
                cairo_line_to(cr, px + 0.5, py + 0.5);
            }
            cairo_stroke(cr);
        }

        // Subtle separator line between numbered rows
        double sepY = curY + bh + rowGap * 0.5;
        cairo_set_source_rgb(cr, 0.90, 0.92, 0.95);
        cairo_set_line_width(cr, 1.0);
        cairo_move_to(cr, 8.0, sepY);
        cairo_line_to(cr, imgW - 8.0, sepY);
        cairo_stroke(cr);

        curY += bh + rowGap;
    }

    std::vector<unsigned char> pngBytes;
    cairo_surface_write_to_png_stream(surf, pngWriteCallback, &pngBytes);
    cairo_destroy(cr);
    cairo_surface_destroy(surf);

    if (pngBytes.empty()) {
        return "";
    }
    gchar* b64 = g_base64_encode(pngBytes.data(), pngBytes.size());
    std::string out = b64 ? b64 : "";
    g_free(b64);
    return out;
}

std::string stripCodeFences(std::string s) {
    s = trimCopy(s);
    if (s.rfind("```", 0) == 0) {
        size_t firstNl = s.find('\n');
        if (firstNl != std::string::npos) {
            s = s.substr(firstNl + 1);
        }
        size_t lastFence = s.rfind("```");
        if (lastFence != std::string::npos) {
            s = s.substr(0, lastFence);
        }
    }
    return trimCopy(s);
}

bool callVisionAiForBatch(const SmartInkConfig& cfg, std::vector<LineBlock>& blocks,
                          const std::vector<StrokeSnapshot>& snapshots, const std::vector<size_t>& blockIndices,
                          std::string& errOut) {
    if (blockIndices.empty()) {
        return false;
    }

    std::string key = trimCopy(cfg.apiKey);
    if (key.empty() && cfg.engineMode == "gemini") {
        if (const char* envKey = g_getenv("GEMINI_API_KEY")) {
            key = trimCopy(envKey);
        } else if (const char* gKey = g_getenv("GOOGLE_API_KEY")) {
            key = trimCopy(gKey);
        }
    } else if (key.empty() && cfg.engineMode == "openai") {
        if (const char* envKey = g_getenv("OPENAI_API_KEY")) {
            key = trimCopy(envKey);
        }
    }

    if ((cfg.engineMode == "gemini" || cfg.engineMode == "openai") && key.empty()) {
        errOut = "Mode IA actif sans clé API (ajoutez votre clé dans ⚙ Configurer Plume).";
        return false;
    }

    std::string b64Png = renderBlocksToPngBase64(blocks, snapshots, blockIndices);
    if (b64Png.empty()) {
        errOut = "Échec du rendu PNG pour l'IA.";
        return false;
    }

    std::string langHint = "French or English (auto-detect)";
    if (cfg.language == "fr-FR") {
        langHint = "French (with mathematical symbols)";
    } else if (cfg.language == "en-US") {
        langHint = "English (with mathematical symbols)";
    }

    std::ostringstream prompt;
    prompt << "Look at the handwritten rows labeled [1], [2], ..., [" << blockIndices.size() << "] from top to bottom.\n"
           << "Language context: " << langHint << ".\n"
           << "Transcribe each numbered row accurately.\n"
           << "CRITICAL RULES:\n"
           << "1. Read EVERY digit, letter, variable, and equation accurately (distinguish 1, 7, 4, 9, +, =, -, x, X, Δ, D).\n"
           << "2. Use crisp Unicode math notation when present: superscripts (², ³, ⁿ), multiplication (×), arrow (⇒, →), square root (√), delta (Δ), ≤, ≥, ≠.\n"
           << "3. "
           << (cfg.fixSpelling ?
                       "Fix any spelling, accent, or obvious grammar mistakes in natural language sentences (e.g. 'pour resoudre cet Equation Il fou calcul D' -> 'Donc pour résoudre cette équation, il faut calculer D') while keeping math equations untouched." :
                       "Preserve the written wording faithfully.")
           << "\n4. Return ONLY valid JSON in this exact format: {\"lines\":[{\"id\":1,\"text\":\"...\"}]} with exact integer id 1.."
           << blockIndices.size() << ".";

    Json::Value reqRoot;
    std::string url;
    struct curl_slist* headers = nullptr;
    headers = curl_slist_append(headers, "Content-Type: application/json");

    if (cfg.engineMode == "gemini") {
        std::string model = cfg.modelName.empty() ? "gemini-2.5-flash" : cfg.modelName;
        url = cfg.apiEndpoint.empty() ?
                      ("https://generativelanguage.googleapis.com/v1beta/models/" + model + ":generateContent") :
                      cfg.apiEndpoint;
        headers = curl_slist_append(headers, ("x-goog-api-key: " + key).c_str());

        Json::Value textPart;
        textPart["text"] = prompt.str();
        Json::Value inlineData;
        inlineData["mimeType"] = "image/png";
        inlineData["data"] = b64Png;
        Json::Value imgPart;
        imgPart["inlineData"] = inlineData;
        Json::Value content;
        content["role"] = "user";
        content["parts"].append(textPart);
        content["parts"].append(imgPart);
        reqRoot["contents"].append(content);
        reqRoot["generationConfig"]["responseMimeType"] = "application/json";
        reqRoot["generationConfig"]["temperature"] = 0.1;
    } else if (cfg.engineMode == "ollama") {
        std::string model = cfg.modelName.empty() ? "qwen2.5vl:7b" : cfg.modelName;
        url = cfg.apiEndpoint.empty() ? "http://localhost:11434/api/chat" : cfg.apiEndpoint;
        Json::Value msg;
        msg["role"] = "user";
        msg["content"] = prompt.str();
        msg["images"].append(b64Png);
        reqRoot["model"] = model;
        reqRoot["stream"] = false;
        reqRoot["format"] = "json";
        reqRoot["messages"].append(msg);
    } else {
        std::string model = cfg.modelName.empty() ? "gpt-4o-mini" : cfg.modelName;
        url = cfg.apiEndpoint.empty() ? "https://api.openai.com/v1/chat/completions" : cfg.apiEndpoint;
        headers = curl_slist_append(headers, ("Authorization: Bearer " + key).c_str());

        Json::Value textPart;
        textPart["type"] = "text";
        textPart["text"] = prompt.str();
        Json::Value imgPart;
        imgPart["type"] = "image_url";
        imgPart["image_url"]["url"] = "data:image/png;base64," + b64Png;
        Json::Value msg;
        msg["role"] = "user";
        msg["content"].append(textPart);
        msg["content"].append(imgPart);
        reqRoot["model"] = model;
        reqRoot["temperature"] = 0.1;
        reqRoot["response_format"]["type"] = "json_object";
        reqRoot["messages"].append(msg);
    }

    Json::StreamWriterBuilder wbuilder;
    wbuilder["indentation"] = "";
    std::string reqBody = Json::writeString(wbuilder, reqRoot);

    CURL* curl = curl_easy_init();
    if (!curl) {
        curl_slist_free_all(headers);
        errOut = "libcurl indisponible.";
        return false;
    }

    std::string respBody;
    long httpCode = 0;
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, reqBody.c_str());
    curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, static_cast<long>(reqBody.size()));
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, curlWriteCallback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &respBody);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 30L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 8L);

    CURLcode rc = curl_easy_perform(curl);
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &httpCode);
    curl_easy_cleanup(curl);
    curl_slist_free_all(headers);

    if (rc != CURLE_OK) {
        errOut = std::string("Erreur réseau IA : ") + curl_easy_strerror(rc);
        return false;
    }
    if (httpCode < 200 || httpCode >= 300) {
        errOut = "Erreur serveur IA (HTTP " + std::to_string(httpCode) + ")";
        return false;
    }

    Json::CharReaderBuilder rbuilder;
    std::istringstream iss(respBody);
    Json::Value respJson;
    std::string jsonErr;
    if (!Json::parseFromStream(rbuilder, iss, &respJson, &jsonErr)) {
        errOut = "Réponse JSON IA invalide.";
        return false;
    }

    std::string modelText;
    if (cfg.engineMode == "gemini") {
        modelText = respJson["candidates"][0]["content"]["parts"][0]["text"].asString();
    } else if (cfg.engineMode == "ollama") {
        modelText = respJson["message"]["content"].asString();
    } else {
        modelText = respJson["choices"][0]["message"]["content"].asString();
    }
    modelText = stripCodeFences(modelText);

    std::istringstream mss(modelText);
    Json::Value parsedLines;
    if (!Json::parseFromStream(rbuilder, mss, &parsedLines, &jsonErr)) {
        errOut = "Le modèle IA n'a pas renvoyé un JSON lisible.";
        return false;
    }

    const Json::Value& arr = parsedLines["lines"];
    if (!arr.isArray()) {
        errOut = "Format JSON inattendu depuis l'IA.";
        return false;
    }

    size_t matched = 0;
    for (const Json::Value& item: arr) {
        int id = item.get("id", 0).asInt();
        std::string txt = trimCopy(item.get("text", "").asString());
        if (id >= 1 && static_cast<size_t>(id) <= blockIndices.size() && !txt.empty()) {
            blocks[blockIndices[static_cast<size_t>(id - 1)]].recognizedText = txt;
            matched++;
        }
    }
    if (matched == 0) {
        errOut = "Aucune ligne retournée par l'IA.";
        return false;
    }
    return true;
}

bool tryRecognizeArrow(const StrokeSnapshot& s, double minLineLen, std::vector<Point>& outPts) {
    if (s.points.size() < 2) {
        return false;
    }
    const Point& a = s.points.front();
    const Point& b = s.points.back();
    double len = std::hypot(b.x - a.x, b.y - a.y);
    if (len < minLineLen) {
        return false;
    }
    double totalLen = 0.0;
    for (size_t i = 1; i < s.points.size(); ++i) {
        totalLen += std::hypot(s.points[i].x - s.points[i - 1].x, s.points[i].y - s.points[i - 1].y);
    }
    if (totalLen > 1e-3 && (len / totalLen) > 0.92) {
        outPts = {Point(a.x, a.y), Point(b.x, b.y)};
        return true;
    }
    return false;
}

void processWorker(WorkerJob* jobRaw) {
    std::unique_ptr<WorkerJob> job(jobRaw);
    if (!job) {
        return;
    }

#ifdef _WIN32
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    WinInkEngine inkEngine;
    WinSpellEngine spellEngine;
#endif

    // 1. Estimate median handwriting stroke height to separate handwriting vs large geometric sketches
    std::vector<double> heights;
    heights.reserve(job->snapshots.size());
    for (const auto& s: job->snapshots) {
        double hh = s.h();
        if (hh > 4.0 && hh < 75.0) {
            heights.push_back(hh);
        }
    }
    double medH = 22.0;
    if (!heights.empty()) {
        std::sort(heights.begin(), heights.end());
        medH = heights[heights.size() / 2];
    }

    const double minShapeSize = std::clamp(medH * 2.0, 52.0, 105.0);
    const double minAxisLen = std::max(140.0, medH * 3.4);
    std::vector<bool> usedAsShape(job->snapshots.size(), false);
    std::vector<ShapeReplacement> shapeReps;

    if (job->cfg.beautifyShapes) {
        ShapeRecognizer reco;
        for (size_t i = 0; i < job->snapshots.size(); ++i) {
            const auto& snap = job->snapshots[i];
            if (snap.points.size() < 2) {
                continue;
            }
            // Protect math symbols ('=', '-', '+', '<', '>') from being treated as geometric shapes
            if (snap.w() < 48.0 && snap.h() < 24.0) {
                continue;
            }

            bool candidateShape = (snap.w() >= minShapeSize && snap.h() >= minShapeSize * 0.65) ||
                                  (snap.w() >= minAxisLen && snap.h() <= 18.0) ||
                                  (snap.h() >= minAxisLen && snap.w() <= 18.0);
            if (!candidateShape) {
                continue;
            }

            auto tmpStroke = std::make_unique<Stroke>();
            for (const Point& pt: snap.points) {
                tmpStroke->addPoint(pt);
            }
            tmpStroke->setWidth(snap.width);

            std::unique_ptr<Stroke> perfect = reco.recognizePatterns(tmpStroke.get(), minShapeSize);
            if (perfect && !perfect->getPointVector().empty()) {
                ShapeReplacement rep;
                rep.pageIdx = snap.pageIdx;
                rep.layer = snap.layer;
                rep.origPtr = snap.ptr;
                rep.newPoints = perfect->getPointVector();
                rep.color = resolveOutputColor(snap.color, job->cfg, true);
                rep.width = snap.width;
                rep.tool = snap.tool;
                rep.dashes = snap.dashes;
                shapeReps.push_back(std::move(rep));
                usedAsShape[i] = true;
                continue;
            }

            std::vector<Point> linePts;
            if (tryRecognizeArrow(snap, minAxisLen, linePts)) {
                ShapeReplacement rep;
                rep.pageIdx = snap.pageIdx;
                rep.layer = snap.layer;
                rep.origPtr = snap.ptr;
                rep.newPoints = std::move(linePts);
                rep.color = resolveOutputColor(snap.color, job->cfg, true);
                rep.width = snap.width;
                rep.tool = snap.tool;
                rep.dashes = snap.dashes;
                shapeReps.push_back(std::move(rep));
                usedAsShape[i] = true;
            }
        }
    }

    // 2. Group handwriting strokes into horizontal lines & blocks per (pageIdx, layer)
    struct PageLayerKey {
        size_t pageIdx = 0;
        Layer* layer = nullptr;
        bool operator<(const PageLayerKey& o) const {
            return std::tie(pageIdx, layer) < std::tie(o.pageIdx, o.layer);
        }
    };
    std::map<PageLayerKey, std::vector<size_t>> byBucket;
    for (size_t i = 0; i < job->snapshots.size(); ++i) {
        if (!usedAsShape[i] && !job->snapshots[i].points.empty()) {
            byBucket[{job->snapshots[i].pageIdx, job->snapshots[i].layer}].push_back(i);
        }
    }

    std::vector<LineBlock> lineBlocks;
    for (auto& [key, indices]: byBucket) {
        std::sort(indices.begin(), indices.end(), [&](size_t a, size_t b) {
            return job->snapshots[a].cy() < job->snapshots[b].cy();
        });

        struct Band {
            double minY = 0.0;
            double maxY = 0.0;
            std::vector<size_t> items;
        };
        std::vector<Band> bands;
        const double lineTol = std::clamp(medH * 0.72, 16.0, 36.0);

        for (size_t idx: indices) {
            const auto& s = job->snapshots[idx];
            bool placed = false;
            for (auto& b: bands) {
                double overlap = std::min(b.maxY, s.maxY) - std::max(b.minY, s.minY);
                double bandCy = (b.minY + b.maxY) * 0.5;
                if (overlap >= 0.20 * std::min(b.maxY - b.minY, std::max(4.0, s.h())) ||
                    std::abs(s.cy() - bandCy) <= lineTol) {
                    b.items.push_back(idx);
                    b.minY = std::min(b.minY, s.minY);
                    b.maxY = std::max(b.maxY, s.maxY);
                    placed = true;
                    break;
                }
            }
            if (!placed) {
                bands.push_back({s.minY, s.maxY, {idx}});
            }
        }

        for (auto& b: bands) {
            std::sort(b.items.begin(), b.items.end(), [&](size_t x, size_t y) {
                return job->snapshots[x].minX < job->snapshots[y].minX;
            });

            // Generous horizontal split gap so words like "on a   D = b² - 4ac" remain one sentence
            const double gapThreshold = std::clamp(std::max(medH * 3.0, 88.0), 80.0, 175.0);
            std::vector<std::vector<size_t>> subLines;
            double curMaxX = -1e9;

            for (size_t idx: b.items) {
                const auto& s = job->snapshots[idx];
                if (subLines.empty() || (s.minX - curMaxX) > gapThreshold) {
                    subLines.push_back({idx});
                    curMaxX = s.maxX;
                } else {
                    subLines.back().push_back(idx);
                    curMaxX = std::max(curMaxX, s.maxX);
                }
            }

            for (auto& sl: subLines) {
                LineBlock blk;
                blk.pageIdx = key.pageIdx;
                blk.layer = key.layer;
                blk.strokeIndices = std::move(sl);
                blk.minX = 1e9;
                blk.minY = 1e9;
                blk.maxX = -1e9;
                blk.maxY = -1e9;

                std::map<uint32_t, double> colorWeight;
                for (size_t idx: blk.strokeIndices) {
                    const auto& s = job->snapshots[idx];
                    blk.minX = std::min(blk.minX, s.minX);
                    blk.minY = std::min(blk.minY, s.minY);
                    blk.maxX = std::max(blk.maxX, s.maxX);
                    blk.maxY = std::max(blk.maxY, s.maxY);
                    colorWeight[s.color] += std::max(4.0, s.w() + s.h());
                }
                uint32_t domColor = 0x38bdf8U;
                double bestW = -1.0;
                for (const auto& [col, wt]: colorWeight) {
                    if (wt > bestW) {
                        bestW = wt;
                        domColor = col;
                    }
                }
                blk.color = resolveOutputColor(domColor, job->cfg, true);
                blk.alignedX = blk.minX;
                double blkH = std::max(14.0, blk.maxY - blk.minY);
                blk.fontSize = (job->cfg.fontSize > 1.0) ? job->cfg.fontSize : std::clamp(blkH * 0.56, 16.0, 32.0);
                lineBlocks.push_back(std::move(blk));
            }
        }
    }

    // 3. Harmonize font sizes across lines on each page so lines don't jump wildly in scale
    if (job->cfg.fontSize <= 1.0 && !lineBlocks.empty()) {
        std::map<size_t, std::vector<double>> sizesByPage;
        for (const auto& lb: lineBlocks) {
            sizesByPage[lb.pageIdx].push_back(lb.fontSize);
        }
        std::map<size_t, double> medianByPage;
        for (auto& [pg, vec]: sizesByPage) {
            std::sort(vec.begin(), vec.end());
            medianByPage[pg] = vec[vec.size() / 2];
        }
        for (auto& lb: lineBlocks) {
            double med = medianByPage[lb.pageIdx];
            lb.fontSize = std::clamp(lb.fontSize, med * 0.88, med * 1.12);
        }
    }

    // 4. Recognize text cleanly: AI Vision first (when enabled), with graceful local Windows Ink fallback
    bool usedAi = false;
    std::string aiNotice;
    const bool wantsAi = (job->cfg.engineMode == "gemini" || job->cfg.engineMode == "ollama" ||
                          job->cfg.engineMode == "openai");

    if (wantsAi && !lineBlocks.empty()) {
        std::map<size_t, std::vector<size_t>> blocksPerPage;
        for (size_t i = 0; i < lineBlocks.size(); ++i) {
            blocksPerPage[lineBlocks[i].pageIdx].push_back(i);
        }
        for (const auto& [pg, bIdxList]: blocksPerPage) {
            std::string aiErr;
            if (callVisionAiForBatch(job->cfg, lineBlocks, job->snapshots, bIdxList, aiErr)) {
                usedAi = true;
            } else if (aiNotice.empty() && !aiErr.empty()) {
                aiNotice = aiErr;
            }
        }
    }

    // Fallback or supplement any empty blocks with local Windows Ink + ISpellChecker
    bool initedLocal = false;
    for (auto& blk: lineBlocks) {
        if (!blk.recognizedText.empty()) {
            continue;
        }
#ifdef _WIN32
        if (!initedLocal) {
            initedLocal = true;
            inkEngine.init(job->cfg.language);
            if (job->cfg.fixSpelling) {
                spellEngine.init(job->cfg.language);
            }
        }
        std::vector<const StrokeSnapshot*> ptrs;
        ptrs.reserve(blk.strokeIndices.size());
        for (size_t idx: blk.strokeIndices) {
            ptrs.push_back(&job->snapshots[idx]);
        }
        std::string txt = inkEngine.recognizeLine(ptrs, blk.minX, blk.minY);
        if (!txt.empty() && job->cfg.fixSpelling) {
            size_t fixes = 0;
            txt = spellEngine.fixSpelling(txt, fixes);
            blk.spellFixes = fixes;
        }
        blk.recognizedText = std::move(txt);
#endif
    }

    // Filter out empty blocks
    lineBlocks.erase(std::remove_if(lineBlocks.begin(), lineBlocks.end(),
                                    [](const LineBlock& b) { return b.recognizedText.empty(); }),
                     lineBlocks.end());

    // 5. Column left-margin alignment when alignLines is enabled
    if (job->cfg.alignLines && lineBlocks.size() >= 2) {
        std::vector<bool> visited(lineBlocks.size(), false);
        for (size_t i = 0; i < lineBlocks.size(); ++i) {
            if (visited[i]) {
                continue;
            }
            std::vector<size_t> group = {i};
            visited[i] = true;
            for (size_t j = i + 1; j < lineBlocks.size(); ++j) {
                if (!visited[j] && lineBlocks[j].pageIdx == lineBlocks[i].pageIdx &&
                    std::abs(lineBlocks[j].minX - lineBlocks[i].minX) <= 18.0) {
                    visited[j] = true;
                    group.push_back(j);
                }
            }
            if (group.size() >= 2) {
                double anchorX = lineBlocks[group[0]].minX;
                for (size_t gi: group) {
                    anchorX = std::min(anchorX, lineBlocks[gi].minX);
                }
                for (size_t gi: group) {
                    lineBlocks[gi].alignedX = anchorX;
                }
            }
        }
    }

#ifdef _WIN32
    CoUninitialize();
#endif

    auto* payload = new IdleApplyPayload();
    payload->control = job->control;
    payload->scope = job->scope;
    payload->cfg = job->cfg;
    payload->snapshots = std::move(job->snapshots);
    payload->shapeReplacements = std::move(shapeReps);
    payload->textLines = std::move(lineBlocks);
    payload->usedAiVision = usedAi;
    payload->aiNotice = std::move(aiNotice);
    payload->callback = std::move(job->callback);

    g_idle_add(+[](gpointer data) -> gboolean {
        std::unique_ptr<IdleApplyPayload> p(static_cast<IdleApplyPayload*>(data));
        SmartInkResult res;
        res.usedAiVision = p ? p->usedAiVision : false;
        if (!p || !p->control || !p->control->getDocument()) {
            res.errorMessage = "Document indisponible.";
            if (p && p->callback) {
                p->callback(std::move(res));
            }
            return G_SOURCE_REMOVE;
        }

        Document* doc = p->control->getDocument();
        auto groupUndo = std::make_unique<GroupUndoAction>();
        std::unordered_set<size_t> touchedPages;
        std::unordered_set<const Element*> alreadyRemoved;

        if (p->scope == SmartInkScope::Selection) {
            p->control->clearSelection();
        }

        auto findPageIdx = [&](PageRef& outPage, size_t idx) -> bool {
            if (idx >= doc->getPageCount()) {
                return false;
            }
            outPage = doc->getPage(idx);
            return static_cast<bool>(outPage);
        };

        auto containsElement = [](Layer* l, const Element* target) -> bool {
            if (!l || !target) {
                return false;
            }
            for (const Element* e: l->getElementsView()) {
                if (e == target) {
                    return true;
                }
            }
            return false;
        };

        std::map<size_t, std::unique_ptr<DeleteUndoAction>> delByPage;
        std::map<std::pair<size_t, Layer*>, std::vector<const Element*>> insByBucket;

        auto ensureDelUndo = [&](size_t pageIdx, const PageRef& page) -> DeleteUndoAction* {
            auto it = delByPage.find(pageIdx);
            if (it == delByPage.end()) {
                auto u = std::make_unique<DeleteUndoAction>(page, false);
                auto* raw = u.get();
                delByPage[pageIdx] = std::move(u);
                return raw;
            }
            return it->second.get();
        };

        for (const auto& sr: p->shapeReplacements) {
            PageRef page;
            if (!findPageIdx(page, sr.pageIdx) || !sr.layer || !containsElement(sr.layer, sr.origPtr) ||
                alreadyRemoved.count(sr.origPtr)) {
                continue;
            }
            {
                std::lock_guard lock(*doc);
                auto removed = sr.layer->removeElement(sr.origPtr);
                alreadyRemoved.insert(sr.origPtr);
                ensureDelUndo(sr.pageIdx, page)->addElement(sr.layer, std::move(removed.e), removed.pos);

                auto st = std::make_unique<Stroke>();
                for (const Point& pt: sr.newPoints) {
                    st->addPoint(pt);
                }
                st->setColor(Color(sr.color | 0xFF000000U));
                st->setWidth(sr.width);
                st->setToolType(sr.tool);
                if (!sr.dashes.empty()) {
                    LineStyle ls;
                    auto copyD = sr.dashes;
                    ls.setDashes(std::move(copyD));
                    st->setLineStyle(ls);
                }
                insByBucket[{sr.pageIdx, sr.layer}].push_back(st.get());
                sr.layer->addElement(std::move(st));
            }
            touchedPages.insert(sr.pageIdx);
            res.shapesBeautified++;
        }

        for (const auto& lb: p->textLines) {
            PageRef page;
            if (!findPageIdx(page, lb.pageIdx) || !lb.layer) {
                continue;
            }
            std::vector<const Stroke*> toRemove;
            for (size_t idx: lb.strokeIndices) {
                if (idx < p->snapshots.size()) {
                    const Stroke* sp = p->snapshots[idx].ptr;
                    if (!alreadyRemoved.count(sp) && containsElement(lb.layer, sp)) {
                        toRemove.push_back(sp);
                    }
                }
            }
            if (toRemove.empty()) {
                continue;
            }
            {
                std::lock_guard lock(*doc);
                for (const Stroke* sp: toRemove) {
                    auto removed = lb.layer->removeElement(sp);
                    alreadyRemoved.insert(sp);
                    ensureDelUndo(lb.pageIdx, page)->addElement(lb.layer, std::move(removed.e), removed.pos);
                }
                auto txt = std::make_unique<Text>();
                txt->setText(lb.recognizedText);
                txt->setFont(XojFont(p->cfg.fontName, lb.fontSize));
                txt->setColor(Color(lb.color | 0xFF000000U));
                txt->move(lb.alignedX, lb.minY);
                insByBucket[{lb.pageIdx, lb.layer}].push_back(txt.get());
                lb.layer->addElement(std::move(txt));
            }
            touchedPages.insert(lb.pageIdx);
            res.textLinesConverted++;
            res.spellingFixes += lb.spellFixes;
        }

        for (auto& [pageIdx, delUndo]: delByPage) {
            groupUndo->addAction(std::move(delUndo));
        }
        for (auto& [bucket, elems]: insByBucket) {
            PageRef page;
            if (findPageIdx(page, bucket.first) && !elems.empty()) {
                groupUndo->addAction(std::make_unique<InsertsUndoAction>(page, bucket.second, elems));
            }
        }
        if (!touchedPages.empty()) {
            if (UndoRedoHandler* undo = p->control->getUndoRedoHandler()) {
                undo->addUndoAction(std::move(groupUndo));
            }
            for (size_t pi: touchedPages) {
                if (pi < doc->getPageCount()) {
                    if (PageRef page = doc->getPage(pi)) {
                        page->firePageChanged();
                    }
                }
            }
        }

        res.ok = true;
        res.pagesProcessed = touchedPages.size();
        std::ostringstream oss;
        oss << (res.usedAiVision ? "IA Vision : " : "Hors-ligne : ") << res.textLinesConverted << " ligne(s), "
            << res.shapesBeautified << " forme(s)";
        if (res.spellingFixes > 0) {
            oss << ", " << res.spellingFixes << " correction(s)";
        }
        if (!res.usedAiVision && !p->aiNotice.empty()) {
            oss << "  •  " << p->aiNotice;
        }
        res.summaryMessage = oss.str();

        if (p->callback) {
            p->callback(std::move(res));
        }
        return G_SOURCE_REMOVE;
    }, payload);
}

}  // namespace

fs::path SmartInkService::getConfigFilePath() {
    return Util::getConfigSubfolder("plugins") / "plume-intelligente.ini";
}

SmartInkConfig SmartInkService::loadConfig() {
    SmartInkConfig cfg;
    fs::path p = getConfigFilePath();
    if (!fs::exists(p)) {
        return cfg;
    }
    auto u8 = p.u8string();
    std::string pStr(reinterpret_cast<const char*>(u8.data()), u8.size());
    GKeyFile* kf = g_key_file_new();
    if (g_key_file_load_from_file(kf, pStr.c_str(), G_KEY_FILE_NONE, nullptr)) {
        auto getStr = [&](const char* key, const std::string& def) -> std::string {
            gchar* v = g_key_file_get_string(kf, "PlumeIntelligente", key, nullptr);
            std::string out = v ? v : def;
            g_free(v);
            return out;
        };
        cfg.fontName = getStr("fontName", cfg.fontName);
        if (g_key_file_has_key(kf, "PlumeIntelligente", "fontSize", nullptr)) {
            cfg.fontSize = g_key_file_get_double(kf, "PlumeIntelligente", "fontSize", nullptr);
        }
        cfg.language = getStr("language", cfg.language);
        cfg.colorMode = getStr("colorMode", cfg.colorMode);
        if (g_key_file_has_key(kf, "PlumeIntelligente", "fixedColor", nullptr)) {
            cfg.fixedColor =
                    static_cast<uint32_t>(g_key_file_get_uint64(kf, "PlumeIntelligente", "fixedColor", nullptr));
        }
        if (g_key_file_has_key(kf, "PlumeIntelligente", "fixSpelling", nullptr)) {
            cfg.fixSpelling = g_key_file_get_boolean(kf, "PlumeIntelligente", "fixSpelling", nullptr) != FALSE;
        }
        if (g_key_file_has_key(kf, "PlumeIntelligente", "beautifyShapes", nullptr)) {
            cfg.beautifyShapes = g_key_file_get_boolean(kf, "PlumeIntelligente", "beautifyShapes", nullptr) != FALSE;
        }
        if (g_key_file_has_key(kf, "PlumeIntelligente", "alignLines", nullptr)) {
            cfg.alignLines = g_key_file_get_boolean(kf, "PlumeIntelligente", "alignLines", nullptr) != FALSE;
        }
        cfg.engineMode = getStr("engineMode", cfg.engineMode);
        cfg.apiKey = getStr("apiKey", cfg.apiKey);
        cfg.apiEndpoint = getStr("apiEndpoint", cfg.apiEndpoint);
        cfg.modelName = getStr("modelName", cfg.modelName);
    }
    g_key_file_free(kf);
    return cfg;
}

bool SmartInkService::saveConfig(const SmartInkConfig& cfg) {
    fs::path p = getConfigFilePath();
    std::error_code ec;
    fs::create_directories(p.parent_path(), ec);

    GKeyFile* kf = g_key_file_new();
    g_key_file_set_string(kf, "PlumeIntelligente", "fontName", cfg.fontName.c_str());
    g_key_file_set_double(kf, "PlumeIntelligente", "fontSize", cfg.fontSize);
    g_key_file_set_string(kf, "PlumeIntelligente", "language", cfg.language.c_str());
    g_key_file_set_string(kf, "PlumeIntelligente", "colorMode", cfg.colorMode.c_str());
    g_key_file_set_uint64(kf, "PlumeIntelligente", "fixedColor", cfg.fixedColor);
    g_key_file_set_boolean(kf, "PlumeIntelligente", "fixSpelling", cfg.fixSpelling ? TRUE : FALSE);
    g_key_file_set_boolean(kf, "PlumeIntelligente", "beautifyShapes", cfg.beautifyShapes ? TRUE : FALSE);
    g_key_file_set_boolean(kf, "PlumeIntelligente", "alignLines", cfg.alignLines ? TRUE : FALSE);
    g_key_file_set_string(kf, "PlumeIntelligente", "engineMode", cfg.engineMode.c_str());
    g_key_file_set_string(kf, "PlumeIntelligente", "apiKey", cfg.apiKey.c_str());
    g_key_file_set_string(kf, "PlumeIntelligente", "apiEndpoint", cfg.apiEndpoint.c_str());
    g_key_file_set_string(kf, "PlumeIntelligente", "modelName", cfg.modelName.c_str());

    auto u8 = p.u8string();
    std::string pStr(reinterpret_cast<const char*>(u8.data()), u8.size());
    gboolean ok = g_key_file_save_to_file(kf, pStr.c_str(), nullptr);
    g_key_file_free(kf);
    return ok != FALSE;
}

size_t SmartInkService::registerFontDirectory(const fs::path& dir) {
    std::error_code ec;
    if (!fs::exists(dir, ec) || !fs::is_directory(dir, ec)) {
        return 0;
    }

    size_t loaded = 0;
    auto dirU8 = dir.u8string();
    std::string dirStr(reinterpret_cast<const char*>(dirU8.data()), dirU8.size());
    FcConfigAppFontAddDir(nullptr, reinterpret_cast<const FcChar8*>(dirStr.c_str()));

#ifdef _WIN32
    for (const auto& entry: fs::directory_iterator(dir, ec)) {
        if (!entry.is_regular_file(ec)) {
            continue;
        }
        auto extU8 = entry.path().extension().u8string();
        std::string ext(reinterpret_cast<const char*>(extU8.data()), extU8.size());
        std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
        if (ext == ".ttf" || ext == ".otf") {
            std::wstring wp = entry.path().wstring();
            int res = AddFontResourceExW(wp.c_str(), FR_PRIVATE, nullptr);
            if (res > 0) {
                loaded++;
            }
        }
    }
#endif
    return loaded;
}

std::vector<std::string> SmartInkService::getRecommendedHandwritingFonts() {
    return {"Caveat", "Patrick Hand", "Kalam", "Indie Flower"};
}

void SmartInkService::beautifyAsync(Control* control, SmartInkScope scope, const SmartInkConfig& cfg,
                                    std::function<void(SmartInkResult)> callback) {
    if (!control || !control->getDocument()) {
        if (callback) {
            SmartInkResult res;
            res.errorMessage = "Aucun document ouvert.";
            callback(std::move(res));
        }
        return;
    }

    Document* doc = control->getDocument();
    std::vector<StrokeSnapshot> snapshots;

    auto collectStroke = [&](const Stroke* s, size_t pageIdx, Layer* layer) {
        if (!s || s->getPointVector().empty()) {
            return;
        }
        StrokeSnapshot snap;
        snap.ptr = s;
        snap.pageIdx = pageIdx;
        snap.layer = layer;
        snap.points = s->getPointVector();
        snap.color = static_cast<uint32_t>(s->getColor());
        snap.width = s->getWidth();
        snap.tool = s->getToolType();
        if (s->getLineStyle().hasDashes()) {
            snap.dashes = s->getLineStyle().getDashes();
        }
        snap.minX = 1e9;
        snap.minY = 1e9;
        snap.maxX = -1e9;
        snap.maxY = -1e9;
        for (const Point& pt: snap.points) {
            snap.minX = std::min(snap.minX, pt.x);
            snap.minY = std::min(snap.minY, pt.y);
            snap.maxX = std::max(snap.maxX, pt.x);
            snap.maxY = std::max(snap.maxY, pt.y);
        }
        snapshots.push_back(std::move(snap));
    };

    if (scope == SmartInkScope::Selection) {
        XournalView* xv = control->getWindow() ? control->getWindow()->getXournal() : nullptr;
        EditSelection* sel = xv ? xv->getSelection() : nullptr;
        if (!sel) {
            if (callback) {
                SmartInkResult res;
                res.errorMessage = "Sélectionnez d'abord une phrase ou un schéma sur le tableau.";
                callback(std::move(res));
            }
            return;
        }
        PageRef sp = sel->getSourcePage();
        Layer* sl = sel->getSourceLayer();
        size_t pageIdx = doc->indexOf(sp);
        if (pageIdx == npos) {
            pageIdx = control->getCurrentPageNo();
        }
        for (const Element* e: sel->getElementsView()) {
            if (e && e->getType() == ELEMENT_STROKE) {
                collectStroke(dynamic_cast<const Stroke*>(e), pageIdx, sl);
            }
        }
    } else if (scope == SmartInkScope::CurrentPage) {
        size_t pIdx = control->getCurrentPageNo();
        if (pIdx < doc->getPageCount()) {
            PageRef page = doc->getPage(pIdx);
            for (Layer* l: page->getLayers()) {
                for (const Element* e: l->getElementsView()) {
                    if (e && e->getType() == ELEMENT_STROKE) {
                        collectStroke(dynamic_cast<const Stroke*>(e), pIdx, l);
                    }
                }
            }
        }
    } else {
        for (size_t pIdx = 0; pIdx < doc->getPageCount(); ++pIdx) {
            PageRef page = doc->getPage(pIdx);
            for (Layer* l: page->getLayers()) {
                for (const Element* e: l->getElementsView()) {
                    if (e && e->getType() == ELEMENT_STROKE) {
                        collectStroke(dynamic_cast<const Stroke*>(e), pIdx, l);
                    }
                }
            }
        }
    }

    if (snapshots.empty()) {
        if (callback) {
            SmartInkResult res;
            res.errorMessage = "Aucun tracé manuscrit à convertir.";
            callback(std::move(res));
        }
        return;
    }

    auto* job = new WorkerJob();
    job->control = control;
    job->scope = scope;
    job->cfg = cfg;
    job->snapshots = std::move(snapshots);
    job->callback = std::move(callback);

    std::thread([job]() { processWorker(job); }).detach();
}

}  // namespace sersif::service
