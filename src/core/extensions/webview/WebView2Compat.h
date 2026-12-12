/*
 * Sersif Board
 *
 * Minimal pure-C COM vtable bindings for Microsoft Edge WebView2 on Windows.
 * Zero dependency on WebView2.h or WebView2LoaderStatic.lib; ABI-compatible
 * with both MinGW-w64 (ucrt64 GCC/Clang) and MSVC.
 *
 * Copyright (C) 2026 Rida Sersif
 */

#pragma once

#ifdef _WIN32

#include <windows.h>
#include <objidl.h>

#include <cstdint>
#include <type_traits>

namespace srb::webview::wv2 {

// Trivial C-compatible POD (4 bytes) matching Microsoft x64 register-passing ABI
struct CoreWebView2Color {
    uint8_t A;
    uint8_t R;
    uint8_t G;
    uint8_t B;
};
static_assert(std::is_trivial_v<CoreWebView2Color> && std::is_standard_layout_v<CoreWebView2Color> &&
                      sizeof(CoreWebView2Color) == 4,
              "CoreWebView2Color must be a 4-byte trivial POD struct");

struct CoreWebView2PhysicalKeyStatus {
    UINT32 RepeatCount;
    UINT32 ScanCode;
    BOOL IsExtendedKey;
    BOOL IsMenuKeyDown;
    BOOL WasKeyDown;
    BOOL IsKeyReleased;
};

struct EventRegistrationToken {
    int64_t value;
};

enum COREWEBVIEW2_WEB_RESOURCE_CONTEXT : int {
    COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL = 0,
};

enum COREWEBVIEW2_MOUSE_EVENT_KIND : int {
    COREWEBVIEW2_MOUSE_EVENT_KIND_MOVE = 0x0200,
    COREWEBVIEW2_MOUSE_EVENT_KIND_LEFT_BUTTON_DOWN = 0x0201,
    COREWEBVIEW2_MOUSE_EVENT_KIND_LEFT_BUTTON_UP = 0x0202,
    COREWEBVIEW2_MOUSE_EVENT_KIND_LEFT_BUTTON_DOUBLE_CLICK = 0x0203,
    COREWEBVIEW2_MOUSE_EVENT_KIND_RIGHT_BUTTON_DOWN = 0x0204,
    COREWEBVIEW2_MOUSE_EVENT_KIND_RIGHT_BUTTON_UP = 0x0205,
    COREWEBVIEW2_MOUSE_EVENT_KIND_RIGHT_BUTTON_DOUBLE_CLICK = 0x0206,
    COREWEBVIEW2_MOUSE_EVENT_KIND_MIDDLE_BUTTON_DOWN = 0x0207,
    COREWEBVIEW2_MOUSE_EVENT_KIND_MIDDLE_BUTTON_UP = 0x0208,
    COREWEBVIEW2_MOUSE_EVENT_KIND_MIDDLE_BUTTON_DOUBLE_CLICK = 0x0209,
    COREWEBVIEW2_MOUSE_EVENT_KIND_WHEEL = 0x020A,
    COREWEBVIEW2_MOUSE_EVENT_KIND_X_BUTTON_DOWN = 0x020B,
    COREWEBVIEW2_MOUSE_EVENT_KIND_X_BUTTON_UP = 0x020C,
    COREWEBVIEW2_MOUSE_EVENT_KIND_X_BUTTON_DOUBLE_CLICK = 0x020D,
    COREWEBVIEW2_MOUSE_EVENT_KIND_HORIZONTAL_WHEEL = 0x020E,
    COREWEBVIEW2_MOUSE_EVENT_KIND_LEAVE = 0x02A3,
};

enum COREWEBVIEW2_MOUSE_EVENT_VIRTUAL_KEYS : int {
    COREWEBVIEW2_MOUSE_EVENT_VIRTUAL_KEYS_NONE = 0x0,
    COREWEBVIEW2_MOUSE_EVENT_VIRTUAL_KEYS_LEFT_BUTTON = 0x1,
    COREWEBVIEW2_MOUSE_EVENT_VIRTUAL_KEYS_RIGHT_BUTTON = 0x2,
    COREWEBVIEW2_MOUSE_EVENT_VIRTUAL_KEYS_SHIFT = 0x4,
    COREWEBVIEW2_MOUSE_EVENT_VIRTUAL_KEYS_CONTROL = 0x8,
    COREWEBVIEW2_MOUSE_EVENT_VIRTUAL_KEYS_MIDDLE_BUTTON = 0x10,
    COREWEBVIEW2_MOUSE_EVENT_VIRTUAL_KEYS_X_BUTTON1 = 0x20,
    COREWEBVIEW2_MOUSE_EVENT_VIRTUAL_KEYS_X_BUTTON2 = 0x40,
};

enum COREWEBVIEW2_KEY_EVENT_KIND : int {
    COREWEBVIEW2_KEY_EVENT_KIND_KEY_DOWN = 0,
    COREWEBVIEW2_KEY_EVENT_KIND_KEY_UP = 1,
    COREWEBVIEW2_KEY_EVENT_KIND_SYSTEM_KEY_DOWN = 2,
    COREWEBVIEW2_KEY_EVENT_KIND_SYSTEM_KEY_UP = 3,
};

enum COREWEBVIEW2_MOVE_FOCUS_REASON : int {
    COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC = 0,
};

// Forward declarations of pure-C COM structs
struct ICoreWebView2EnvironmentOptions;
struct ICoreWebView2EnvironmentOptions4;
struct ICoreWebView2CustomSchemeRegistration;
struct ICoreWebView2Environment;
struct ICoreWebView2Environment3;
struct ICoreWebView2Controller;
struct ICoreWebView2Controller2;
struct ICoreWebView2CompositionController;
struct ICoreWebView2;
struct ICoreWebView2Settings;
struct ICoreWebView2WebResourceRequest;
struct ICoreWebView2WebResourceResponse;
struct ICoreWebView2HttpRequestHeaders;
struct ICoreWebView2WebResourceRequestedEventArgs;
struct ICoreWebView2WebMessageReceivedEventArgs;
struct ICoreWebView2AcceleratorKeyPressedEventArgs;
struct ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler;
struct ICoreWebView2CreateCoreWebView2CompositionControllerCompletedHandler;
struct ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler;
struct ICoreWebView2WebResourceRequestedEventHandler;
struct ICoreWebView2WebMessageReceivedEventHandler;
struct ICoreWebView2AcceleratorKeyPressedEventHandler;
struct ICoreWebView2FocusChangedEventHandler;

// IIDs (exact values from WebView2 IDL)
inline constexpr GUID IID_ICoreWebView2EnvironmentOptions_val = {
        0x2fde08a8, 0x1e9a, 0x4766, {0x8c, 0x05, 0x95, 0xa9, 0xce, 0xb9, 0xd1, 0xc5}};
inline constexpr GUID IID_ICoreWebView2EnvironmentOptions4_val = {
        0xac52d13f, 0x0d38, 0x475a, {0x9d, 0xca, 0x87, 0x65, 0x80, 0xd6, 0x79, 0x3e}};
inline constexpr GUID IID_ICoreWebView2CustomSchemeRegistration_val = {
        0xd60ac92c, 0x37a6, 0x4b26, {0xa3, 0x9e, 0x95, 0xcf, 0xe5, 0x90, 0x47, 0xbb}};
inline constexpr GUID IID_ICoreWebView2Environment_val = {
        0xb96d755e, 0x0319, 0x4e92, {0xa2, 0x96, 0x23, 0x43, 0x6f, 0x46, 0xa1, 0xfc}};
inline constexpr GUID IID_ICoreWebView2Environment3_val = {
        0x80a22ae3, 0xbe7c, 0x4ce2, {0xaf, 0xe1, 0x5a, 0x50, 0x05, 0x6c, 0xde, 0xeb}};
inline constexpr GUID IID_ICoreWebView2Controller_val = {
        0x4d00c0d1, 0x9434, 0x4eb6, {0x80, 0x78, 0x86, 0x97, 0xa5, 0x60, 0x33, 0x4f}};
inline constexpr GUID IID_ICoreWebView2Controller2_val = {
        0xc979903e, 0xd4ca, 0x4228, {0x92, 0xeb, 0x47, 0xee, 0x3f, 0xa9, 0x6e, 0xab}};
inline constexpr GUID IID_ICoreWebView2CompositionController_val = {
        0x3df9b733, 0xb9ae, 0x4a15, {0x86, 0xb4, 0xeb, 0x9e, 0xe9, 0x82, 0x64, 0x69}};
inline constexpr GUID IID_ICoreWebView2_val = {
        0x76eceacb, 0x0462, 0x4d94, {0xac, 0x83, 0x42, 0x3a, 0x67, 0x93, 0x77, 0x5e}};
inline constexpr GUID IID_ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler_val = {
        0x4e8a3389, 0xc9d8, 0x4bd2, {0xb6, 0xb5, 0x12, 0x4f, 0xee, 0x6c, 0xc1, 0x4d}};
inline constexpr GUID IID_ICoreWebView2CreateCoreWebView2CompositionControllerCompletedHandler_val = {
        0x02fab84b, 0x1428, 0x4fb7, {0xad, 0x45, 0x1b, 0x2e, 0x64, 0x73, 0x61, 0x84}};
inline constexpr GUID IID_ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler_val = {
        0xb99369f3, 0x9b11, 0x47b5, {0xbc, 0x6f, 0x8e, 0x78, 0x95, 0xfc, 0xea, 0x17}};
inline constexpr GUID IID_ICoreWebView2WebResourceRequestedEventHandler_val = {
        0xab00b74c, 0x15f1, 0x4646, {0x80, 0xe8, 0xe7, 0x63, 0x41, 0xd2, 0x5d, 0x71}};
inline constexpr GUID IID_ICoreWebView2WebMessageReceivedEventHandler_val = {
        0x57213f19, 0x00e6, 0x49fa, {0x8e, 0x07, 0x89, 0x8e, 0xa0, 0x1e, 0xcb, 0xd2}};
inline constexpr GUID IID_ICoreWebView2AcceleratorKeyPressedEventHandler_val = {
        0xb29c7e28, 0xfa79, 0x41a8, {0x8e, 0x44, 0x65, 0x81, 0x1c, 0x76, 0xdc, 0xb2}};
inline constexpr GUID IID_ICoreWebView2FocusChangedEventHandler_val = {
        0x05ea24bd, 0x6452, 0x4926, {0x90, 0x14, 0x4b, 0x82, 0xb4, 0x98, 0x13, 0x5d}};

// --- Vtables ---

struct ICoreWebView2CustomSchemeRegistrationVtbl {
    HRESULT(STDMETHODCALLTYPE* QueryInterface)(ICoreWebView2CustomSchemeRegistration* This, REFIID riid, void** ppv);
    ULONG(STDMETHODCALLTYPE* AddRef)(ICoreWebView2CustomSchemeRegistration* This);
    ULONG(STDMETHODCALLTYPE* Release)(ICoreWebView2CustomSchemeRegistration* This);
    HRESULT(STDMETHODCALLTYPE* get_SchemeName)(ICoreWebView2CustomSchemeRegistration* This, LPWSTR* schemeName);
    HRESULT(STDMETHODCALLTYPE* get_TreatAsSecure)(ICoreWebView2CustomSchemeRegistration* This, BOOL* treatAsSecure);
    HRESULT(STDMETHODCALLTYPE* put_TreatAsSecure)(ICoreWebView2CustomSchemeRegistration* This, BOOL value);
    HRESULT(STDMETHODCALLTYPE* GetAllowedOrigins)(ICoreWebView2CustomSchemeRegistration* This, UINT32* count,
                                                   LPWSTR** allowedOrigins);
    HRESULT(STDMETHODCALLTYPE* SetAllowedOrigins)(ICoreWebView2CustomSchemeRegistration* This, UINT32 count,
                                                   LPCWSTR* allowedOrigins);
    HRESULT(STDMETHODCALLTYPE* get_HasAuthorityComponent)(ICoreWebView2CustomSchemeRegistration* This,
                                                           BOOL* hasAuthorityComponent);
    HRESULT(STDMETHODCALLTYPE* put_HasAuthorityComponent)(ICoreWebView2CustomSchemeRegistration* This,
                                                           BOOL hasAuthorityComponent);
};
struct ICoreWebView2CustomSchemeRegistration {
    const ICoreWebView2CustomSchemeRegistrationVtbl* lpVtbl;
};

struct ICoreWebView2EnvironmentOptionsVtbl {
    HRESULT(STDMETHODCALLTYPE* QueryInterface)(ICoreWebView2EnvironmentOptions* This, REFIID riid, void** ppv);
    ULONG(STDMETHODCALLTYPE* AddRef)(ICoreWebView2EnvironmentOptions* This);
    ULONG(STDMETHODCALLTYPE* Release)(ICoreWebView2EnvironmentOptions* This);
    HRESULT(STDMETHODCALLTYPE* get_AdditionalBrowserArguments)(ICoreWebView2EnvironmentOptions* This, LPWSTR* value);
    HRESULT(STDMETHODCALLTYPE* put_AdditionalBrowserArguments)(ICoreWebView2EnvironmentOptions* This, LPCWSTR value);
    HRESULT(STDMETHODCALLTYPE* get_Language)(ICoreWebView2EnvironmentOptions* This, LPWSTR* value);
    HRESULT(STDMETHODCALLTYPE* put_Language)(ICoreWebView2EnvironmentOptions* This, LPCWSTR value);
    HRESULT(STDMETHODCALLTYPE* get_TargetCompatibleBrowserVersion)(ICoreWebView2EnvironmentOptions* This, LPWSTR* value);
    HRESULT(STDMETHODCALLTYPE* put_TargetCompatibleBrowserVersion)(ICoreWebView2EnvironmentOptions* This, LPCWSTR value);
    HRESULT(STDMETHODCALLTYPE* get_AllowSingleSignOnUsingOSPrimaryAccount)(ICoreWebView2EnvironmentOptions* This,
                                                                           BOOL* allow);
    HRESULT(STDMETHODCALLTYPE* put_AllowSingleSignOnUsingOSPrimaryAccount)(ICoreWebView2EnvironmentOptions* This,
                                                                           BOOL allow);
};
struct ICoreWebView2EnvironmentOptions {
    const ICoreWebView2EnvironmentOptionsVtbl* lpVtbl;
};

struct ICoreWebView2EnvironmentOptions4Vtbl {
    HRESULT(STDMETHODCALLTYPE* QueryInterface)(ICoreWebView2EnvironmentOptions4* This, REFIID riid, void** ppv);
    ULONG(STDMETHODCALLTYPE* AddRef)(ICoreWebView2EnvironmentOptions4* This);
    ULONG(STDMETHODCALLTYPE* Release)(ICoreWebView2EnvironmentOptions4* This);
    HRESULT(STDMETHODCALLTYPE* GetCustomSchemeRegistrations)(
            ICoreWebView2EnvironmentOptions4* This, UINT32* count,
            ICoreWebView2CustomSchemeRegistration*** schemeRegistrations);
    HRESULT(STDMETHODCALLTYPE* SetCustomSchemeRegistrations)(
            ICoreWebView2EnvironmentOptions4* This, UINT32 count,
            ICoreWebView2CustomSchemeRegistration** schemeRegistrations);
};
struct ICoreWebView2EnvironmentOptions4 {
    const ICoreWebView2EnvironmentOptions4Vtbl* lpVtbl;
};

struct ICoreWebView2EnvironmentVtbl {
    HRESULT(STDMETHODCALLTYPE* QueryInterface)(ICoreWebView2Environment* This, REFIID riid, void** ppv);
    ULONG(STDMETHODCALLTYPE* AddRef)(ICoreWebView2Environment* This);
    ULONG(STDMETHODCALLTYPE* Release)(ICoreWebView2Environment* This);
    HRESULT(STDMETHODCALLTYPE* CreateCoreWebView2Controller)(ICoreWebView2Environment* This, HWND parentWindow,
                                                              void* handler);
    HRESULT(STDMETHODCALLTYPE* CreateWebResourceResponse)(ICoreWebView2Environment* This, IStream* content,
                                                           int statusCode, LPCWSTR reasonPhrase, LPCWSTR headers,
                                                           ICoreWebView2WebResourceResponse** response);
    HRESULT(STDMETHODCALLTYPE* get_BrowserVersionString)(ICoreWebView2Environment* This, LPWSTR* versionInfo);
    HRESULT(STDMETHODCALLTYPE* add_NewBrowserVersionAvailable)(ICoreWebView2Environment* This, void* eventHandler,
                                                                EventRegistrationToken* token);
    HRESULT(STDMETHODCALLTYPE* remove_NewBrowserVersionAvailable)(ICoreWebView2Environment* This,
                                                                   EventRegistrationToken token);
};
struct ICoreWebView2Environment {
    const ICoreWebView2EnvironmentVtbl* lpVtbl;
};

struct ICoreWebView2Environment3Vtbl {
    HRESULT(STDMETHODCALLTYPE* QueryInterface)(ICoreWebView2Environment3* This, REFIID riid, void** ppv);
    ULONG(STDMETHODCALLTYPE* AddRef)(ICoreWebView2Environment3* This);
    ULONG(STDMETHODCALLTYPE* Release)(ICoreWebView2Environment3* This);
    HRESULT(STDMETHODCALLTYPE* CreateCoreWebView2Controller)(ICoreWebView2Environment3* This, HWND parentWindow,
                                                              void* handler);
    HRESULT(STDMETHODCALLTYPE* CreateWebResourceResponse)(ICoreWebView2Environment3* This, IStream* content,
                                                           int statusCode, LPCWSTR reasonPhrase, LPCWSTR headers,
                                                           ICoreWebView2WebResourceResponse** response);
    HRESULT(STDMETHODCALLTYPE* get_BrowserVersionString)(ICoreWebView2Environment3* This, LPWSTR* versionInfo);
    HRESULT(STDMETHODCALLTYPE* add_NewBrowserVersionAvailable)(ICoreWebView2Environment3* This, void* eventHandler,
                                                                EventRegistrationToken* token);
    HRESULT(STDMETHODCALLTYPE* remove_NewBrowserVersionAvailable)(ICoreWebView2Environment3* This,
                                                                   EventRegistrationToken token);
    HRESULT(STDMETHODCALLTYPE* CreateWebResourceRequest)(ICoreWebView2Environment3* This, LPCWSTR uri, LPCWSTR method,
                                                          IStream* postData, LPCWSTR headers,
                                                          ICoreWebView2WebResourceRequest** value);
    HRESULT(STDMETHODCALLTYPE* CreateCoreWebView2CompositionController)(
            ICoreWebView2Environment3* This, HWND parentWindow,
            ICoreWebView2CreateCoreWebView2CompositionControllerCompletedHandler* handler);
    HRESULT(STDMETHODCALLTYPE* CreateCoreWebView2PointerInfo)(ICoreWebView2Environment3* This, void** value);
};
struct ICoreWebView2Environment3 {
    const ICoreWebView2Environment3Vtbl* lpVtbl;
};

struct ICoreWebView2Controller2Vtbl {
    HRESULT(STDMETHODCALLTYPE* QueryInterface)(ICoreWebView2Controller2* This, REFIID riid, void** ppv);
    ULONG(STDMETHODCALLTYPE* AddRef)(ICoreWebView2Controller2* This);
    ULONG(STDMETHODCALLTYPE* Release)(ICoreWebView2Controller2* This);
    HRESULT(STDMETHODCALLTYPE* get_IsVisible)(ICoreWebView2Controller2* This, BOOL* isVisible);
    HRESULT(STDMETHODCALLTYPE* put_IsVisible)(ICoreWebView2Controller2* This, BOOL isVisible);
    HRESULT(STDMETHODCALLTYPE* get_Bounds)(ICoreWebView2Controller2* This, RECT* bounds);
    HRESULT(STDMETHODCALLTYPE* put_Bounds)(ICoreWebView2Controller2* This, RECT bounds);
    HRESULT(STDMETHODCALLTYPE* get_ZoomFactor)(ICoreWebView2Controller2* This, double* zoomFactor);
    HRESULT(STDMETHODCALLTYPE* put_ZoomFactor)(ICoreWebView2Controller2* This, double zoomFactor);
    HRESULT(STDMETHODCALLTYPE* add_ZoomFactorChanged)(ICoreWebView2Controller2* This, void* handler,
                                                      EventRegistrationToken* token);
    HRESULT(STDMETHODCALLTYPE* remove_ZoomFactorChanged)(ICoreWebView2Controller2* This,
                                                         EventRegistrationToken token);
    HRESULT(STDMETHODCALLTYPE* SetBoundsAndZoomFactor)(ICoreWebView2Controller2* This, RECT bounds, double zoomFactor);
    HRESULT(STDMETHODCALLTYPE* MoveFocus)(ICoreWebView2Controller2* This, COREWEBVIEW2_MOVE_FOCUS_REASON reason);
    HRESULT(STDMETHODCALLTYPE* add_MoveFocusRequested)(ICoreWebView2Controller2* This, void* handler,
                                                         EventRegistrationToken* token);
    HRESULT(STDMETHODCALLTYPE* remove_MoveFocusRequested)(ICoreWebView2Controller2* This,
                                                            EventRegistrationToken token);
    HRESULT(STDMETHODCALLTYPE* add_GotFocus)(ICoreWebView2Controller2* This,
                                             ICoreWebView2FocusChangedEventHandler* handler,
                                             EventRegistrationToken* token);
    HRESULT(STDMETHODCALLTYPE* remove_GotFocus)(ICoreWebView2Controller2* This, EventRegistrationToken token);
    HRESULT(STDMETHODCALLTYPE* add_LostFocus)(ICoreWebView2Controller2* This,
                                              ICoreWebView2FocusChangedEventHandler* handler,
                                              EventRegistrationToken* token);
    HRESULT(STDMETHODCALLTYPE* remove_LostFocus)(ICoreWebView2Controller2* This, EventRegistrationToken token);
    HRESULT(STDMETHODCALLTYPE* add_AcceleratorKeyPressed)(
            ICoreWebView2Controller2* This, ICoreWebView2AcceleratorKeyPressedEventHandler* handler,
            EventRegistrationToken* token);
    HRESULT(STDMETHODCALLTYPE* remove_AcceleratorKeyPressed)(ICoreWebView2Controller2* This,
                                                             EventRegistrationToken token);
    HRESULT(STDMETHODCALLTYPE* get_ParentWindow)(ICoreWebView2Controller2* This, HWND* parentWindow);
    HRESULT(STDMETHODCALLTYPE* put_ParentWindow)(ICoreWebView2Controller2* This, HWND parentWindow);
    HRESULT(STDMETHODCALLTYPE* NotifyParentWindowPositionChanged)(ICoreWebView2Controller2* This);
    HRESULT(STDMETHODCALLTYPE* Close)(ICoreWebView2Controller2* This);
    HRESULT(STDMETHODCALLTYPE* get_CoreWebView2)(ICoreWebView2Controller2* This, ICoreWebView2** coreWebView2);
    HRESULT(STDMETHODCALLTYPE* get_DefaultBackgroundColor)(ICoreWebView2Controller2* This, CoreWebView2Color* value);
    HRESULT(STDMETHODCALLTYPE* put_DefaultBackgroundColor)(ICoreWebView2Controller2* This, CoreWebView2Color value);
};
struct ICoreWebView2Controller {
    const ICoreWebView2Controller2Vtbl* lpVtbl;
};
struct ICoreWebView2Controller2 {
    const ICoreWebView2Controller2Vtbl* lpVtbl;
};

struct ICoreWebView2CompositionControllerVtbl {
    HRESULT(STDMETHODCALLTYPE* QueryInterface)(ICoreWebView2CompositionController* This, REFIID riid, void** ppv);
    ULONG(STDMETHODCALLTYPE* AddRef)(ICoreWebView2CompositionController* This);
    ULONG(STDMETHODCALLTYPE* Release)(ICoreWebView2CompositionController* This);
    HRESULT(STDMETHODCALLTYPE* get_RootVisualTarget)(ICoreWebView2CompositionController* This, IUnknown** target);
    HRESULT(STDMETHODCALLTYPE* put_RootVisualTarget)(ICoreWebView2CompositionController* This, IUnknown* target);
    HRESULT(STDMETHODCALLTYPE* SendMouseInput)(ICoreWebView2CompositionController* This,
                                               COREWEBVIEW2_MOUSE_EVENT_KIND eventKind,
                                               COREWEBVIEW2_MOUSE_EVENT_VIRTUAL_KEYS virtualKeys, UINT32 mouseData,
                                               POINT point);
    HRESULT(STDMETHODCALLTYPE* SendPointerInput)(ICoreWebView2CompositionController* This, int eventKind,
                                                 void* pointerInfo);
    HRESULT(STDMETHODCALLTYPE* get_Cursor)(ICoreWebView2CompositionController* This, HCURSOR* cursor);
    HRESULT(STDMETHODCALLTYPE* get_SystemCursorId)(ICoreWebView2CompositionController* This, UINT32* systemCursorId);
    HRESULT(STDMETHODCALLTYPE* add_CursorChanged)(ICoreWebView2CompositionController* This, void* handler,
                                                  EventRegistrationToken* token);
    HRESULT(STDMETHODCALLTYPE* remove_CursorChanged)(ICoreWebView2CompositionController* This,
                                                     EventRegistrationToken token);
};
struct ICoreWebView2CompositionController {
    const ICoreWebView2CompositionControllerVtbl* lpVtbl;
};

struct ICoreWebView2SettingsVtbl {
    HRESULT(STDMETHODCALLTYPE* QueryInterface)(ICoreWebView2Settings* This, REFIID riid, void** ppv);
    ULONG(STDMETHODCALLTYPE* AddRef)(ICoreWebView2Settings* This);
    ULONG(STDMETHODCALLTYPE* Release)(ICoreWebView2Settings* This);
    HRESULT(STDMETHODCALLTYPE* get_IsScriptEnabled)(ICoreWebView2Settings* This, BOOL* isScriptEnabled);
    HRESULT(STDMETHODCALLTYPE* put_IsScriptEnabled)(ICoreWebView2Settings* This, BOOL isScriptEnabled);
    HRESULT(STDMETHODCALLTYPE* get_IsWebMessageEnabled)(ICoreWebView2Settings* This, BOOL* isWebMessageEnabled);
    HRESULT(STDMETHODCALLTYPE* put_IsWebMessageEnabled)(ICoreWebView2Settings* This, BOOL isWebMessageEnabled);
    HRESULT(STDMETHODCALLTYPE* get_AreDefaultScriptDialogsEnabled)(ICoreWebView2Settings* This, BOOL* enabled);
    HRESULT(STDMETHODCALLTYPE* put_AreDefaultScriptDialogsEnabled)(ICoreWebView2Settings* This, BOOL enabled);
    HRESULT(STDMETHODCALLTYPE* get_IsStatusBarEnabled)(ICoreWebView2Settings* This, BOOL* enabled);
    HRESULT(STDMETHODCALLTYPE* put_IsStatusBarEnabled)(ICoreWebView2Settings* This, BOOL enabled);
    HRESULT(STDMETHODCALLTYPE* get_AreDevToolsEnabled)(ICoreWebView2Settings* This, BOOL* enabled);
    HRESULT(STDMETHODCALLTYPE* put_AreDevToolsEnabled)(ICoreWebView2Settings* This, BOOL enabled);
    HRESULT(STDMETHODCALLTYPE* get_AreDefaultContextMenusEnabled)(ICoreWebView2Settings* This, BOOL* enabled);
    HRESULT(STDMETHODCALLTYPE* put_AreDefaultContextMenusEnabled)(ICoreWebView2Settings* This, BOOL enabled);
    HRESULT(STDMETHODCALLTYPE* get_AreHostObjectsAllowed)(ICoreWebView2Settings* This, BOOL* allowed);
    HRESULT(STDMETHODCALLTYPE* put_AreHostObjectsAllowed)(ICoreWebView2Settings* This, BOOL allowed);
    HRESULT(STDMETHODCALLTYPE* get_IsZoomControlEnabled)(ICoreWebView2Settings* This, BOOL* enabled);
    HRESULT(STDMETHODCALLTYPE* put_IsZoomControlEnabled)(ICoreWebView2Settings* This, BOOL enabled);
    HRESULT(STDMETHODCALLTYPE* get_IsBuiltInErrorPageEnabled)(ICoreWebView2Settings* This, BOOL* enabled);
    HRESULT(STDMETHODCALLTYPE* put_IsBuiltInErrorPageEnabled)(ICoreWebView2Settings* This, BOOL enabled);
};
struct ICoreWebView2Settings {
    const ICoreWebView2SettingsVtbl* lpVtbl;
};

struct ICoreWebView2Vtbl {
    HRESULT(STDMETHODCALLTYPE* QueryInterface)(ICoreWebView2* This, REFIID riid, void** ppv);
    ULONG(STDMETHODCALLTYPE* AddRef)(ICoreWebView2* This);
    ULONG(STDMETHODCALLTYPE* Release)(ICoreWebView2* This);
    HRESULT(STDMETHODCALLTYPE* get_Settings)(ICoreWebView2* This, ICoreWebView2Settings** settings);  // 3
    HRESULT(STDMETHODCALLTYPE* get_Source)(ICoreWebView2* This, LPWSTR* uri);                          // 4
    HRESULT(STDMETHODCALLTYPE* Navigate)(ICoreWebView2* This, LPCWSTR uri);                            // 5
    HRESULT(STDMETHODCALLTYPE* NavigateToString)(ICoreWebView2* This, LPCWSTR htmlContent);            // 6
    HRESULT(STDMETHODCALLTYPE* add_NavigationStarting)(ICoreWebView2* This, void* h, EventRegistrationToken* t);    // 7
    HRESULT(STDMETHODCALLTYPE* remove_NavigationStarting)(ICoreWebView2* This, EventRegistrationToken t);           // 8
    HRESULT(STDMETHODCALLTYPE* add_ContentLoading)(ICoreWebView2* This, void* h, EventRegistrationToken* t);        // 9
    HRESULT(STDMETHODCALLTYPE* remove_ContentLoading)(ICoreWebView2* This, EventRegistrationToken t);               // 10
    HRESULT(STDMETHODCALLTYPE* add_SourceChanged)(ICoreWebView2* This, void* h, EventRegistrationToken* t);         // 11
    HRESULT(STDMETHODCALLTYPE* remove_SourceChanged)(ICoreWebView2* This, EventRegistrationToken t);                // 12
    HRESULT(STDMETHODCALLTYPE* add_HistoryChanged)(ICoreWebView2* This, void* h, EventRegistrationToken* t);        // 13
    HRESULT(STDMETHODCALLTYPE* remove_HistoryChanged)(ICoreWebView2* This, EventRegistrationToken t);               // 14
    HRESULT(STDMETHODCALLTYPE* add_NavigationCompleted)(ICoreWebView2* This, void* h, EventRegistrationToken* t);   // 15
    HRESULT(STDMETHODCALLTYPE* remove_NavigationCompleted)(ICoreWebView2* This, EventRegistrationToken t);          // 16
    HRESULT(STDMETHODCALLTYPE* add_FrameNavigationStarting)(ICoreWebView2* This, void* h, EventRegistrationToken* t); // 17
    HRESULT(STDMETHODCALLTYPE* remove_FrameNavigationStarting)(ICoreWebView2* This, EventRegistrationToken t);      // 18
    HRESULT(STDMETHODCALLTYPE* add_FrameNavigationCompleted)(ICoreWebView2* This, void* h, EventRegistrationToken* t);// 19
    HRESULT(STDMETHODCALLTYPE* remove_FrameNavigationCompleted)(ICoreWebView2* This, EventRegistrationToken t);     // 20
    HRESULT(STDMETHODCALLTYPE* add_ScriptDialogOpening)(ICoreWebView2* This, void* h, EventRegistrationToken* t);   // 21
    HRESULT(STDMETHODCALLTYPE* remove_ScriptDialogOpening)(ICoreWebView2* This, EventRegistrationToken t);          // 22
    HRESULT(STDMETHODCALLTYPE* add_PermissionRequested)(ICoreWebView2* This, void* h, EventRegistrationToken* t);   // 23
    HRESULT(STDMETHODCALLTYPE* remove_PermissionRequested)(ICoreWebView2* This, EventRegistrationToken t);          // 24
    HRESULT(STDMETHODCALLTYPE* add_ProcessFailed)(ICoreWebView2* This, void* h, EventRegistrationToken* t);         // 25
    HRESULT(STDMETHODCALLTYPE* remove_ProcessFailed)(ICoreWebView2* This, EventRegistrationToken t);                // 26
    HRESULT(STDMETHODCALLTYPE* AddScriptToExecuteOnDocumentCreated)(
            ICoreWebView2* This, LPCWSTR javaScript,
            ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler* handler);                              // 27
    HRESULT(STDMETHODCALLTYPE* RemoveScriptToExecuteOnDocumentCreated)(ICoreWebView2* This, LPCWSTR id);          // 28
    HRESULT(STDMETHODCALLTYPE* ExecuteScript)(ICoreWebView2* This, LPCWSTR javaScript, void* handler);              // 29
    HRESULT(STDMETHODCALLTYPE* CapturePreview)(ICoreWebView2* This, int fmt, IStream* s, void* h);                // 30
    HRESULT(STDMETHODCALLTYPE* Reload)(ICoreWebView2* This);                                                        // 31
    HRESULT(STDMETHODCALLTYPE* PostWebMessageAsJson)(ICoreWebView2* This, LPCWSTR webMessageAsJson);                // 32
    HRESULT(STDMETHODCALLTYPE* PostWebMessageAsString)(ICoreWebView2* This, LPCWSTR webMessageAsString);            // 33
    HRESULT(STDMETHODCALLTYPE* add_WebMessageReceived)(ICoreWebView2* This,
                                                       ICoreWebView2WebMessageReceivedEventHandler* handler,
                                                       EventRegistrationToken* token);                              // 34
    HRESULT(STDMETHODCALLTYPE* remove_WebMessageReceived)(ICoreWebView2* This, EventRegistrationToken token);       // 35
    HRESULT(STDMETHODCALLTYPE* CallDevToolsProtocolMethod)(ICoreWebView2* This, LPCWSTR m, LPCWSTR p, void* h);    // 36
    HRESULT(STDMETHODCALLTYPE* get_BrowserProcessId)(ICoreWebView2* This, UINT32* value);                           // 37
    HRESULT(STDMETHODCALLTYPE* get_CanGoBack)(ICoreWebView2* This, BOOL* canGoBack);                                // 38
    HRESULT(STDMETHODCALLTYPE* get_CanGoForward)(ICoreWebView2* This, BOOL* canGoForward);                          // 39
    HRESULT(STDMETHODCALLTYPE* GoBack)(ICoreWebView2* This);                                                        // 40
    HRESULT(STDMETHODCALLTYPE* GoForward)(ICoreWebView2* This);                                                     // 41
    HRESULT(STDMETHODCALLTYPE* GetDevToolsProtocolEventReceiver)(ICoreWebView2* This, LPCWSTR n, void** r);         // 42
    HRESULT(STDMETHODCALLTYPE* Stop)(ICoreWebView2* This);                                                          // 43
    HRESULT(STDMETHODCALLTYPE* add_NewWindowRequested)(ICoreWebView2* This, void* h, EventRegistrationToken* t);    // 44
    HRESULT(STDMETHODCALLTYPE* remove_NewWindowRequested)(ICoreWebView2* This, EventRegistrationToken t);           // 45
    HRESULT(STDMETHODCALLTYPE* add_DocumentTitleChanged)(ICoreWebView2* This, void* h, EventRegistrationToken* t);  // 46
    HRESULT(STDMETHODCALLTYPE* remove_DocumentTitleChanged)(ICoreWebView2* This, EventRegistrationToken t);         // 47
    HRESULT(STDMETHODCALLTYPE* get_DocumentTitle)(ICoreWebView2* This, LPWSTR* title);                              // 48
    HRESULT(STDMETHODCALLTYPE* AddHostObjectToScript)(ICoreWebView2* This, LPCWSTR name, VARIANT* object);          // 49
    HRESULT(STDMETHODCALLTYPE* RemoveHostObjectFromScript)(ICoreWebView2* This, LPCWSTR name);                      // 50
    HRESULT(STDMETHODCALLTYPE* OpenDevToolsWindow)(ICoreWebView2* This);                                            // 51
    HRESULT(STDMETHODCALLTYPE* add_ContainsFullScreenElementChanged)(ICoreWebView2* This, void* h, EventRegistrationToken* t);    // 52
    HRESULT(STDMETHODCALLTYPE* remove_ContainsFullScreenElementChanged)(ICoreWebView2* This, EventRegistrationToken t);           // 53
    HRESULT(STDMETHODCALLTYPE* get_ContainsFullScreenElement)(ICoreWebView2* This, BOOL* v);                        // 54
    HRESULT(STDMETHODCALLTYPE* add_WebResourceRequested)(ICoreWebView2* This,
                                                         ICoreWebView2WebResourceRequestedEventHandler* handler,
                                                         EventRegistrationToken* token);                            // 55
    HRESULT(STDMETHODCALLTYPE* remove_WebResourceRequested)(ICoreWebView2* This, EventRegistrationToken token);     // 56
    HRESULT(STDMETHODCALLTYPE* AddWebResourceRequestedFilter)(ICoreWebView2* This, LPCWSTR uri,
                                                              COREWEBVIEW2_WEB_RESOURCE_CONTEXT resourceContext);   // 57
    HRESULT(STDMETHODCALLTYPE* RemoveWebResourceRequestedFilter)(ICoreWebView2* This, LPCWSTR uri,
                                                                 COREWEBVIEW2_WEB_RESOURCE_CONTEXT resourceContext);// 58
    HRESULT(STDMETHODCALLTYPE* add_WindowCloseRequested)(ICoreWebView2* This, void* h, EventRegistrationToken* t);  // 59
    HRESULT(STDMETHODCALLTYPE* remove_WindowCloseRequested)(ICoreWebView2* This, EventRegistrationToken t);         // 60
};
struct ICoreWebView2 {
    const ICoreWebView2Vtbl* lpVtbl;
};

struct ICoreWebView2HttpRequestHeadersVtbl {
    HRESULT(STDMETHODCALLTYPE* QueryInterface)(ICoreWebView2HttpRequestHeaders* This, REFIID riid, void** ppv);
    ULONG(STDMETHODCALLTYPE* AddRef)(ICoreWebView2HttpRequestHeaders* This);
    ULONG(STDMETHODCALLTYPE* Release)(ICoreWebView2HttpRequestHeaders* This);
    HRESULT(STDMETHODCALLTYPE* GetHeader)(ICoreWebView2HttpRequestHeaders* This, LPCWSTR name, LPWSTR* value);
    HRESULT(STDMETHODCALLTYPE* GetHeaders)(ICoreWebView2HttpRequestHeaders* This, LPCWSTR name, void** value);
    HRESULT(STDMETHODCALLTYPE* Contains)(ICoreWebView2HttpRequestHeaders* This, LPCWSTR name, BOOL* value);
    HRESULT(STDMETHODCALLTYPE* SetHeader)(ICoreWebView2HttpRequestHeaders* This, LPCWSTR name, LPCWSTR value);
    HRESULT(STDMETHODCALLTYPE* RemoveHeader)(ICoreWebView2HttpRequestHeaders* This, LPCWSTR name);
    HRESULT(STDMETHODCALLTYPE* GetIterator)(ICoreWebView2HttpRequestHeaders* This, void** value);
};
struct ICoreWebView2HttpRequestHeaders {
    const ICoreWebView2HttpRequestHeadersVtbl* lpVtbl;
};

struct ICoreWebView2WebResourceRequestVtbl {
    HRESULT(STDMETHODCALLTYPE* QueryInterface)(ICoreWebView2WebResourceRequest* This, REFIID riid, void** ppv);
    ULONG(STDMETHODCALLTYPE* AddRef)(ICoreWebView2WebResourceRequest* This);
    ULONG(STDMETHODCALLTYPE* Release)(ICoreWebView2WebResourceRequest* This);
    HRESULT(STDMETHODCALLTYPE* get_Uri)(ICoreWebView2WebResourceRequest* This, LPWSTR* uri);
    HRESULT(STDMETHODCALLTYPE* put_Uri)(ICoreWebView2WebResourceRequest* This, LPCWSTR uri);
    HRESULT(STDMETHODCALLTYPE* get_Method)(ICoreWebView2WebResourceRequest* This, LPWSTR* method);
    HRESULT(STDMETHODCALLTYPE* put_Method)(ICoreWebView2WebResourceRequest* This, LPCWSTR method);
    HRESULT(STDMETHODCALLTYPE* get_Content)(ICoreWebView2WebResourceRequest* This, IStream** content);
    HRESULT(STDMETHODCALLTYPE* put_Content)(ICoreWebView2WebResourceRequest* This, IStream* content);
    HRESULT(STDMETHODCALLTYPE* get_Headers)(ICoreWebView2WebResourceRequest* This,
                                            ICoreWebView2HttpRequestHeaders** headers);
};
struct ICoreWebView2WebResourceRequest {
    const ICoreWebView2WebResourceRequestVtbl* lpVtbl;
};

struct ICoreWebView2WebResourceResponseVtbl {
    HRESULT(STDMETHODCALLTYPE* QueryInterface)(ICoreWebView2WebResourceResponse* This, REFIID riid, void** ppv);
    ULONG(STDMETHODCALLTYPE* AddRef)(ICoreWebView2WebResourceResponse* This);
    ULONG(STDMETHODCALLTYPE* Release)(ICoreWebView2WebResourceResponse* This);
    HRESULT(STDMETHODCALLTYPE* get_Content)(ICoreWebView2WebResourceResponse* This, IStream** content);
    HRESULT(STDMETHODCALLTYPE* put_Content)(ICoreWebView2WebResourceResponse* This, IStream* content);
    HRESULT(STDMETHODCALLTYPE* get_Headers)(ICoreWebView2WebResourceResponse* This, void** headers);
    HRESULT(STDMETHODCALLTYPE* get_StatusCode)(ICoreWebView2WebResourceResponse* This, int* statusCode);
    HRESULT(STDMETHODCALLTYPE* put_StatusCode)(ICoreWebView2WebResourceResponse* This, int statusCode);
    HRESULT(STDMETHODCALLTYPE* get_ReasonPhrase)(ICoreWebView2WebResourceResponse* This, LPWSTR* reasonPhrase);
    HRESULT(STDMETHODCALLTYPE* put_ReasonPhrase)(ICoreWebView2WebResourceResponse* This, LPCWSTR reasonPhrase);
};
struct ICoreWebView2WebResourceResponse {
    const ICoreWebView2WebResourceResponseVtbl* lpVtbl;
};

struct ICoreWebView2WebResourceRequestedEventArgsVtbl {
    HRESULT(STDMETHODCALLTYPE* QueryInterface)(ICoreWebView2WebResourceRequestedEventArgs* This, REFIID riid,
                                               void** ppv);
    ULONG(STDMETHODCALLTYPE* AddRef)(ICoreWebView2WebResourceRequestedEventArgs* This);
    ULONG(STDMETHODCALLTYPE* Release)(ICoreWebView2WebResourceRequestedEventArgs* This);
    HRESULT(STDMETHODCALLTYPE* get_Request)(ICoreWebView2WebResourceRequestedEventArgs* This,
                                            ICoreWebView2WebResourceRequest** request);
    HRESULT(STDMETHODCALLTYPE* get_Response)(ICoreWebView2WebResourceRequestedEventArgs* This,
                                             ICoreWebView2WebResourceResponse** response);
    HRESULT(STDMETHODCALLTYPE* put_Response)(ICoreWebView2WebResourceRequestedEventArgs* This,
                                             ICoreWebView2WebResourceResponse* response);
    HRESULT(STDMETHODCALLTYPE* GetDeferral)(ICoreWebView2WebResourceRequestedEventArgs* This, void** deferral);
    HRESULT(STDMETHODCALLTYPE* get_ResourceContext)(ICoreWebView2WebResourceRequestedEventArgs* This,
                                                    COREWEBVIEW2_WEB_RESOURCE_CONTEXT* context);
};
struct ICoreWebView2WebResourceRequestedEventArgs {
    const ICoreWebView2WebResourceRequestedEventArgsVtbl* lpVtbl;
};

struct ICoreWebView2WebMessageReceivedEventArgsVtbl {
    HRESULT(STDMETHODCALLTYPE* QueryInterface)(ICoreWebView2WebMessageReceivedEventArgs* This, REFIID riid,
                                               void** ppv);
    ULONG(STDMETHODCALLTYPE* AddRef)(ICoreWebView2WebMessageReceivedEventArgs* This);
    ULONG(STDMETHODCALLTYPE* Release)(ICoreWebView2WebMessageReceivedEventArgs* This);
    HRESULT(STDMETHODCALLTYPE* get_Source)(ICoreWebView2WebMessageReceivedEventArgs* This, LPWSTR* value);
    HRESULT(STDMETHODCALLTYPE* get_WebMessageAsJson)(ICoreWebView2WebMessageReceivedEventArgs* This, LPWSTR* value);
    HRESULT(STDMETHODCALLTYPE* TryGetWebMessageAsString)(ICoreWebView2WebMessageReceivedEventArgs* This,
                                                         LPWSTR* value);
};
struct ICoreWebView2WebMessageReceivedEventArgs {
    const ICoreWebView2WebMessageReceivedEventArgsVtbl* lpVtbl;
};

struct ICoreWebView2AcceleratorKeyPressedEventArgsVtbl {
    HRESULT(STDMETHODCALLTYPE* QueryInterface)(ICoreWebView2AcceleratorKeyPressedEventArgs* This, REFIID riid,
                                               void** ppv);
    ULONG(STDMETHODCALLTYPE* AddRef)(ICoreWebView2AcceleratorKeyPressedEventArgs* This);
    ULONG(STDMETHODCALLTYPE* Release)(ICoreWebView2AcceleratorKeyPressedEventArgs* This);
    HRESULT(STDMETHODCALLTYPE* get_KeyEventKind)(ICoreWebView2AcceleratorKeyPressedEventArgs* This,
                                                 COREWEBVIEW2_KEY_EVENT_KIND* keyEventKind);
    HRESULT(STDMETHODCALLTYPE* get_VirtualKey)(ICoreWebView2AcceleratorKeyPressedEventArgs* This, UINT* virtualKey);
    HRESULT(STDMETHODCALLTYPE* get_KeyEventLParam)(ICoreWebView2AcceleratorKeyPressedEventArgs* This, INT* lParam);
    HRESULT(STDMETHODCALLTYPE* get_PhysicalKeyStatus)(ICoreWebView2AcceleratorKeyPressedEventArgs* This,
                                                      CoreWebView2PhysicalKeyStatus* physicalKeyStatus);
    HRESULT(STDMETHODCALLTYPE* get_Handled)(ICoreWebView2AcceleratorKeyPressedEventArgs* This, BOOL* handled);
    HRESULT(STDMETHODCALLTYPE* put_Handled)(ICoreWebView2AcceleratorKeyPressedEventArgs* This, BOOL handled);
};
struct ICoreWebView2AcceleratorKeyPressedEventArgs {
    const ICoreWebView2AcceleratorKeyPressedEventArgsVtbl* lpVtbl;
};

// --- Handler interfaces ---

struct ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandlerVtbl {
    HRESULT(STDMETHODCALLTYPE* QueryInterface)(ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler* This,
                                               REFIID riid, void** ppv);
    ULONG(STDMETHODCALLTYPE* AddRef)(ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler* This);
    ULONG(STDMETHODCALLTYPE* Release)(ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler* This);
    HRESULT(STDMETHODCALLTYPE* Invoke)(ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler* This,
                                       HRESULT errorCode, ICoreWebView2Environment* result);
};
struct ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler {
    const ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandlerVtbl* lpVtbl;
};

struct ICoreWebView2CreateCoreWebView2CompositionControllerCompletedHandlerVtbl {
    HRESULT(STDMETHODCALLTYPE* QueryInterface)(
            ICoreWebView2CreateCoreWebView2CompositionControllerCompletedHandler* This, REFIID riid, void** ppv);
    ULONG(STDMETHODCALLTYPE* AddRef)(ICoreWebView2CreateCoreWebView2CompositionControllerCompletedHandler* This);
    ULONG(STDMETHODCALLTYPE* Release)(ICoreWebView2CreateCoreWebView2CompositionControllerCompletedHandler* This);
    HRESULT(STDMETHODCALLTYPE* Invoke)(ICoreWebView2CreateCoreWebView2CompositionControllerCompletedHandler* This,
                                       HRESULT errorCode, ICoreWebView2CompositionController* result);
};
struct ICoreWebView2CreateCoreWebView2CompositionControllerCompletedHandler {
    const ICoreWebView2CreateCoreWebView2CompositionControllerCompletedHandlerVtbl* lpVtbl;
};

struct ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandlerVtbl {
    HRESULT(STDMETHODCALLTYPE* QueryInterface)(ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler* This,
                                               REFIID riid, void** ppv);
    ULONG(STDMETHODCALLTYPE* AddRef)(ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler* This);
    ULONG(STDMETHODCALLTYPE* Release)(ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler* This);
    HRESULT(STDMETHODCALLTYPE* Invoke)(ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler* This,
                                       HRESULT errorCode, LPCWSTR result);
};
struct ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler {
    const ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandlerVtbl* lpVtbl;
};

struct ICoreWebView2WebResourceRequestedEventHandlerVtbl {
    HRESULT(STDMETHODCALLTYPE* QueryInterface)(ICoreWebView2WebResourceRequestedEventHandler* This, REFIID riid,
                                               void** ppv);
    ULONG(STDMETHODCALLTYPE* AddRef)(ICoreWebView2WebResourceRequestedEventHandler* This);
    ULONG(STDMETHODCALLTYPE* Release)(ICoreWebView2WebResourceRequestedEventHandler* This);
    HRESULT(STDMETHODCALLTYPE* Invoke)(ICoreWebView2WebResourceRequestedEventHandler* This, ICoreWebView2* sender,
                                       ICoreWebView2WebResourceRequestedEventArgs* args);
};
struct ICoreWebView2WebResourceRequestedEventHandler {
    const ICoreWebView2WebResourceRequestedEventHandlerVtbl* lpVtbl;
};

struct ICoreWebView2WebMessageReceivedEventHandlerVtbl {
    HRESULT(STDMETHODCALLTYPE* QueryInterface)(ICoreWebView2WebMessageReceivedEventHandler* This, REFIID riid,
                                               void** ppv);
    ULONG(STDMETHODCALLTYPE* AddRef)(ICoreWebView2WebMessageReceivedEventHandler* This);
    ULONG(STDMETHODCALLTYPE* Release)(ICoreWebView2WebMessageReceivedEventHandler* This);
    HRESULT(STDMETHODCALLTYPE* Invoke)(ICoreWebView2WebMessageReceivedEventHandler* This, ICoreWebView2* sender,
                                       ICoreWebView2WebMessageReceivedEventArgs* args);
};
struct ICoreWebView2WebMessageReceivedEventHandler {
    const ICoreWebView2WebMessageReceivedEventHandlerVtbl* lpVtbl;
};

struct ICoreWebView2AcceleratorKeyPressedEventHandlerVtbl {
    HRESULT(STDMETHODCALLTYPE* QueryInterface)(ICoreWebView2AcceleratorKeyPressedEventHandler* This, REFIID riid,
                                               void** ppv);
    ULONG(STDMETHODCALLTYPE* AddRef)(ICoreWebView2AcceleratorKeyPressedEventHandler* This);
    ULONG(STDMETHODCALLTYPE* Release)(ICoreWebView2AcceleratorKeyPressedEventHandler* This);
    HRESULT(STDMETHODCALLTYPE* Invoke)(ICoreWebView2AcceleratorKeyPressedEventHandler* This,
                                       ICoreWebView2Controller* sender,
                                       ICoreWebView2AcceleratorKeyPressedEventArgs* args);
};
struct ICoreWebView2AcceleratorKeyPressedEventHandler {
    const ICoreWebView2AcceleratorKeyPressedEventHandlerVtbl* lpVtbl;
};

struct ICoreWebView2FocusChangedEventHandlerVtbl {
    HRESULT(STDMETHODCALLTYPE* QueryInterface)(ICoreWebView2FocusChangedEventHandler* This, REFIID riid, void** ppv);
    ULONG(STDMETHODCALLTYPE* AddRef)(ICoreWebView2FocusChangedEventHandler* This);
    ULONG(STDMETHODCALLTYPE* Release)(ICoreWebView2FocusChangedEventHandler* This);
    HRESULT(STDMETHODCALLTYPE* Invoke)(ICoreWebView2FocusChangedEventHandler* This, ICoreWebView2Controller* sender,
                                       IUnknown* args);
};
struct ICoreWebView2FocusChangedEventHandler {
    const ICoreWebView2FocusChangedEventHandlerVtbl* lpVtbl;
};

}  // namespace srb::webview::wv2

#endif  // _WIN32
