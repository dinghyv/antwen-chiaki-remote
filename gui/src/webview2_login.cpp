#include "webview2_login.h"

#ifdef _WIN32

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <objbase.h>
#include <WebView2.h>

#include <cstring>
#include <filesystem>
#include <functional>
#include <string>

namespace {

constexpr const wchar_t* kWindowClassName = L"ChiakiWebView2LoginWindow";
constexpr const char* kRedirectPrefix = "https://remoteplay.dl.playstation.net/remoteplay/redirect";
constexpr UINT WM_APP_CLOSE_LOGIN = WM_APP + 101;

using FnCreateCoreWebView2EnvWithOptions = HRESULT(STDAPICALLTYPE*)(
    PCWSTR browserExecutableFolder,
    PCWSTR userDataFolder,
    ICoreWebView2EnvironmentOptions* environmentOptions,
    ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler* environmentCreatedHandler);

HMODULE load_webview2_loader() {
    HMODULE mod = LoadLibraryW(L"WebView2Loader.dll");
    if (mod) return mod;

    wchar_t exe_path[MAX_PATH]{};
    DWORD n = GetModuleFileNameW(nullptr, exe_path, MAX_PATH);
    if (n > 0 && n < MAX_PATH) {
        std::filesystem::path p(exe_path);
        std::filesystem::path cand = p.parent_path() / L"WebView2Loader.dll";
        mod = LoadLibraryW(cand.c_str());
    }
    return mod;
}

std::wstring utf8_to_wide(const std::string& s) {
    if (s.empty()) return {};
    int needed = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (needed <= 0) return {};
    std::wstring out(static_cast<size_t>(needed), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), needed);
    return out;
}

std::string wide_to_utf8(const wchar_t* s) {
    if (!s || *s == L'\0') return {};
    int len = static_cast<int>(wcslen(s));
    int needed = WideCharToMultiByte(CP_UTF8, 0, s, len, nullptr, 0, nullptr, nullptr);
    if (needed <= 0) return {};
    std::string out(static_cast<size_t>(needed), '\0');
    WideCharToMultiByte(CP_UTF8, 0, s, len, out.data(), needed, nullptr, nullptr);
    return out;
}

template <typename Interface, typename Arg1, typename Arg2>
class ComCallback2 final : public Interface {
public:
    using Fn = std::function<HRESULT(Arg1, Arg2)>;
    ComCallback2(const IID& iid, Fn fn) : iid_(iid), fn_(std::move(fn)) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, iid_)) {
            *ppv = static_cast<Interface*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }

    ULONG STDMETHODCALLTYPE AddRef() override {
        return ++ref_;
    }

    ULONG STDMETHODCALLTYPE Release() override {
        ULONG r = --ref_;
        if (r == 0) delete this;
        return r;
    }

    HRESULT STDMETHODCALLTYPE Invoke(Arg1 a1, Arg2 a2) override {
        return fn_ ? fn_(a1, a2) : S_OK;
    }

private:
    IID iid_;
    std::atomic<ULONG> ref_{1};
    Fn fn_;
};

struct PopupState {
    HWND hwnd = nullptr;
    ICoreWebView2Controller* controller = nullptr;
    ICoreWebView2* webview = nullptr;
    bool finished = false;
    bool cancelled = false;
    std::string redirect_url;
    std::string npsso;
    std::string error;

    void close_now() {
        if (hwnd) {
            PostMessageW(hwnd, WM_APP_CLOSE_LOGIN, 0, 0);
        }
    }

    void handle_uri(const std::string& uri, ICoreWebView2NavigationStartingEventArgs* nav_args) {
        if (finished) return;
        if (uri.rfind(kRedirectPrefix, 0) != 0) return;

        if (nav_args) {
            nav_args->put_Cancel(TRUE);
        }
        finished = true;
        redirect_url = uri;

        if (webview) {
            ICoreWebView2_2* webview2 = nullptr;
            if (SUCCEEDED(webview->QueryInterface(IID_ICoreWebView2_2, reinterpret_cast<void**>(&webview2))) && webview2) {
                ICoreWebView2CookieManager* cookie_mgr = nullptr;
                if (SUCCEEDED(webview2->get_CookieManager(&cookie_mgr)) && cookie_mgr) {
                    auto* cookie_cb = new ComCallback2<
                        ICoreWebView2GetCookiesCompletedHandler,
                        HRESULT,
                        ICoreWebView2CookieList*>(
                        IID_ICoreWebView2GetCookiesCompletedHandler,
                        [this, cookie_mgr, webview2](HRESULT hr_cookies, ICoreWebView2CookieList* list) -> HRESULT {
                            if (SUCCEEDED(hr_cookies) && list) {
                                UINT count = 0;
                                if (SUCCEEDED(list->get_Count(&count))) {
                                    for (UINT i = 0; i < count; ++i) {
                                        ICoreWebView2Cookie* cookie = nullptr;
                                        if (SUCCEEDED(list->GetValueAtIndex(i, &cookie)) && cookie) {
                                            LPWSTR name_w = nullptr;
                                            if (SUCCEEDED(cookie->get_Name(&name_w)) && name_w) {
                                                if (wcscmp(name_w, L"npsso") == 0) {
                                                    LPWSTR val_w = nullptr;
                                                    if (SUCCEEDED(cookie->get_Value(&val_w)) && val_w) {
                                                        std::string v = wide_to_utf8(val_w);
                                                        if (!v.empty()) {
                                                            npsso = std::move(v);
                                                        }
                                                        CoTaskMemFree(val_w);
                                                    }
                                                }
                                                CoTaskMemFree(name_w);
                                            }
                                            cookie->Release();
                                        }
                                        if (!npsso.empty())
                                            break;
                                    }
                                }
                            }
                            cookie_mgr->Release();
                            webview2->Release();
                            close_now();
                            return S_OK;
                        });
                    HRESULT hg = cookie_mgr->GetCookies(L"https://ca.account.sony.com", cookie_cb);
                    cookie_cb->Release();
                    if (SUCCEEDED(hg)) {
                        return;
                    }
                    cookie_mgr->Release();
                }
                webview2->Release();
            }
        }
        close_now();
    }
};

LRESULT CALLBACK LoginWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto* state = reinterpret_cast<PopupState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
    case WM_SIZE:
        if (state && state->controller) {
            RECT bounds{};
            GetClientRect(hwnd, &bounds);
            state->controller->put_Bounds(bounds);
        }
        return 0;
    case WM_APP_CLOSE_LOGIN:
        DestroyWindow(hwnd);
        return 0;
    case WM_CLOSE:
        if (state && !state->finished) {
            state->cancelled = true;
        }
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    default:
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
}

}  // namespace

WebView2LoginSession::~WebView2LoginSession() {
    cancel();
}

bool WebView2LoginSession::start(const std::string& url,
                                 const std::string& user_data_dir,
                                 std::string& out_error) {
    if (running_.load()) {
        out_error = "WebView2 login window is already open";
        return false;
    }
    if (worker_.joinable()) {
        worker_.join();
    }
    {
        std::lock_guard<std::mutex> lock(mutex_);
        result_ = WebView2LoginResult{};
        hwnd_ = nullptr;
    }
    result_ready_.store(false);
    running_.store(true);
    worker_ = std::thread(&WebView2LoginSession::thread_main, this, url, user_data_dir);
    return true;
}

bool WebView2LoginSession::is_running() const {
    return running_.load();
}

bool WebView2LoginSession::poll_result(WebView2LoginResult& out_result) {
    if (!result_ready_.load()) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    if (!result_ready_.load()) return false;
    out_result = result_;
    result_ready_.store(false);
    if (worker_.joinable()) {
        worker_.join();
    }
    return true;
}

void WebView2LoginSession::cancel() {
    HWND hwnd = nullptr;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        hwnd = static_cast<HWND>(hwnd_);
    }
    if (hwnd) {
        PostMessageW(hwnd, WM_CLOSE, 0, 0);
    }
    if (worker_.joinable()) {
        worker_.join();
    }
}

void WebView2LoginSession::thread_main(std::string url, std::string user_data_dir) {
    HRESULT hr_com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    PopupState state;

    HMODULE loader = load_webview2_loader();
    auto create_env = loader
        ? reinterpret_cast<FnCreateCoreWebView2EnvWithOptions>(
              GetProcAddress(loader, "CreateCoreWebView2EnvironmentWithOptions"))
        : nullptr;

    if (!create_env) {
        state.error = "WebView2Loader.dll not found";
    } else {
        HINSTANCE hinst = GetModuleHandleW(nullptr);
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = LoginWndProc;
        wc.hInstance = hinst;
        wc.hCursor = LoadCursorW(nullptr, reinterpret_cast<LPCWSTR>(IDC_ARROW));
        HBRUSH dark_brush = CreateSolidBrush(RGB(16, 20, 30));
        wc.hbrBackground = dark_brush;
        wc.lpszClassName = kWindowClassName;
        RegisterClassExW(&wc);

        HWND hwnd = CreateWindowExW(
            0,
            kWindowClassName,
            L"PlayStation Network Sign In",
            WS_OVERLAPPEDWINDOW | WS_VISIBLE,
            CW_USEDEFAULT,
            CW_USEDEFAULT,
            960,
            680,
            nullptr,
            nullptr,
            hinst,
            nullptr);

        if (!hwnd) {
            state.error = "Failed to create WebView2 login window";
        } else {
            state.hwnd = hwnd;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&state));
            {
                std::lock_guard<std::mutex> lock(mutex_);
                hwnd_ = hwnd;
            }

            std::wstring w_data_dir;
            if (!user_data_dir.empty()) {
                std::error_code ec;
                auto abs_dir = std::filesystem::absolute(std::filesystem::path(user_data_dir), ec).make_preferred();
                w_data_dir = abs_dir.wstring();
            }
            std::wstring w_url = utf8_to_wide(url);

            auto* env_cb = new ComCallback2<
                ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler,
                HRESULT,
                ICoreWebView2Environment*>(
                IID_ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler,
                [&state, w_url](HRESULT hr, ICoreWebView2Environment* env) -> HRESULT {
                    if (FAILED(hr) || !env) {
                        state.error = "WebView2 environment init failed (HRESULT " + std::to_string(static_cast<long>(hr)) + ")";
                        if (state.hwnd) PostMessageW(state.hwnd, WM_APP_CLOSE_LOGIN, 0, 0);
                        return S_OK;
                    }

                    auto* ctrl_cb = new ComCallback2<
                        ICoreWebView2CreateCoreWebView2ControllerCompletedHandler,
                        HRESULT,
                        ICoreWebView2Controller*>(
                        IID_ICoreWebView2CreateCoreWebView2ControllerCompletedHandler,
                        [&state, w_url](HRESULT hr_ctrl, ICoreWebView2Controller* controller) -> HRESULT {
                            if (FAILED(hr_ctrl) || !controller) {
                                state.error = "WebView2 controller creation failed (HRESULT " +
                                              std::to_string(static_cast<long>(hr_ctrl)) + ")";
                                if (state.hwnd) PostMessageW(state.hwnd, WM_APP_CLOSE_LOGIN, 0, 0);
                                return S_OK;
                            }

                            state.controller = controller;
                            state.controller->AddRef();

                            ICoreWebView2Controller2* controller2 = nullptr;
                            if (SUCCEEDED(state.controller->QueryInterface(
                                    IID_ICoreWebView2Controller2, reinterpret_cast<void**>(&controller2))) &&
                                controller2) {
                                COREWEBVIEW2_COLOR bg{255, 16, 20, 30};
                                controller2->put_DefaultBackgroundColor(bg);
                                controller2->Release();
                            }

                            RECT bounds{};
                            GetClientRect(state.hwnd, &bounds);
                            state.controller->put_Bounds(bounds);
                            state.controller->put_IsVisible(TRUE);

                            if (FAILED(state.controller->get_CoreWebView2(&state.webview)) || !state.webview) {
                                state.error = "Failed to acquire ICoreWebView2";
                                if (state.hwnd) PostMessageW(state.hwnd, WM_APP_CLOSE_LOGIN, 0, 0);
                                return S_OK;
                            }

                            EventRegistrationToken nav_tok{};
                            auto* nav_cb = new ComCallback2<
                                ICoreWebView2NavigationStartingEventHandler,
                                ICoreWebView2*,
                                ICoreWebView2NavigationStartingEventArgs*>(
                                IID_ICoreWebView2NavigationStartingEventHandler,
                                [&state](ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs* args) -> HRESULT {
                                    LPWSTR uri_w = nullptr;
                                    if (args && SUCCEEDED(args->get_Uri(&uri_w)) && uri_w) {
                                        state.handle_uri(wide_to_utf8(uri_w), args);
                                        CoTaskMemFree(uri_w);
                                    }
                                    return S_OK;
                                });
                            state.webview->add_NavigationStarting(nav_cb, &nav_tok);
                            nav_cb->Release();

                            EventRegistrationToken src_tok{};
                            auto* src_cb = new ComCallback2<
                                ICoreWebView2SourceChangedEventHandler,
                                ICoreWebView2*,
                                ICoreWebView2SourceChangedEventArgs*>(
                                IID_ICoreWebView2SourceChangedEventHandler,
                                [&state](ICoreWebView2* sender, ICoreWebView2SourceChangedEventArgs*) -> HRESULT {
                                    LPWSTR uri_w = nullptr;
                                    if (sender && SUCCEEDED(sender->get_Source(&uri_w)) && uri_w) {
                                        state.handle_uri(wide_to_utf8(uri_w), nullptr);
                                        CoTaskMemFree(uri_w);
                                    }
                                    return S_OK;
                                });
                            state.webview->add_SourceChanged(src_cb, &src_tok);
                            src_cb->Release();

                            state.webview->Navigate(w_url.c_str());
                            return S_OK;
                        });

                    HRESULT rc = env->CreateCoreWebView2Controller(state.hwnd, ctrl_cb);
                    ctrl_cb->Release();
                    if (FAILED(rc)) {
                        state.error = "CreateCoreWebView2Controller failed";
                        if (state.hwnd) PostMessageW(state.hwnd, WM_APP_CLOSE_LOGIN, 0, 0);
                    }
                    return S_OK;
                });

            HRESULT re = create_env(
                nullptr,
                w_data_dir.empty() ? nullptr : w_data_dir.c_str(),
                nullptr,
                env_cb);
            env_cb->Release();

            if (FAILED(re)) {
                state.error = "CreateCoreWebView2EnvironmentWithOptions failed (HRESULT " +
                              std::to_string(static_cast<long>(re)) + ")";
                DestroyWindow(hwnd);
            } else {
                MSG msg{};
                while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
                    TranslateMessage(&msg);
                    DispatchMessageW(&msg);
                }
            }
        }

        if (dark_brush) {
            DeleteObject(dark_brush);
        }
    }

    if (state.webview) {
        state.webview->Release();
        state.webview = nullptr;
    }
    if (state.controller) {
        state.controller->Close();
        state.controller->Release();
        state.controller = nullptr;
    }

    if (loader) {
        FreeLibrary(loader);
    }
    if (SUCCEEDED(hr_com)) {
        CoUninitialize();
    }

    {
        std::lock_guard<std::mutex> lock(mutex_);
        hwnd_ = nullptr;
        result_.completed = state.finished;
        result_.cancelled = state.cancelled;
        result_.redirect_url = std::move(state.redirect_url);
        result_.npsso = std::move(state.npsso);
        result_.error = std::move(state.error);
        result_ready_.store(true);
    }
    running_.store(false);
}

#else

WebView2LoginSession::~WebView2LoginSession() = default;
bool WebView2LoginSession::start(const std::string&, const std::string&, std::string& out_error) {
    out_error = "WebView2 login is only supported on Windows";
    return false;
}
bool WebView2LoginSession::is_running() const { return false; }
bool WebView2LoginSession::poll_result(WebView2LoginResult&) { return false; }
void WebView2LoginSession::cancel() {}

#endif
