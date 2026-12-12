#include "WebView2Bridge.h"

#ifdef _WIN32

#include <windows.h>
#include <windowsx.h>
#include <dcomp.h>
#include <objbase.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstring>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "util/JsonValue.h"

namespace srb::webview {

namespace {

constexpr const wchar_t* kOverlayWndClass = L"SersifBoard3DOverlayWnd";
constexpr const wchar_t* kWebView2ClientGuid = L"{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}";

constexpr GUID kIidIDCompositionDevice = {
        0xc37ea93a, 0xe7aa, 0x450d, {0xb1, 0x6f, 0x97, 0x46, 0xcb, 0x04, 0x07, 0xf3}};

using PFN_DCompositionCreateDevice = HRESULT(WINAPI*)(IUnknown* dxgiDevice, REFIID iid, void** dcompositionDevice);
using PFN_CreateCoreWebView2EnvironmentWithOptions =
        HRESULT(STDMETHODCALLTYPE*)(PCWSTR browserExecutableFolder, PCWSTR userDataFolder,
                                    wv2::ICoreWebView2EnvironmentOptions* environmentOptions,
                                    wv2::ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler* environmentCreatedHandler);
using PFN_CreateWebViewEnvironmentWithOptionsInternal =
        HRESULT(STDMETHODCALLTYPE*)(BOOL checkVersion, int runtimeType, PCWSTR userDataFolder,
                                    wv2::ICoreWebView2EnvironmentOptions* environmentOptions,
                                    wv2::ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler* environmentCreatedHandler);

std::wstring utf8ToWide(std::string_view s) {
    if (s.empty()) {
        return {};
    }
    const int len = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (len <= 0) {
        return {};
    }
    std::wstring out(static_cast<size_t>(len), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), len);
    return out;
}

std::string wideToUtf8(std::wstring_view ws) {
    if (ws.empty()) {
        return {};
    }
    const int len = WideCharToMultiByte(CP_UTF8, 0, ws.data(), static_cast<int>(ws.size()), nullptr, 0, nullptr, nullptr);
    if (len <= 0) {
        return {};
    }
    std::string out(static_cast<size_t>(len), '\0');
    WideCharToMultiByte(CP_UTF8, 0, ws.data(), static_cast<int>(ws.size()), out.data(), len, nullptr, nullptr);
    return out;
}

LPWSTR coTaskDupW(std::wstring_view ws) {
    const size_t bytes = (ws.size() + 1) * sizeof(wchar_t);
    auto* buf = static_cast<LPWSTR>(CoTaskMemAlloc(bytes));
    if (!buf) {
        return nullptr;
    }
    if (!ws.empty()) {
        std::memcpy(buf, ws.data(), ws.size() * sizeof(wchar_t));
    }
    buf[ws.size()] = L'\0';
    return buf;
}

bool startsWithAsciiI(std::string_view str, std::string_view prefix) noexcept {
    if (str.size() < prefix.size()) {
        return false;
    }
    for (size_t i = 0; i < prefix.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(str[i])) != std::tolower(static_cast<unsigned char>(prefix[i]))) {
            return false;
        }
    }
    return true;
}

// Lightweight COM IStream over an in-memory std::string buffer
class MemoryIStream final : public IStream {
public:
    explicit MemoryIStream(std::string bytes): data(std::move(bytes)) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppvObject) override {
        if (!ppvObject) {
            return E_POINTER;
        }
        if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, IID_ISequentialStream) || IsEqualIID(riid, IID_IStream)) {
            *ppvObject = static_cast<IStream*>(this);
            AddRef();
            return S_OK;
        }
        *ppvObject = nullptr;
        return E_NOINTERFACE;
    }

    ULONG STDMETHODCALLTYPE AddRef() override { return static_cast<ULONG>(++refCount); }
    ULONG STDMETHODCALLTYPE Release() override {
        const long c = --refCount;
        if (c == 0) {
            delete this;
        }
        return static_cast<ULONG>(c);
    }

    HRESULT STDMETHODCALLTYPE Read(void* pv, ULONG cb, ULONG* pcbRead) override {
        if (!pv) {
            return STG_E_INVALIDPOINTER;
        }
        const size_t avail = (pos < data.size()) ? (data.size() - pos) : 0;
        const ULONG toCopy = static_cast<ULONG>(std::min<size_t>(avail, cb));
        if (toCopy > 0) {
            std::memcpy(pv, data.data() + pos, toCopy);
            pos += toCopy;
        }
        if (pcbRead) {
            *pcbRead = toCopy;
        }
        return (toCopy < cb) ? S_FALSE : S_OK;
    }

    HRESULT STDMETHODCALLTYPE Write(const void*, ULONG, ULONG*) override { return STG_E_ACCESSDENIED; }

    HRESULT STDMETHODCALLTYPE Seek(LARGE_INTEGER dlibMove, DWORD dwOrigin, ULARGE_INTEGER* plibNewPosition) override {
        int64_t next = 0;
        if (dwOrigin == STREAM_SEEK_SET) {
            next = dlibMove.QuadPart;
        } else if (dwOrigin == STREAM_SEEK_CUR) {
            next = static_cast<int64_t>(pos) + dlibMove.QuadPart;
        } else if (dwOrigin == STREAM_SEEK_END) {
            next = static_cast<int64_t>(data.size()) + dlibMove.QuadPart;
        } else {
            return STG_E_INVALIDFUNCTION;
        }
        if (next < 0) {
            return STG_E_INVALIDFUNCTION;
        }
        pos = static_cast<size_t>(next);
        if (plibNewPosition) {
            plibNewPosition->QuadPart = pos;
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE SetSize(ULARGE_INTEGER) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE CopyTo(IStream*, ULARGE_INTEGER, ULARGE_INTEGER*, ULARGE_INTEGER*) override {
        return E_NOTIMPL;
    }
    HRESULT STDMETHODCALLTYPE Commit(DWORD) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE Revert() override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE LockRegion(ULARGE_INTEGER, ULARGE_INTEGER, DWORD) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE UnlockRegion(ULARGE_INTEGER, ULARGE_INTEGER, DWORD) override { return E_NOTIMPL; }

    HRESULT STDMETHODCALLTYPE Stat(STATSTG* pstatstg, DWORD grfStatFlag) override {
        if (!pstatstg) {
            return STG_E_INVALIDPOINTER;
        }
        std::memset(pstatstg, 0, sizeof(STATSTG));
        pstatstg->type = STGTY_STREAM;
        pstatstg->cbSize.QuadPart = data.size();
        if ((grfStatFlag & STATFLAG_NONAME) == 0) {
            pstatstg->pwcsName = coTaskDupW(L"sersif-ext-asset");
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE Clone(IStream** ppstm) override {
        if (!ppstm) {
            return E_POINTER;
        }
        auto* cloned = new MemoryIStream(data);
        cloned->pos = pos;
        *ppstm = cloned;
        return S_OK;
    }

private:
    ~MemoryIStream() = default;
    std::atomic<long> refCount{1};
    std::string data;
    size_t pos = 0;
};

// Pure-C COM implementation of ICoreWebView2CustomSchemeRegistration
struct CustomSchemeRegObject {
    const wv2::ICoreWebView2CustomSchemeRegistrationVtbl* lpVtbl;
    std::atomic<long> refCount{1};
    std::wstring schemeName = L"sersif-ext";
    BOOL treatAsSecure = TRUE;
    BOOL hasAuthority = TRUE;
    std::vector<std::wstring> allowedOrigins = {L"*"};

    static CustomSchemeRegObject* fromCom(wv2::ICoreWebView2CustomSchemeRegistration* p) {
        return reinterpret_cast<CustomSchemeRegObject*>(p);
    }

    static HRESULT STDMETHODCALLTYPE QI(wv2::ICoreWebView2CustomSchemeRegistration* This, REFIID riid, void** ppv) {
        if (!ppv) return E_POINTER;
        if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, wv2::IID_ICoreWebView2CustomSchemeRegistration_val)) {
            *ppv = This;
            AddRefFn(This);
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    static ULONG STDMETHODCALLTYPE AddRefFn(wv2::ICoreWebView2CustomSchemeRegistration* This) {
        return static_cast<ULONG>(++fromCom(This)->refCount);
    }
    static ULONG STDMETHODCALLTYPE ReleaseFn(wv2::ICoreWebView2CustomSchemeRegistration* This) {
        auto* self = fromCom(This);
        const long c = --self->refCount;
        if (c == 0) delete self;
        return static_cast<ULONG>(c);
    }
    static HRESULT STDMETHODCALLTYPE GetSchemeName(wv2::ICoreWebView2CustomSchemeRegistration* This, LPWSTR* out) {
        if (!out) return E_POINTER;
        *out = coTaskDupW(fromCom(This)->schemeName);
        return *out ? S_OK : E_OUTOFMEMORY;
    }
    static HRESULT STDMETHODCALLTYPE GetTreatAsSecure(wv2::ICoreWebView2CustomSchemeRegistration* This, BOOL* out) {
        if (!out) return E_POINTER;
        *out = fromCom(This)->treatAsSecure;
        return S_OK;
    }
    static HRESULT STDMETHODCALLTYPE PutTreatAsSecure(wv2::ICoreWebView2CustomSchemeRegistration* This, BOOL v) {
        fromCom(This)->treatAsSecure = v;
        return S_OK;
    }
    static HRESULT STDMETHODCALLTYPE GetAllowedOrigins(wv2::ICoreWebView2CustomSchemeRegistration* This, UINT32* count,
                                                       LPWSTR** origins) {
        if (!count || !origins) return E_POINTER;
        auto* self = fromCom(This);
        const UINT32 n = static_cast<UINT32>(self->allowedOrigins.size());
        *count = 0;
        *origins = nullptr;
        if (n == 0) return S_OK;
        auto* arr = static_cast<LPWSTR*>(CoTaskMemAlloc(sizeof(LPWSTR) * n));
        if (!arr) return E_OUTOFMEMORY;
        for (UINT32 i = 0; i < n; ++i) {
            arr[i] = coTaskDupW(self->allowedOrigins[i]);
            if (!arr[i]) {
                for (UINT32 j = 0; j < i; ++j) CoTaskMemFree(arr[j]);
                CoTaskMemFree(arr);
                return E_OUTOFMEMORY;
            }
        }
        *count = n;
        *origins = arr;
        return S_OK;
    }
    static HRESULT STDMETHODCALLTYPE SetAllowedOrigins(wv2::ICoreWebView2CustomSchemeRegistration* This, UINT32 count,
                                                       LPCWSTR* origins) {
        auto* self = fromCom(This);
        self->allowedOrigins.clear();
        for (UINT32 i = 0; i < count; ++i) {
            if (origins && origins[i]) self->allowedOrigins.emplace_back(origins[i]);
        }
        return S_OK;
    }
    static HRESULT STDMETHODCALLTYPE GetHasAuthority(wv2::ICoreWebView2CustomSchemeRegistration* This, BOOL* out) {
        if (!out) return E_POINTER;
        *out = fromCom(This)->hasAuthority;
        return S_OK;
    }
    static HRESULT STDMETHODCALLTYPE PutHasAuthority(wv2::ICoreWebView2CustomSchemeRegistration* This, BOOL v) {
        fromCom(This)->hasAuthority = v;
        return S_OK;
    }

    static const wv2::ICoreWebView2CustomSchemeRegistrationVtbl kVtbl;
    CustomSchemeRegObject(): lpVtbl(&kVtbl) {}
};

const wv2::ICoreWebView2CustomSchemeRegistrationVtbl CustomSchemeRegObject::kVtbl = {
        &CustomSchemeRegObject::QI,
        &CustomSchemeRegObject::AddRefFn,
        &CustomSchemeRegObject::ReleaseFn,
        &CustomSchemeRegObject::GetSchemeName,
        &CustomSchemeRegObject::GetTreatAsSecure,
        &CustomSchemeRegObject::PutTreatAsSecure,
        &CustomSchemeRegObject::GetAllowedOrigins,
        &CustomSchemeRegObject::SetAllowedOrigins,
        &CustomSchemeRegObject::GetHasAuthority,
        &CustomSchemeRegObject::PutHasAuthority,
};

// Pure-C COM implementation of ICoreWebView2EnvironmentOptions + ICoreWebView2EnvironmentOptions4
struct EnvOptionsObject {
    struct BaseProxy {
        const wv2::ICoreWebView2EnvironmentOptionsVtbl* lpVtbl;
        EnvOptionsObject* owner;
    } baseProxy;
    struct Opt4Proxy {
        const wv2::ICoreWebView2EnvironmentOptions4Vtbl* lpVtbl;
        EnvOptionsObject* owner;
    } opt4Proxy;

    std::atomic<long> refCount{1};
    std::wstring additionalArgs = L"--autoplay-policy=no-user-gesture-required";
    std::wstring language;
    std::wstring targetVersion = L"110.0.1587.40";
    BOOL allowSso = FALSE;
    CustomSchemeRegObject* customScheme = nullptr;

    EnvOptionsObject() {
        baseProxy.lpVtbl = &kBaseVtbl;
        baseProxy.owner = this;
        opt4Proxy.lpVtbl = &kOpt4Vtbl;
        opt4Proxy.owner = this;
        customScheme = new CustomSchemeRegObject();
    }
    ~EnvOptionsObject() {
        if (customScheme) {
            reinterpret_cast<wv2::ICoreWebView2CustomSchemeRegistration*>(customScheme)
                    ->lpVtbl->Release(reinterpret_cast<wv2::ICoreWebView2CustomSchemeRegistration*>(customScheme));
            customScheme = nullptr;
        }
    }

    HRESULT queryInterfaceImpl(REFIID riid, void** ppv) {
        if (!ppv) return E_POINTER;
        if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, wv2::IID_ICoreWebView2EnvironmentOptions_val)) {
            *ppv = &baseProxy;
            ++refCount;
            return S_OK;
        }
        if (IsEqualIID(riid, wv2::IID_ICoreWebView2EnvironmentOptions4_val)) {
            *ppv = &opt4Proxy;
            ++refCount;
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }

    ULONG addRefImpl() { return static_cast<ULONG>(++refCount); }
    ULONG releaseImpl() {
        const long c = --refCount;
        if (c == 0) delete this;
        return static_cast<ULONG>(c);
    }

    static EnvOptionsObject* ownerFromBase(wv2::ICoreWebView2EnvironmentOptions* p) {
        return reinterpret_cast<BaseProxy*>(p)->owner;
    }
    static EnvOptionsObject* ownerFromOpt4(wv2::ICoreWebView2EnvironmentOptions4* p) {
        return reinterpret_cast<Opt4Proxy*>(p)->owner;
    }

    static HRESULT STDMETHODCALLTYPE BaseQI(wv2::ICoreWebView2EnvironmentOptions* This, REFIID r, void** ppv) {
        return ownerFromBase(This)->queryInterfaceImpl(r, ppv);
    }
    static ULONG STDMETHODCALLTYPE BaseAddRef(wv2::ICoreWebView2EnvironmentOptions* This) {
        return ownerFromBase(This)->addRefImpl();
    }
    static ULONG STDMETHODCALLTYPE BaseRelease(wv2::ICoreWebView2EnvironmentOptions* This) {
        return ownerFromBase(This)->releaseImpl();
    }
    static HRESULT STDMETHODCALLTYPE GetAddArgs(wv2::ICoreWebView2EnvironmentOptions* This, LPWSTR* out) {
        if (!out) return E_POINTER;
        const auto& s = ownerFromBase(This)->additionalArgs;
        *out = s.empty() ? nullptr : coTaskDupW(s);
        return S_OK;
    }
    static HRESULT STDMETHODCALLTYPE PutAddArgs(wv2::ICoreWebView2EnvironmentOptions* This, LPCWSTR v) {
        ownerFromBase(This)->additionalArgs = v ? v : L"";
        return S_OK;
    }
    static HRESULT STDMETHODCALLTYPE GetLang(wv2::ICoreWebView2EnvironmentOptions* This, LPWSTR* out) {
        if (!out) return E_POINTER;
        const auto& s = ownerFromBase(This)->language;
        *out = s.empty() ? nullptr : coTaskDupW(s);
        return S_OK;
    }
    static HRESULT STDMETHODCALLTYPE PutLang(wv2::ICoreWebView2EnvironmentOptions* This, LPCWSTR v) {
        ownerFromBase(This)->language = v ? v : L"";
        return S_OK;
    }
    static HRESULT STDMETHODCALLTYPE GetTargetVer(wv2::ICoreWebView2EnvironmentOptions* This, LPWSTR* out) {
        if (!out) return E_POINTER;
        const auto& s = ownerFromBase(This)->targetVersion;
        *out = coTaskDupW(s.empty() ? std::wstring_view(L"110.0.1587.40") : std::wstring_view(s));
        return *out ? S_OK : E_OUTOFMEMORY;
    }
    static HRESULT STDMETHODCALLTYPE PutTargetVer(wv2::ICoreWebView2EnvironmentOptions* This, LPCWSTR v) {
        ownerFromBase(This)->targetVersion = v ? v : L"";
        return S_OK;
    }
    static HRESULT STDMETHODCALLTYPE GetSso(wv2::ICoreWebView2EnvironmentOptions* This, BOOL* out) {
        if (!out) return E_POINTER;
        *out = ownerFromBase(This)->allowSso;
        return S_OK;
    }
    static HRESULT STDMETHODCALLTYPE PutSso(wv2::ICoreWebView2EnvironmentOptions* This, BOOL v) {
        ownerFromBase(This)->allowSso = v;
        return S_OK;
    }

    static HRESULT STDMETHODCALLTYPE Opt4QI(wv2::ICoreWebView2EnvironmentOptions4* This, REFIID r, void** ppv) {
        return ownerFromOpt4(This)->queryInterfaceImpl(r, ppv);
    }
    static ULONG STDMETHODCALLTYPE Opt4AddRef(wv2::ICoreWebView2EnvironmentOptions4* This) {
        return ownerFromOpt4(This)->addRefImpl();
    }
    static ULONG STDMETHODCALLTYPE Opt4Release(wv2::ICoreWebView2EnvironmentOptions4* This) {
        return ownerFromOpt4(This)->releaseImpl();
    }
    static HRESULT STDMETHODCALLTYPE GetCustomSchemes(wv2::ICoreWebView2EnvironmentOptions4* This, UINT32* count,
                                                      wv2::ICoreWebView2CustomSchemeRegistration*** regs) {
        if (!count || !regs) return E_POINTER;
        auto* self = ownerFromOpt4(This);
        if (!self->customScheme) {
            *count = 0;
            *regs = nullptr;
            return S_OK;
        }
        auto* arr = static_cast<wv2::ICoreWebView2CustomSchemeRegistration**>(
                CoTaskMemAlloc(sizeof(wv2::ICoreWebView2CustomSchemeRegistration*)));
        if (!arr) return E_OUTOFMEMORY;
        auto* regPtr = reinterpret_cast<wv2::ICoreWebView2CustomSchemeRegistration*>(self->customScheme);
        regPtr->lpVtbl->AddRef(regPtr);
        arr[0] = regPtr;
        *count = 1;
        *regs = arr;
        return S_OK;
    }
    static HRESULT STDMETHODCALLTYPE SetCustomSchemes(wv2::ICoreWebView2EnvironmentOptions4*, UINT32,
                                                      wv2::ICoreWebView2CustomSchemeRegistration**) {
        return S_OK;
    }

    static const wv2::ICoreWebView2EnvironmentOptionsVtbl kBaseVtbl;
    static const wv2::ICoreWebView2EnvironmentOptions4Vtbl kOpt4Vtbl;
};

const wv2::ICoreWebView2EnvironmentOptionsVtbl EnvOptionsObject::kBaseVtbl = {
        &EnvOptionsObject::BaseQI,
        &EnvOptionsObject::BaseAddRef,
        &EnvOptionsObject::BaseRelease,
        &EnvOptionsObject::GetAddArgs,
        &EnvOptionsObject::PutAddArgs,
        &EnvOptionsObject::GetLang,
        &EnvOptionsObject::PutLang,
        &EnvOptionsObject::GetTargetVer,
        &EnvOptionsObject::PutTargetVer,
        &EnvOptionsObject::GetSso,
        &EnvOptionsObject::PutSso,
};

const wv2::ICoreWebView2EnvironmentOptions4Vtbl EnvOptionsObject::kOpt4Vtbl = {
        &EnvOptionsObject::Opt4QI,
        &EnvOptionsObject::Opt4AddRef,
        &EnvOptionsObject::Opt4Release,
        &EnvOptionsObject::GetCustomSchemes,
        &EnvOptionsObject::SetCustomSchemes,
};

std::wstring readRegString(HKEY root, const wchar_t* subKey, const wchar_t* valueName) {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(root, subKey, 0, KEY_READ, &hKey) != ERROR_SUCCESS) {
        return {};
    }
    DWORD type = 0;
    DWORD cb = 0;
    std::wstring out;
    if (RegQueryValueExW(hKey, valueName, nullptr, &type, nullptr, &cb) == ERROR_SUCCESS &&
        (type == REG_SZ || type == REG_EXPAND_SZ) && cb >= sizeof(wchar_t)) {
        out.resize(cb / sizeof(wchar_t), L'\0');
        if (RegQueryValueExW(hKey, valueName, nullptr, &type, reinterpret_cast<LPBYTE>(out.data()), &cb) ==
            ERROR_SUCCESS) {
            while (!out.empty() && out.back() == L'\0') {
                out.pop_back();
            }
        } else {
            out.clear();
        }
    }
    RegCloseKey(hKey);
    return out;
}

struct DiscoveredWebView2 {
    std::wstring dllPath;
    std::wstring version;
};

DiscoveredWebView2 discoverEmbeddedWebView2DllPath() {
#if defined(__aarch64__) || defined(_M_ARM64)
    constexpr const wchar_t* kArch = L"arm64";
#else
    constexpr const wchar_t* kArch = L"x64";
#endif

    const std::wstring clientsSub = std::wstring(L"SOFTWARE\\WOW6432Node\\Microsoft\\EdgeUpdate\\Clients\\") + kWebView2ClientGuid;
    const std::wstring clientsNativeSub = std::wstring(L"SOFTWARE\\Microsoft\\EdgeUpdate\\Clients\\") + kWebView2ClientGuid;
    const std::wstring stateWowSub = std::wstring(L"SOFTWARE\\WOW6432Node\\Microsoft\\EdgeUpdate\\ClientState\\") + kWebView2ClientGuid;
    const std::wstring stateNativeSub = std::wstring(L"SOFTWARE\\Microsoft\\EdgeUpdate\\ClientState\\") + kWebView2ClientGuid;

    struct ProbeKey {
        HKEY root;
        const wchar_t* subKey;
    };
    const ProbeKey keys[] = {
            {HKEY_LOCAL_MACHINE, clientsSub.c_str()},
            {HKEY_CURRENT_USER, clientsNativeSub.c_str()},
            {HKEY_LOCAL_MACHINE, clientsNativeSub.c_str()},
            {HKEY_LOCAL_MACHINE, stateWowSub.c_str()},
            {HKEY_CURRENT_USER, stateNativeSub.c_str()},
            {HKEY_LOCAL_MACHINE, stateNativeSub.c_str()},
    };

    auto fileExistsW = [](const std::wstring& p) {
        const DWORD attrs = GetFileAttributesW(p.c_str());
        return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) == 0;
    };

    for (const auto& k: keys) {
        const std::wstring pv = readRegString(k.root, k.subKey, L"pv");
        const std::wstring ebFolder = readRegString(k.root, k.subKey, L"EBWebView");
        if (!ebFolder.empty()) {
            const std::wstring cand1 = ebFolder + L"\\EBWebView\\" + kArch + L"\\EmbeddedBrowserWebView.dll";
            if (fileExistsW(cand1)) return {cand1, pv};
            const std::wstring cand2 = ebFolder + L"\\" + kArch + L"\\EmbeddedBrowserWebView.dll";
            if (fileExistsW(cand2)) return {cand2, pv};
        }
        const std::wstring loc = readRegString(k.root, k.subKey, L"location");
        if (!loc.empty() && !pv.empty()) {
            const std::wstring cand = loc + L"\\" + pv + L"\\EBWebView\\" + kArch + L"\\EmbeddedBrowserWebView.dll";
            if (fileExistsW(cand)) return {cand, pv};
        }
        if (!pv.empty()) {
            const std::wstring pf86 = L"C:\\Program Files (x86)\\Microsoft\\EdgeWebView\\Application\\" + pv +
                                      L"\\EBWebView\\" + kArch + L"\\EmbeddedBrowserWebView.dll";
            if (fileExistsW(pf86)) return {pf86, pv};
            const std::wstring pf = L"C:\\Program Files\\Microsoft\\EdgeWebView\\Application\\" + pv +
                                    L"\\EBWebView\\" + kArch + L"\\EmbeddedBrowserWebView.dll";
            if (fileExistsW(pf)) return {pf, pv};
        }
    }
    return {};
}

std::string buildBridgeInitScript(const WebViewThemeVars& theme) {
    auto escJs = [](std::string_view v) {
        std::string out;
        out.reserve(v.size() + 8);
        for (char c: v) {
            if (c == '\\' || c == '\'' || c == '"') {
                out.push_back('\\');
                out.push_back(c);
            } else if (c == '\n') {
                out += "\\n";
            } else if (c == '\r') {
                out += "\\r";
            } else {
                out.push_back(c);
            }
        }
        return out;
    };

    std::string js;
    js.reserve(3000);
    js += "(function(){\n";
    js += "if(window.sersifBridge) return;\n";
    js += "let _state = {};\n";
    js += "const _listeners = new Set();\n";
    js += "function applyTheme(t){\n";
    js += "  const r = document.documentElement;\n";
    js += "  if(!r || !t) return;\n";
    js += "  r.style.setProperty('--sersif-bg', t.bg);\n";
    js += "  r.style.setProperty('--sersif-surface', t.surface);\n";
    js += "  r.style.setProperty('--sersif-text', t.text);\n";
    js += "  r.style.setProperty('--sersif-accent', t.accent);\n";
    js += "  r.style.setProperty('--sersif-border', t.border);\n";
    js += "  r.style.setProperty('--sersif-is-light', t.isLight ? '1' : '0');\n";
    js += "  r.setAttribute('dir', t.rtl ? 'rtl' : 'ltr');\n";
    js += "  r.lang = t.locale || 'en';\n";
    js += "  r.dataset.sersifTheme = t.isLight ? 'light' : 'dark';\n";
    js += "  if(window.sersifBridge && t.locale){ window.sersifBridge.locale = t.locale; }\n";
    js += "}\n";
    const std::string locStr = theme.locale.empty() ? std::string("en") : theme.locale;
    js += "const initialTheme = {bg:'" + escJs(theme.bg) + "',surface:'" + escJs(theme.surface) + "',text:'" +
          escJs(theme.text) + "',accent:'" + escJs(theme.accent) + "',border:'" + escJs(theme.border) +
          "',locale:'" + escJs(locStr) + "',isLight:" + (theme.isLight ? "true" : "false") + ",rtl:" +
          (theme.rtl ? "true" : "false") + "};\n";
    js += "window.sersifBridge = {\n";
    js += "  locale: initialTheme.locale,\n";
    js += "  moveBy(dx, dy){ window.chrome.webview.postMessage({__sersifBridge:true,type:'moveBy',dx:Math.round(dx||0),dy:Math.round(dy||0)}); },\n";
    js += "  resizeBy(dw, dh){ window.chrome.webview.postMessage({__sersifBridge:true,type:'resizeBy',dw:Math.round(dw||0),dh:Math.round(dh||0)}); },\n";
    js += "  close(){ window.chrome.webview.postMessage({__sersifBridge:true,type:'close'}); },\n";
    js += "  insertToBoard(opts){ const o=opts||{}; window.chrome.webview.postMessage({__sersifBridge:true,type:'insertToBoard',kind:o.kind||'png',data:o.data||'',width:Number(o.width)||320,height:Number(o.height)||240,metadata:o.metadata?(typeof o.metadata==='string'?o.metadata:JSON.stringify(o.metadata)):''}); },\n";
    js += "  postMessage(msg){ window.chrome.webview.postMessage({__sersifBridge:true,type:'postMessage',payload:msg}); },\n";
    js += "  onMessage(cb){ if(typeof cb==='function') _listeners.add(cb); return ()=>_listeners.delete(cb); },\n";
    js += "  getState(){ return Object.assign({}, _state); },\n";
    js += "  setState(obj){ _state = Object.assign({}, _state, obj||{}); window.chrome.webview.postMessage({__sersifBridge:true,type:'setState',state:_state}); }\n";
    js += "};\n";
    js += "if(document.documentElement){ applyTheme(initialTheme); } else if(typeof MutationObserver==='function'){\n";
    js += "  const _obs = new MutationObserver(()=>{ if(document.documentElement){ applyTheme(initialTheme); _obs.disconnect(); } });\n";
    js += "  _obs.observe(document, {childList:true});\n";
    js += "}\n";
    js += "document.addEventListener('readystatechange', ()=>applyTheme(initialTheme));\n";
    js += "window.addEventListener('DOMContentLoaded', ()=>applyTheme(initialTheme));\n";
    js += "window.chrome.webview.addEventListener('message', (ev)=>{\n";
    js += "  let msg = ev.data;\n";
    js += "  if(typeof msg === 'string'){ try{ msg = JSON.parse(msg); }catch(e){} }\n";
    js += "  if(msg && msg.__sersifTheme){\n";
    js += "    applyTheme(msg.__sersifTheme);\n";
    js += "    try{ window.dispatchEvent(new CustomEvent('sersif-theme', {detail: msg.__sersifTheme})); }catch(e){}\n";
    js += "    _listeners.forEach((cb)=>{ try{ cb(msg); }catch(e){} });\n";
    js += "    return;\n";
    js += "  }\n";
    js += "  _listeners.forEach((cb)=>{ try{ cb(msg); }catch(e){} });\n";
    js += "});\n";
    js += "})();\n";
    return js;
}

wv2::COREWEBVIEW2_MOUSE_EVENT_VIRTUAL_KEYS toWv2VirtualKeys(WPARAM wParam) noexcept {
    int flags = 0;
    if (wParam & MK_LBUTTON) flags |= wv2::COREWEBVIEW2_MOUSE_EVENT_VIRTUAL_KEYS_LEFT_BUTTON;
    if (wParam & MK_RBUTTON) flags |= wv2::COREWEBVIEW2_MOUSE_EVENT_VIRTUAL_KEYS_RIGHT_BUTTON;
    if (wParam & MK_SHIFT) flags |= wv2::COREWEBVIEW2_MOUSE_EVENT_VIRTUAL_KEYS_SHIFT;
    if (wParam & MK_CONTROL) flags |= wv2::COREWEBVIEW2_MOUSE_EVENT_VIRTUAL_KEYS_CONTROL;
    if (wParam & MK_MBUTTON) flags |= wv2::COREWEBVIEW2_MOUSE_EVENT_VIRTUAL_KEYS_MIDDLE_BUTTON;
    if (wParam & MK_XBUTTON1) flags |= wv2::COREWEBVIEW2_MOUSE_EVENT_VIRTUAL_KEYS_X_BUTTON1;
    if (wParam & MK_XBUTTON2) flags |= wv2::COREWEBVIEW2_MOUSE_EVENT_VIRTUAL_KEYS_X_BUTTON2;
    return static_cast<wv2::COREWEBVIEW2_MOUSE_EVENT_VIRTUAL_KEYS>(flags);
}

}  // namespace

struct WebView2Bridge::Impl {
    std::shared_ptr<std::atomic_bool> alive = std::make_shared<std::atomic_bool>(true);
    HWND ownerHwnd = nullptr;
    HWND popupHwnd = nullptr;
    bool trackingMouseLeave = false;
    bool visible = false;
    bool hasClip = false;
    bool webViewHasFocus = false;
    bool movingFocus = false;
    int width = 460;
    int height = 380;

    HMODULE dcompModule = nullptr;
    IDCompositionDevice* dcompDevice = nullptr;
    IDCompositionTarget* dcompTarget = nullptr;
    IDCompositionVisual* dcompVisual = nullptr;

    wv2::ICoreWebView2Environment* env = nullptr;
    wv2::ICoreWebView2Environment3* env3 = nullptr;
    wv2::ICoreWebView2CompositionController* compController = nullptr;
    wv2::ICoreWebView2Controller* controller = nullptr;
    wv2::ICoreWebView2Controller2* controller2 = nullptr;
    wv2::ICoreWebView2* webview = nullptr;

    wv2::EventRegistrationToken webResToken{0};
    wv2::EventRegistrationToken webMsgToken{0};
    wv2::EventRegistrationToken accelToken{0};
    wv2::EventRegistrationToken gotFocusToken{0};
    wv2::EventRegistrationToken lostFocusToken{0};

    std::unique_ptr<LocalAssetResolver> resolver;
    WebViewThemeVars themeVars;
    WebViewHostCallbacks callbacks;
    std::string pendingNavigateUri;
    std::vector<std::string> pendingOutboundMessages;
    std::string bridgeStateJson;

    // Generic COM handler template for simple 2-arg Invoke methods
    template <typename TInterface, typename TVtbl, const GUID& TIid, typename TArg1, typename TArg2>
    struct ComHandler2 {
        const TVtbl* lpVtbl;
        std::atomic<long> refCount{1};
        std::shared_ptr<std::atomic_bool> aliveFlag;
        Impl* owner = nullptr;
        void (*fn)(Impl*, TArg1, TArg2) = nullptr;

        static ComHandler2* fromCom(TInterface* p) { return reinterpret_cast<ComHandler2*>(p); }

        static HRESULT STDMETHODCALLTYPE QI(TInterface* This, REFIID riid, void** ppv) {
            if (!ppv) return E_POINTER;
            if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, TIid)) {
                *ppv = This;
                AddRefFn(This);
                return S_OK;
            }
            *ppv = nullptr;
            return E_NOINTERFACE;
        }
        static ULONG STDMETHODCALLTYPE AddRefFn(TInterface* This) {
            return static_cast<ULONG>(++fromCom(This)->refCount);
        }
        static ULONG STDMETHODCALLTYPE ReleaseFn(TInterface* This) {
            auto* self = fromCom(This);
            const long c = --self->refCount;
            if (c == 0) delete self;
            return static_cast<ULONG>(c);
        }
        static HRESULT STDMETHODCALLTYPE InvokeFn(TInterface* This, TArg1 a1, TArg2 a2) {
            auto* self = fromCom(This);
            if (self->aliveFlag && self->aliveFlag->load() && self->owner && self->fn) {
                self->fn(self->owner, a1, a2);
            }
            return S_OK;
        }

        static inline const TVtbl kVtbl = {
                &ComHandler2::QI,
                &ComHandler2::AddRefFn,
                &ComHandler2::ReleaseFn,
                &ComHandler2::InvokeFn,
        };

        static TInterface* create(std::shared_ptr<std::atomic_bool> alive, Impl* impl, void (*cb)(Impl*, TArg1, TArg2)) {
            auto* obj = new ComHandler2();
            obj->lpVtbl = &kVtbl;
            obj->aliveFlag = std::move(alive);
            obj->owner = impl;
            obj->fn = cb;
            return reinterpret_cast<TInterface*>(obj);
        }
    };

    static void onEnvCreated(Impl* self, HRESULT hr, wv2::ICoreWebView2Environment* createdEnv) {
        if (FAILED(hr) || !createdEnv) {
            if (self->callbacks.onRuntimeUnavailable) {
                self->callbacks.onRuntimeUnavailable("Failed to create WebView2 environment");
            }
            return;
        }
        self->env = createdEnv;
        self->env->lpVtbl->AddRef(self->env);
        if (FAILED(self->env->lpVtbl->QueryInterface(self->env, wv2::IID_ICoreWebView2Environment3_val,
                                                   reinterpret_cast<void**>(&self->env3))) ||
            !self->env3) {
            if (self->callbacks.onRuntimeUnavailable) {
                self->callbacks.onRuntimeUnavailable("WebView2 Runtime does not support CompositionController");
            }
            return;
        }

        auto* compHandler =
                ComHandler2<wv2::ICoreWebView2CreateCoreWebView2CompositionControllerCompletedHandler,
                            wv2::ICoreWebView2CreateCoreWebView2CompositionControllerCompletedHandlerVtbl,
                            wv2::IID_ICoreWebView2CreateCoreWebView2CompositionControllerCompletedHandler_val, HRESULT,
                            wv2::ICoreWebView2CompositionController*>::create(self->alive, self,
                                                                             &Impl::onCompControllerCreated);
        const HRESULT cHr =
                self->env3->lpVtbl->CreateCoreWebView2CompositionController(self->env3, self->popupHwnd, compHandler);
        compHandler->lpVtbl->Release(compHandler);
        if (FAILED(cHr) && self->callbacks.onRuntimeUnavailable) {
            self->callbacks.onRuntimeUnavailable("Failed to initialize WebView2 composition controller");
        }
    }

    static void onCompControllerCreated(Impl* self, HRESULT hr, wv2::ICoreWebView2CompositionController* comp) {
        if (FAILED(hr) || !comp) {
            if (self->callbacks.onRuntimeUnavailable) {
                self->callbacks.onRuntimeUnavailable("WebView2 composition controller creation failed");
            }
            return;
        }
        self->compController = comp;
        self->compController->lpVtbl->AddRef(self->compController);

        if (FAILED(self->compController->lpVtbl->QueryInterface(self->compController, wv2::IID_ICoreWebView2Controller2_val,
                                                              reinterpret_cast<void**>(&self->controller2))) ||
            !self->controller2) {
            if (self->callbacks.onRuntimeUnavailable) {
                self->callbacks.onRuntimeUnavailable("WebView2 Runtime missing ICoreWebView2Controller2");
            }
            return;
        }
        self->controller = reinterpret_cast<wv2::ICoreWebView2Controller*>(self->controller2);

        // Transparent alpha background {0, 0, 0, 0}
        const wv2::CoreWebView2Color transparentBg{0, 0, 0, 0};
        (void)self->controller2->lpVtbl->put_DefaultBackgroundColor(self->controller2, transparentBg);

        // Connect WebView2 visual output to DirectComposition root visual
        if (self->dcompVisual && self->dcompDevice) {
            (void)self->compController->lpVtbl->put_RootVisualTarget(self->compController,
                                                                     static_cast<IUnknown*>(self->dcompVisual));
            (void)self->dcompDevice->Commit();
        }

        const RECT bounds{0, 0, self->width, self->height};
        (void)self->controller2->lpVtbl->put_Bounds(self->controller2, bounds);
        (void)self->controller2->lpVtbl->put_IsVisible(self->controller2, self->visible ? TRUE : FALSE);
        (void)self->controller2->lpVtbl->NotifyParentWindowPositionChanged(self->controller2);
        if (self->dcompDevice) {
            (void)self->dcompDevice->Commit();
        }
        if (self->visible && self->popupHwnd && IsWindow(self->popupHwnd)) {
            ShowWindow(self->popupHwnd, SW_SHOWNA);
            SetWindowPos(self->popupHwnd, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        }

        if (FAILED(self->controller2->lpVtbl->get_CoreWebView2(self->controller2, &self->webview)) || !self->webview) {
            return;
        }

        // Harden settings
        wv2::ICoreWebView2Settings* settings = nullptr;
        if (SUCCEEDED(self->webview->lpVtbl->get_Settings(self->webview, &settings)) && settings) {
            settings->lpVtbl->put_IsScriptEnabled(settings, TRUE);
            settings->lpVtbl->put_IsWebMessageEnabled(settings, TRUE);
            settings->lpVtbl->put_IsStatusBarEnabled(settings, FALSE);
            settings->lpVtbl->put_AreDefaultContextMenusEnabled(settings, FALSE);
            settings->lpVtbl->put_AreDefaultScriptDialogsEnabled(settings, FALSE);
            settings->lpVtbl->put_IsZoomControlEnabled(settings, FALSE);
            settings->lpVtbl->put_AreHostObjectsAllowed(settings, FALSE);
            settings->lpVtbl->put_IsBuiltInErrorPageEnabled(settings, FALSE);
            settings->lpVtbl->Release(settings);
        }

        // Intercept ALL resource requests (serve sersif-ext://, block external http/https/ws/wss)
        (void)self->webview->lpVtbl->AddWebResourceRequestedFilter(self->webview, L"*",
                                                                   wv2::COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL);
        auto* resHandler = ComHandler2<wv2::ICoreWebView2WebResourceRequestedEventHandler,
                                       wv2::ICoreWebView2WebResourceRequestedEventHandlerVtbl,
                                       wv2::IID_ICoreWebView2WebResourceRequestedEventHandler_val, wv2::ICoreWebView2*,
                                       wv2::ICoreWebView2WebResourceRequestedEventArgs*>::create(
                self->alive, self, &Impl::onWebResourceRequested);
        (void)self->webview->lpVtbl->add_WebResourceRequested(self->webview, resHandler, &self->webResToken);
        resHandler->lpVtbl->Release(resHandler);

        // Web message bridge
        auto* msgHandler = ComHandler2<wv2::ICoreWebView2WebMessageReceivedEventHandler,
                                       wv2::ICoreWebView2WebMessageReceivedEventHandlerVtbl,
                                       wv2::IID_ICoreWebView2WebMessageReceivedEventHandler_val, wv2::ICoreWebView2*,
                                       wv2::ICoreWebView2WebMessageReceivedEventArgs*>::create(
                self->alive, self, &Impl::onWebMessageReceived);
        (void)self->webview->lpVtbl->add_WebMessageReceived(self->webview, msgHandler, &self->webMsgToken);
        msgHandler->lpVtbl->Release(msgHandler);

        // Accelerator forwarding back to MainWindow
        auto* accHandler = ComHandler2<wv2::ICoreWebView2AcceleratorKeyPressedEventHandler,
                                       wv2::ICoreWebView2AcceleratorKeyPressedEventHandlerVtbl,
                                       wv2::IID_ICoreWebView2AcceleratorKeyPressedEventHandler_val,
                                       wv2::ICoreWebView2Controller*,
                                       wv2::ICoreWebView2AcceleratorKeyPressedEventArgs*>::create(
                self->alive, self, &Impl::onAcceleratorKeyPressed);
        (void)self->controller2->lpVtbl->add_AcceleratorKeyPressed(self->controller2, accHandler, &self->accelToken);
        accHandler->lpVtbl->Release(accHandler);

        // Focus tracking so clicks activate/forward focus to WebView2 without stealing it back from Chromium
        auto* gotFocusHandler =
                ComHandler2<wv2::ICoreWebView2FocusChangedEventHandler, wv2::ICoreWebView2FocusChangedEventHandlerVtbl,
                            wv2::IID_ICoreWebView2FocusChangedEventHandler_val, wv2::ICoreWebView2Controller*,
                            IUnknown*>::create(self->alive, self, &Impl::onGotFocus);
        (void)self->controller2->lpVtbl->add_GotFocus(self->controller2, gotFocusHandler, &self->gotFocusToken);
        gotFocusHandler->lpVtbl->Release(gotFocusHandler);

        auto* lostFocusHandler =
                ComHandler2<wv2::ICoreWebView2FocusChangedEventHandler, wv2::ICoreWebView2FocusChangedEventHandlerVtbl,
                            wv2::IID_ICoreWebView2FocusChangedEventHandler_val, wv2::ICoreWebView2Controller*,
                            IUnknown*>::create(self->alive, self, &Impl::onLostFocus);
        (void)self->controller2->lpVtbl->add_LostFocus(self->controller2, lostFocusHandler, &self->lostFocusToken);
        lostFocusHandler->lpVtbl->Release(lostFocusHandler);

        // Inject window.sersifBridge + CSS theme variables on every document created
        const std::wstring initJs = utf8ToWide(buildBridgeInitScript(self->themeVars));
        auto* scriptDone = ComHandler2<wv2::ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler,
                                       wv2::ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandlerVtbl,
                                       wv2::IID_ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler_val,
                                       HRESULT, LPCWSTR>::create(self->alive, self, nullptr);
        (void)self->webview->lpVtbl->AddScriptToExecuteOnDocumentCreated(self->webview, initJs.c_str(), scriptDone);
        scriptDone->lpVtbl->Release(scriptDone);

        if (!self->pendingNavigateUri.empty()) {
            const std::wstring wUri = utf8ToWide(self->pendingNavigateUri);
            self->pendingNavigateUri.clear();
            (void)self->webview->lpVtbl->Navigate(self->webview, wUri.c_str());
        }
        if (!self->pendingOutboundMessages.empty()) {
            auto queued = std::move(self->pendingOutboundMessages);
            self->pendingOutboundMessages.clear();
            for (const auto& msg: queued) {
                const std::wstring w = utf8ToWide(msg);
                (void)self->webview->lpVtbl->PostWebMessageAsString(self->webview, w.c_str());
            }
        }
    }

    static void onWebResourceRequested(Impl* self, wv2::ICoreWebView2*,
                                       wv2::ICoreWebView2WebResourceRequestedEventArgs* args) {
        if (!args || !self->env || !self->resolver) {
            return;
        }
        wv2::ICoreWebView2WebResourceRequest* req = nullptr;
        if (FAILED(args->lpVtbl->get_Request(args, &req)) || !req) {
            return;
        }

        LPWSTR uriW = nullptr;
        if (FAILED(req->lpVtbl->get_Uri(req, &uriW)) || !uriW) {
            req->lpVtbl->Release(req);
            return;
        }
        const std::string uri = wideToUtf8(uriW);
        CoTaskMemFree(uriW);

        if (startsWithAsciiI(uri, "sersif-ext://")) {
            std::string rangeHeader;
            wv2::ICoreWebView2HttpRequestHeaders* hdrs = nullptr;
            if (SUCCEEDED(req->lpVtbl->get_Headers(req, &hdrs)) && hdrs) {
                LPWSTR rangeW = nullptr;
                if (SUCCEEDED(hdrs->lpVtbl->GetHeader(hdrs, L"Range", &rangeW)) && rangeW) {
                    rangeHeader = wideToUtf8(rangeW);
                    CoTaskMemFree(rangeW);
                }
                hdrs->lpVtbl->Release(hdrs);
            }

            const AssetResponse resp = self->resolver->resolveUri(uri, rangeHeader);
            IStream* stream = new MemoryIStream(resp.body);
            const std::wstring reasonW = utf8ToWide(resp.statusReason);
            const std::wstring headersW = utf8ToWide(resp.formatHttpHeaders());

            wv2::ICoreWebView2WebResourceResponse* wvResp = nullptr;
            if (SUCCEEDED(self->env->lpVtbl->CreateWebResourceResponse(self->env, stream, resp.statusCode,
                                                                       reasonW.c_str(), headersW.c_str(), &wvResp)) &&
                wvResp) {
                (void)args->lpVtbl->put_Response(args, wvResp);
                wvResp->lpVtbl->Release(wvResp);
            }
            stream->Release();
            req->lpVtbl->Release(req);
            return;
        }

        req->lpVtbl->Release(req);

        // Allow internal in-memory browser schemes (`data:`, `blob:`, `about:`) required for snapshots & workers
        if (startsWithAsciiI(uri, "data:") || startsWithAsciiI(uri, "blob:") || startsWithAsciiI(uri, "about:")) {
            return;
        }

        // Strict offline enforcement when networkAllowed == false
        if (!self->resolver->isNetworkAllowed()) {
            IStream* stream = new MemoryIStream("Offline policy: external network requests are blocked.");
            wv2::ICoreWebView2WebResourceResponse* wvResp = nullptr;
            if (SUCCEEDED(self->env->lpVtbl->CreateWebResourceResponse(
                        self->env, stream, 403, L"Forbidden", L"Content-Type: text/plain; charset=utf-8\r\n", &wvResp)) &&
                wvResp) {
                (void)args->lpVtbl->put_Response(args, wvResp);
                wvResp->lpVtbl->Release(wvResp);
            }
            stream->Release();
        }
    }

    static void onWebMessageReceived(Impl* self, wv2::ICoreWebView2*, wv2::ICoreWebView2WebMessageReceivedEventArgs* args) {
        if (!args) {
            return;
        }
        LPWSTR jsonW = nullptr;
        std::string raw;
        if (SUCCEEDED(args->lpVtbl->get_WebMessageAsJson(args, &jsonW)) && jsonW) {
            raw = wideToUtf8(jsonW);
            CoTaskMemFree(jsonW);
        } else if (SUCCEEDED(args->lpVtbl->TryGetWebMessageAsString(args, &jsonW)) && jsonW) {
            raw = wideToUtf8(jsonW);
            CoTaskMemFree(jsonW);
        }
        if (raw.empty()) {
            return;
        }

        const auto parsed = srb::json::parse(raw);
        if (parsed.ok() && parsed.value->isObject() && parsed.value->getBool("__sersifBridge", false)) {
            const auto& obj = *parsed.value;
            const std::string type = obj.getString("type");
            if (type == "moveBy") {
                if (self->callbacks.onMoveBy) {
                    self->callbacks.onMoveBy(static_cast<int>(obj.getInt("dx", 0)),
                                             static_cast<int>(obj.getInt("dy", 0)));
                }
                return;
            }
            if (type == "resizeBy") {
                if (self->callbacks.onResizeBy) {
                    self->callbacks.onResizeBy(static_cast<int>(obj.getInt("dw", 0)),
                                               static_cast<int>(obj.getInt("dh", 0)));
                }
                return;
            }
            if (type == "close") {
                if (self->callbacks.onCloseRequested) {
                    self->callbacks.onCloseRequested();
                }
                return;
            }
            if (type == "insertToBoard") {
                if (self->callbacks.onInsertToBoard) {
                    std::string metaStr;
                    if (const auto* metaVal = obj.find("metadata")) {
                        if (metaVal->isString()) {
                            metaStr = metaVal->asString();
                        } else if (!metaVal->isNull()) {
                            metaStr = metaVal->dump();
                        }
                    }
                    self->callbacks.onInsertToBoard(obj.getString("kind", "png"), obj.getString("data"),
                                                    obj.getDouble("width", 320.0), obj.getDouble("height", 240.0),
                                                    metaStr);
                }
                return;
            }
            if (type == "setState") {
                if (const auto* st = obj.find("state")) {
                    self->bridgeStateJson = st->dump();
                }
                return;
            }
            if (type == "postMessage") {
                if (self->callbacks.onWebMessage) {
                    if (const auto* pl = obj.find("payload")) {
                        self->callbacks.onWebMessage(pl->isString() ? pl->asString() : pl->dump());
                    }
                }
                return;
            }
        }

        if (self->callbacks.onWebMessage) {
            self->callbacks.onWebMessage(raw);
        }
    }

    static void onAcceleratorKeyPressed(Impl* self, wv2::ICoreWebView2Controller*,
                                        wv2::ICoreWebView2AcceleratorKeyPressedEventArgs* args) {
        if (!args || !self->callbacks.onAcceleratorKey) {
            return;
        }
        wv2::COREWEBVIEW2_KEY_EVENT_KIND kind{};
        UINT vk = 0;
        if (FAILED(args->lpVtbl->get_KeyEventKind(args, &kind)) ||
            FAILED(args->lpVtbl->get_VirtualKey(args, &vk))) {
            return;
        }
        if (kind != wv2::COREWEBVIEW2_KEY_EVENT_KIND_KEY_DOWN &&
            kind != wv2::COREWEBVIEW2_KEY_EVENT_KIND_SYSTEM_KEY_DOWN) {
            return;
        }
        const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
        const bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
        const bool alt = (GetKeyState(VK_MENU) & 0x8000) != 0;

        const bool forward = (vk == VK_ESCAPE) || (vk == VK_F11) || (ctrl && !alt && (vk == 'S' || vk == 'Z')) ||
                             (ctrl && shift && !alt && (vk == 'P' || vk == 'X'));
        if (forward) {
            (void)args->lpVtbl->put_Handled(args, TRUE);
            self->callbacks.onAcceleratorKey(static_cast<uint32_t>(vk), ctrl, shift, alt);
        }
    }

    static void onGotFocus(Impl* self, wv2::ICoreWebView2Controller*, IUnknown*) {
        self->webViewHasFocus = true;
    }

    static void onLostFocus(Impl* self, wv2::ICoreWebView2Controller*, IUnknown*) {
        self->webViewHasFocus = false;
    }

    LRESULT handleWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        switch (msg) {
            case WM_ERASEBKGND:
                return 1;
            case WM_PAINT:
                ValidateRect(hwnd, nullptr);
                return 0;
            case WM_MOUSEACTIVATE:
                return MA_ACTIVATE;
            case WM_SETFOCUS: {
                if (controller2 && !movingFocus) {
                    movingFocus = true;
                    (void)controller2->lpVtbl->MoveFocus(controller2, wv2::COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
                    movingFocus = false;
                }
                return 0;
            }
            case WM_SIZE: {
                const int w = LOWORD(lParam);
                const int h = HIWORD(lParam);
                width = std::max(1, w);
                height = std::max(1, h);
                if (controller2) {
                    const RECT b{0, 0, width, height};
                    (void)controller2->lpVtbl->put_Bounds(controller2, b);
                }
                if (dcompDevice) {
                    (void)dcompDevice->Commit();
                }
                return 0;
            }
            case WM_LBUTTONDOWN:
            case WM_RBUTTONDOWN:
            case WM_MBUTTONDOWN: {
                if (GetActiveWindow() != hwnd) {
                    SetActiveWindow(hwnd);
                }
                if (!webViewHasFocus && GetFocus() != hwnd && !IsChild(hwnd, GetFocus())) {
                    SetFocus(hwnd);
                }
                if (controller2 && !movingFocus && (!webViewHasFocus || GetFocus() == hwnd)) {
                    movingFocus = true;
                    (void)controller2->lpVtbl->MoveFocus(controller2, wv2::COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
                    movingFocus = false;
                }
                SetCapture(hwnd);
                if (compController) {
                    const auto kind = (msg == WM_LBUTTONDOWN)
                                              ? wv2::COREWEBVIEW2_MOUSE_EVENT_KIND_LEFT_BUTTON_DOWN
                                              : ((msg == WM_RBUTTONDOWN)
                                                         ? wv2::COREWEBVIEW2_MOUSE_EVENT_KIND_RIGHT_BUTTON_DOWN
                                                         : wv2::COREWEBVIEW2_MOUSE_EVENT_KIND_MIDDLE_BUTTON_DOWN);
                    const POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
                    (void)compController->lpVtbl->SendMouseInput(compController, kind, toWv2VirtualKeys(wParam), 0, pt);
                }
                return 0;
            }
            case WM_LBUTTONUP:
            case WM_RBUTTONUP:
            case WM_MBUTTONUP: {
                if (compController) {
                    const auto kind = (msg == WM_LBUTTONUP)
                                              ? wv2::COREWEBVIEW2_MOUSE_EVENT_KIND_LEFT_BUTTON_UP
                                              : ((msg == WM_RBUTTONUP)
                                                         ? wv2::COREWEBVIEW2_MOUSE_EVENT_KIND_RIGHT_BUTTON_UP
                                                         : wv2::COREWEBVIEW2_MOUSE_EVENT_KIND_MIDDLE_BUTTON_UP);
                    const POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
                    (void)compController->lpVtbl->SendMouseInput(compController, kind, toWv2VirtualKeys(wParam), 0, pt);
                }
                if ((wParam & (MK_LBUTTON | MK_RBUTTON | MK_MBUTTON)) == 0 && GetCapture() == hwnd) {
                    ReleaseCapture();
                }
                return 0;
            }
            case WM_LBUTTONDBLCLK:
            case WM_RBUTTONDBLCLK:
            case WM_MBUTTONDBLCLK: {
                if (compController) {
                    const auto kind = (msg == WM_LBUTTONDBLCLK)
                                              ? wv2::COREWEBVIEW2_MOUSE_EVENT_KIND_LEFT_BUTTON_DOUBLE_CLICK
                                              : ((msg == WM_RBUTTONDBLCLK)
                                                         ? wv2::COREWEBVIEW2_MOUSE_EVENT_KIND_RIGHT_BUTTON_DOUBLE_CLICK
                                                         : wv2::COREWEBVIEW2_MOUSE_EVENT_KIND_MIDDLE_BUTTON_DOUBLE_CLICK);
                    const POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
                    (void)compController->lpVtbl->SendMouseInput(compController, kind, toWv2VirtualKeys(wParam), 0, pt);
                }
                return 0;
            }
            case WM_MOUSEMOVE: {
                if (!trackingMouseLeave) {
                    TRACKMOUSEEVENT tme{};
                    tme.cbSize = sizeof(tme);
                    tme.dwFlags = TME_LEAVE;
                    tme.hwndTrack = hwnd;
                    trackingMouseLeave = (TrackMouseEvent(&tme) != FALSE);
                }
                if (compController) {
                    const POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
                    (void)compController->lpVtbl->SendMouseInput(
                            compController, wv2::COREWEBVIEW2_MOUSE_EVENT_KIND_MOVE, toWv2VirtualKeys(wParam), 0, pt);
                }
                return 0;
            }
            case WM_MOUSELEAVE: {
                trackingMouseLeave = false;
                if (compController) {
                    const POINT pt{-1, -1};
                    (void)compController->lpVtbl->SendMouseInput(compController, wv2::COREWEBVIEW2_MOUSE_EVENT_KIND_LEAVE,
                                                                 wv2::COREWEBVIEW2_MOUSE_EVENT_VIRTUAL_KEYS_NONE, 0, pt);
                }
                return 0;
            }
            case WM_MOUSEWHEEL:
            case WM_MOUSEHWHEEL: {
                if (compController) {
                    POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
                    ScreenToClient(hwnd, &pt);
                    const auto kind = (msg == WM_MOUSEWHEEL) ? wv2::COREWEBVIEW2_MOUSE_EVENT_KIND_WHEEL
                                                             : wv2::COREWEBVIEW2_MOUSE_EVENT_KIND_HORIZONTAL_WHEEL;
                    const UINT32 wheelDelta = static_cast<UINT32>(static_cast<int32_t>(GET_WHEEL_DELTA_WPARAM(wParam)));
                    (void)compController->lpVtbl->SendMouseInput(
                            compController, kind, toWv2VirtualKeys(GET_KEYSTATE_WPARAM(wParam)), wheelDelta, pt);
                }
                return 0;
            }
            case WM_CAPTURECHANGED:
                return 0;
            case WM_NCDESTROY:
                if (popupHwnd == hwnd) {
                    if (GetCapture() == hwnd) {
                        ReleaseCapture();
                    }
                    popupHwnd = nullptr;
                }
                SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
                break;
            case WM_SETCURSOR:
                if (LOWORD(lParam) == HTCLIENT && compController) {
                    HCURSOR wvCur = nullptr;
                    if (SUCCEEDED(compController->lpVtbl->get_Cursor(compController, &wvCur)) && wvCur) {
                        SetCursor(wvCur);
                        return TRUE;
                    }
                }
                break;
            default:
                break;
        }
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    static LRESULT CALLBACK staticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        if (msg == WM_NCCREATE) {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
        }
        auto* self = reinterpret_cast<Impl*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (self) {
            return self->handleWndProc(hwnd, msg, wParam, lParam);
        }
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
};

WebView2Bridge::WebView2Bridge(): impl(std::make_unique<Impl>()) {}

WebView2Bridge::~WebView2Bridge() { destroy(); }

bool WebView2Bridge::initialize(uintptr_t ownerWindowHandle, const fs::path& userDataDir,
                                const std::string& extensionId, const fs::path& extensionRoot,
                                const std::vector<fs::path>& localResourceRoots, bool networkAllowed,
                                const WebViewThemeVars& theme, WebViewHostCallbacks callbacks, std::string* errorOut) {
    destroy();
    impl = std::make_unique<Impl>();
    impl->ownerHwnd = reinterpret_cast<HWND>(ownerWindowHandle);
    impl->themeVars = theme;
    impl->callbacks = std::move(callbacks);
    impl->resolver = std::make_unique<LocalAssetResolver>(extensionId, extensionRoot, localResourceRoots, networkAllowed);

    if (!impl->ownerHwnd || !IsWindow(impl->ownerHwnd)) {
        if (errorOut) *errorOut = "Invalid owner HWND for 3D overlay";
        return false;
    }

    // Prevent startup white flash in Chromium/WebView2
    SetEnvironmentVariableW(L"WEBVIEW2_DEFAULT_BACKGROUND_COLOR", L"00000000");

    // Ensure COM is initialized on the calling UI thread
    (void)CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    // Register window class once
    HINSTANCE hInst = GetModuleHandleW(nullptr);
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    if (!GetClassInfoExW(hInst, kOverlayWndClass, &wc)) {
        wc.style = CS_DBLCLKS;
        wc.lpfnWndProc = &Impl::staticWndProc;
        wc.hInstance = hInst;
        wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));  // IDC_ARROW (UNICODE-independent)
        wc.lpszClassName = kOverlayWndClass;
        if (!RegisterClassExW(&wc)) {
            if (errorOut) *errorOut = "Failed to register overlay window class";
            return false;
        }
    }

    // Create owned borderless WS_POPUP with WS_EX_TOOLWINDOW | WS_EX_NOREDIRECTIONBITMAP
    impl->popupHwnd = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOREDIRECTIONBITMAP, kOverlayWndClass,
                                      L"Sersif3DOverlay", WS_POPUP, 0, 0, impl->width, impl->height, impl->ownerHwnd,
                                      nullptr, hInst, impl.get());
    if (!impl->popupHwnd) {
        if (errorOut) *errorOut = "Failed to create transparent overlay HWND";
        return false;
    }

    // Dynamically load dcomp.dll (zero static -ldcomp dependency)
    impl->dcompModule = LoadLibraryW(L"dcomp.dll");
    auto fnDCompCreate =
            impl->dcompModule
                    ? reinterpret_cast<PFN_DCompositionCreateDevice>(
                              GetProcAddress(impl->dcompModule, "DCompositionCreateDevice"))
                    : nullptr;
    if (!fnDCompCreate ||
        FAILED(fnDCompCreate(nullptr, kIidIDCompositionDevice, reinterpret_cast<void**>(&impl->dcompDevice))) ||
        !impl->dcompDevice ||
        FAILED(impl->dcompDevice->CreateTargetForHwnd(impl->popupHwnd, TRUE, &impl->dcompTarget)) ||
        !impl->dcompTarget || FAILED(impl->dcompDevice->CreateVisual(&impl->dcompVisual)) || !impl->dcompVisual ||
        FAILED(impl->dcompTarget->SetRoot(impl->dcompVisual)) || FAILED(impl->dcompDevice->Commit())) {
        if (errorOut) *errorOut = "DirectComposition initialization failed";
        destroy();
        return false;
    }

    // Prepare userDataDir + COM options
    std::error_code ec;
    fs::create_directories(userDataDir, ec);
    const auto u8UserData = userDataDir.u8string();
    const std::wstring userDataW =
            utf8ToWide(std::string_view(reinterpret_cast<const char*>(u8UserData.data()), u8UserData.size()));

    auto* optsObj = new EnvOptionsObject();
    auto* optsBase = reinterpret_cast<wv2::ICoreWebView2EnvironmentOptions*>(&optsObj->baseProxy);
    auto* envHandler =
            Impl::ComHandler2<wv2::ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler,
                              wv2::ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandlerVtbl,
                              wv2::IID_ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler_val, HRESULT,
                              wv2::ICoreWebView2Environment*>::create(impl->alive, impl.get(), &Impl::onEnvCreated);

    HRESULT hr = E_FAIL;

    // 1. Try WebView2Loader.dll if present (kept loaded across overlay sessions)
    static HMODULE s_loaderModule = nullptr;
    static PFN_CreateCoreWebView2EnvironmentWithOptions s_fnCreateEnv = nullptr;
    static PFN_CreateWebViewEnvironmentWithOptionsInternal s_fnInternal = nullptr;
    static std::wstring s_discoveredTargetVersion;

    if (!s_fnCreateEnv && !s_fnInternal) {
        s_loaderModule = LoadLibraryW(L"WebView2Loader.dll");
        if (s_loaderModule) {
            s_fnCreateEnv = reinterpret_cast<PFN_CreateCoreWebView2EnvironmentWithOptions>(
                    GetProcAddress(s_loaderModule, "CreateCoreWebView2EnvironmentWithOptions"));
            if (!s_fnCreateEnv) {
                FreeLibrary(s_loaderModule);
                s_loaderModule = nullptr;
            }
        }
    }
    if (s_fnCreateEnv) {
        hr = s_fnCreateEnv(nullptr, userDataW.c_str(), optsBase, envHandler);
    }

    // 2. Fallback: locate EmbeddedBrowserWebView.dll via EdgeUpdate Clients / ClientState registry
    if (FAILED(hr)) {
        if (!s_fnInternal) {
            const DiscoveredWebView2 discovered = discoverEmbeddedWebView2DllPath();
            if (!discovered.dllPath.empty()) {
                s_discoveredTargetVersion = !discovered.version.empty() ? discovered.version : L"110.0.1587.40";
                s_loaderModule = LoadLibraryExW(discovered.dllPath.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
                if (s_loaderModule) {
                    s_fnInternal = reinterpret_cast<PFN_CreateWebViewEnvironmentWithOptionsInternal>(
                            GetProcAddress(s_loaderModule, "CreateWebViewEnvironmentWithOptionsInternal"));
                }
            }
        }
        if (s_fnInternal) {
            optsObj->targetVersion = !s_discoveredTargetVersion.empty() ? s_discoveredTargetVersion : L"110.0.1587.40";
            hr = s_fnInternal(TRUE, 0, userDataW.c_str(), optsBase, envHandler);
        }
    }

    envHandler->lpVtbl->Release(envHandler);
    optsBase->lpVtbl->Release(optsBase);

    if (FAILED(hr)) {
        if (errorOut) {
            *errorOut = "Microsoft Edge WebView2 Runtime is not installed or failed to initialize.";
        }
        if (impl->callbacks.onRuntimeUnavailable) {
            impl->callbacks.onRuntimeUnavailable("Microsoft Edge WebView2 Runtime is not available.");
        }
        destroy();
        return false;
    }
    return true;
}

void WebView2Bridge::navigate(const std::string& sersifExtUri) {
    if (!impl) {
        return;
    }
    if (impl->webview) {
        const std::wstring wUri = utf8ToWide(sersifExtUri);
        (void)impl->webview->lpVtbl->Navigate(impl->webview, wUri.c_str());
    } else {
        impl->pendingNavigateUri = sersifExtUri;
    }
}

void WebView2Bridge::setBoundsScreen(int x, int y, int width, int height) {
    if (!impl || !impl->popupHwnd) {
        return;
    }
    impl->width = std::max(24, width);
    impl->height = std::max(24, height);
    SetWindowPos(impl->popupHwnd, nullptr, x, y, impl->width, impl->height, SWP_NOACTIVATE | SWP_NOZORDER);
    if (impl->controller2) {
        const RECT r{0, 0, impl->width, impl->height};
        (void)impl->controller2->lpVtbl->put_Bounds(impl->controller2, r);
        (void)impl->controller2->lpVtbl->NotifyParentWindowPositionChanged(impl->controller2);
    }
    if (impl->dcompDevice) {
        (void)impl->dcompDevice->Commit();
    }
}

void WebView2Bridge::setClipRegion(int localX, int localY, int width, int height) {
    if (!impl || !impl->popupHwnd) {
        return;
    }
    const int w = std::max(1, width);
    const int h = std::max(1, height);
    // Note: Never call GDI SetWindowRgn on a WS_EX_NOREDIRECTIONBITMAP DirectComposition window;
    // clip exclusively via DirectComposition visual clipping.
    if (impl->dcompVisual && impl->dcompDevice) {
        const D2D_RECT_F clipRect{static_cast<FLOAT>(localX), static_cast<FLOAT>(localY),
                                  static_cast<FLOAT>(localX + w), static_cast<FLOAT>(localY + h)};
        (void)impl->dcompVisual->SetClip(clipRect);
        (void)impl->dcompDevice->Commit();
        impl->hasClip = true;
    }
}

void WebView2Bridge::clearClipRegion() {
    if (!impl || !impl->popupHwnd || !impl->hasClip) {
        return;
    }
    impl->hasClip = false;
    if (impl->dcompVisual && impl->dcompDevice) {
        (void)impl->dcompVisual->SetClip(static_cast<IDCompositionClip*>(nullptr));
        (void)impl->dcompDevice->Commit();
    }
}

void WebView2Bridge::setVisible(bool visible) {
    if (!impl || !impl->popupHwnd) {
        return;
    }
    impl->visible = visible;
    if (!visible) {
        impl->webViewHasFocus = false;
        if (GetCapture() == impl->popupHwnd) {
            ReleaseCapture();
        }
    }
    ShowWindow(impl->popupHwnd, visible ? SW_SHOWNA : SW_HIDE);
    if (visible) {
        SetWindowPos(impl->popupHwnd, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
    if (impl->controller2) {
        (void)impl->controller2->lpVtbl->put_IsVisible(impl->controller2, visible ? TRUE : FALSE);
        if (visible) {
            (void)impl->controller2->lpVtbl->NotifyParentWindowPositionChanged(impl->controller2);
        }
    }
    if (impl->dcompDevice) {
        (void)impl->dcompDevice->Commit();
    }
}

bool WebView2Bridge::isVisible() const { return impl && impl->visible; }

void WebView2Bridge::postMessageToWeb(std::string_view jsonOrText) {
    if (!impl) {
        return;
    }
    if (!impl->webview) {
        impl->pendingOutboundMessages.emplace_back(jsonOrText);
        return;
    }
    const std::wstring w = utf8ToWide(jsonOrText);
    (void)impl->webview->lpVtbl->PostWebMessageAsString(impl->webview, w.c_str());
}

void WebView2Bridge::updateThemeVars(const WebViewThemeVars& theme) {
    if (!impl) {
        return;
    }
    impl->themeVars = theme;
    if (!impl->webview) {
        return;
    }
    srb::json::JsonValue t = srb::json::JsonValue::object();
    t["bg"] = theme.bg;
    t["surface"] = theme.surface;
    t["text"] = theme.text;
    t["accent"] = theme.accent;
    t["border"] = theme.border;
    t["locale"] = theme.locale.empty() ? std::string("en") : theme.locale;
    t["isLight"] = theme.isLight;
    t["rtl"] = theme.rtl;
    srb::json::JsonValue msg = srb::json::JsonValue::object();
    msg["__sersifTheme"] = std::move(t);
    const std::wstring w = utf8ToWide(msg.dump());
    (void)impl->webview->lpVtbl->PostWebMessageAsJson(impl->webview, w.c_str());
}

void WebView2Bridge::destroy() {
    if (!impl) {
        return;
    }
    impl->alive->store(false);

    if (impl->webview) {
        if (impl->webResToken.value != 0) {
            (void)impl->webview->lpVtbl->remove_WebResourceRequested(impl->webview, impl->webResToken);
        }
        if (impl->webMsgToken.value != 0) {
            (void)impl->webview->lpVtbl->remove_WebMessageReceived(impl->webview, impl->webMsgToken);
        }
        impl->webview->lpVtbl->Release(impl->webview);
        impl->webview = nullptr;
    }
    if (impl->controller2) {
        if (impl->gotFocusToken.value != 0) {
            (void)impl->controller2->lpVtbl->remove_GotFocus(impl->controller2, impl->gotFocusToken);
            impl->gotFocusToken.value = 0;
        }
        if (impl->lostFocusToken.value != 0) {
            (void)impl->controller2->lpVtbl->remove_LostFocus(impl->controller2, impl->lostFocusToken);
            impl->lostFocusToken.value = 0;
        }
        if (impl->accelToken.value != 0) {
            (void)impl->controller2->lpVtbl->remove_AcceleratorKeyPressed(impl->controller2, impl->accelToken);
            impl->accelToken.value = 0;
        }
        (void)impl->controller2->lpVtbl->Close(impl->controller2);
        impl->controller2->lpVtbl->Release(impl->controller2);
        impl->controller2 = nullptr;
        impl->controller = nullptr;
    }
    if (impl->compController) {
        impl->compController->lpVtbl->Release(impl->compController);
        impl->compController = nullptr;
    }
    if (impl->env3) {
        impl->env3->lpVtbl->Release(impl->env3);
        impl->env3 = nullptr;
    }
    if (impl->env) {
        impl->env->lpVtbl->Release(impl->env);
        impl->env = nullptr;
    }
    if (impl->dcompVisual) {
        impl->dcompVisual->Release();
        impl->dcompVisual = nullptr;
    }
    if (impl->dcompTarget) {
        impl->dcompTarget->Release();
        impl->dcompTarget = nullptr;
    }
    if (impl->dcompDevice) {
        impl->dcompDevice->Release();
        impl->dcompDevice = nullptr;
    }
    if (impl->popupHwnd) {
        if (GetCapture() == impl->popupHwnd) {
            ReleaseCapture();
        }
        SetWindowLongPtrW(impl->popupHwnd, GWLP_USERDATA, 0);
        DestroyWindow(impl->popupHwnd);
        impl->popupHwnd = nullptr;
    }
    if (impl->dcompModule) {
        FreeLibrary(impl->dcompModule);
        impl->dcompModule = nullptr;
    }
    impl->pendingOutboundMessages.clear();
    impl->visible = false;
    impl->webViewHasFocus = false;
    impl->movingFocus = false;
}

std::unique_ptr<INativeWebView> createNativeWebView() { return std::make_unique<WebView2Bridge>(); }

}  // namespace srb::webview

#else

namespace srb::webview {

std::unique_ptr<INativeWebView> createNativeWebView() { return nullptr; }

}  // namespace srb::webview

#endif  // _WIN32
