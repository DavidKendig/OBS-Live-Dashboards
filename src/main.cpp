// SPDX-FileCopyrightText: 2026 David Kendig
// SPDX-License-Identifier: AGPL-3.0-only
#include "server.h"
#include "mcp.h"
#include <windows.h>
#include <dwmapi.h>
#include <mfapi.h>
#include <wrl.h>
#include <WebView2.h>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <algorithm>

using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;
namespace fs = std::filesystem;
namespace {
constexpr auto windowClass = L"OBSLiveDashboard.Desktop";
ComPtr<ICoreWebView2Controller> controller;

void check(HRESULT hr, const char* message) {
    if (FAILED(hr)) throw std::runtime_error(message);
}
void resize(HWND window) {
    if (!controller) return;
    RECT bounds{};
    GetClientRect(window, &bounds);
    controller->put_Bounds(bounds);
}
LRESULT CALLBACK events(HWND window, UINT msg, WPARAM w, LPARAM l) {
    switch (msg) {
        case WM_GETMINMAXINFO: {
            auto info = reinterpret_cast<MINMAXINFO*>(l);
            const auto dpi = GetDpiForWindow(window);
            info->ptMinTrackSize = {MulDiv(840,dpi,96), MulDiv(560,dpi,96)};
            return 0;
        }
        case WM_DPICHANGED: {
            auto box = reinterpret_cast<RECT*>(l);
            SetWindowPos(window,nullptr, box->left, box->top, box->right-box->left,
                         box->bottom-box->top, SWP_NOACTIVATE | SWP_NOZORDER);
            return 0;
        }
        case WM_SIZE:
            if (controller) controller->put_IsVisible(w != SIZE_MINIMIZED);
            if (w != SIZE_MINIMIZED) resize(window);
            return 0;
        case WM_SETFOCUS:
            if (controller) controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
            return 0;
        case WM_DESTROY:
            if (controller) controller->Close();
            controller.Reset();
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(window,msg,w,l);
}

HRESULT webError(HWND window) {
    MessageBoxW(window,L"Install or repair Microsoft Edge WebView2 Runtime to open the dashboard.",
                L"OBS Live Dashboard",MB_OK | MB_ICONERROR);
    PostMessage(window, WM_CLOSE, 0, 0);
    return S_OK;
}

int desktop(HINSTANCE app, const std::wstring& url) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    WNDCLASSW wc{};
    wc.hInstance = app;
    wc.lpszClassName = windowClass;
    wc.lpfnWndProc = events;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(app, MAKEINTRESOURCEW(101));
    if (!wc.hIcon) wc.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    wc.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    RegisterClassW(&wc);
    RECT area{};
    SystemParametersInfoW(SPI_GETWORKAREA,0,&area,0);
    int dpi = GetDpiForSystem();
    int width = std::min<int>(area.right-area.left, MulDiv(1280,dpi,96));
    int height = std::min<int>(area.bottom-area.top, MulDiv(810,dpi,96));
    auto window = CreateWindowW(windowClass,L"OBS Live Dashboard",WS_OVERLAPPEDWINDOW,
        (area.left+area.right-width)/2, (area.top+area.bottom-height)/2,
        width,height,nullptr,nullptr,app,nullptr);
    if (!window) throw std::runtime_error("Cannot create OBS Live Dashboard window.");
    BOOL dark = TRUE;
    DwmSetWindowAttribute(window,DWMWA_USE_IMMERSIVE_DARK_MODE,&dark,sizeof dark);
    ShowWindow(window,SW_SHOWNORMAL);
    const auto profile = fs::absolute(".local/webview");
    auto ready = Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
        [window,url](HRESULT result, ICoreWebView2Controller* control) -> HRESULT {
            if (FAILED(result) || !control) return webError(window);
            controller = control;
            ComPtr<ICoreWebView2> browser;
            if (FAILED(control->get_CoreWebView2(&browser))) return webError(window);
            ComPtr<ICoreWebView2Settings> settings;
            if (SUCCEEDED(browser->get_Settings(&settings))) {
                settings->put_AreDefaultContextMenusEnabled(FALSE);
                settings->put_IsStatusBarEnabled(FALSE);
                settings->put_AreDevToolsEnabled(FALSE);
                settings->put_IsZoomControlEnabled(FALSE);
            }
            EventRegistrationToken registration{};
            browser->add_NavigationStarting(Callback<ICoreWebView2NavigationStartingEventHandler>(
                [url](ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs* args)->HRESULT {
                    LPWSTR uri = nullptr;
                    args->get_Uri(&uri);
                    if (!uri || url != uri) args->put_Cancel(TRUE);
                    CoTaskMemFree(uri);
                    return S_OK;
                }).Get(),&registration);
            resize(window);
            if (FAILED(browser->Navigate(url.c_str()))) return webError(window);
            return S_OK;
        });
    check(CreateCoreWebView2EnvironmentWithOptions(nullptr,profile.c_str(),nullptr,
        Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
            [window,ready](HRESULT result, ICoreWebView2Environment* env)->HRESULT {
                if (FAILED(result) || !env || FAILED(env->CreateCoreWebView2Controller(window,ready.Get())))
                    return webError(window);
                return S_OK;
            }).Get()),"Install Microsoft Edge WebView2 Runtime to open the dashboard.");
    MSG msg{};
    while (GetMessageW(&msg,nullptr,0,0)>0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return static_cast<int>(msg.wParam);
}
}

int WINAPI wWinMain(HINSTANCE app, HINSTANCE, LPWSTR cmd, int) {
    auto args = std::wstring_view(cmd);
    // Start-Process leaves a space after the arguments.
    while (args.ends_with(L' ')) args.remove_suffix(1);
    const bool test = args == L"--self-test" || args == L"--camera-test";
    int result = 1;
    bool com = false, mf = false;
    try {
        wchar_t path[32768]{};
        if (!GetModuleFileNameW(nullptr, path, static_cast<DWORD>(std::size(path))))
            throw std::runtime_error("Cannot locate OBS Live Dashboard.");
        fs::current_path(fs::path(path).parent_path());
        if (args == L"--mcp") return sc::serveMcp();
        fs::create_directories(".local");
        if (test) std::ofstream(".local/test.txt") << "OBS Live Dashboard checks\n";
        if (auto existing = FindWindowW(windowClass, nullptr); existing && !test) {
            if (IsIconic(existing)) ShowWindow(existing, SW_RESTORE);
            SetForegroundWindow(existing);
            return 0;
        }
        check(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED),"Cannot initialize Windows COM.");
        com = true;
        check(MFStartup(MF_VERSION),"Media Foundation is unavailable. Install the Windows Media Feature Pack.");
        mf = true;
        sc::Server server;
        if (test) {
            server.test(args == L"--camera-test");
            result = 0;
        } else result = desktop(app,server.studioUrl());
    } catch (const std::exception& e) {
        if (test) std::ofstream(".local/test.txt", std::ios::app) << "Failed: " << e.what() << "\n";
        else MessageBoxA(nullptr,e.what(),"OBS Live Dashboard",MB_OK | MB_ICONERROR);
    }
    if (mf) MFShutdown();
    if (com) CoUninitialize();
    return result;
}
