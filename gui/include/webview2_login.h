#ifndef CHIAKI_WEBVIEW2_LOGIN_H
#define CHIAKI_WEBVIEW2_LOGIN_H

#include <atomic>
#include <mutex>
#include <string>
#include <thread>

struct WebView2LoginResult {
    bool completed = false;
    bool cancelled = false;
    std::string redirect_url;
    std::string npsso;
    std::string error;
};

/**
 * Runs an Edge WebView2 popup window on a dedicated Win32 STA thread to display
 * Sony's PS App QR / one-time code sign-in page and intercept the OAuth redirect URL.
 */
class WebView2LoginSession {
public:
    WebView2LoginSession() = default;
    ~WebView2LoginSession();

    WebView2LoginSession(const WebView2LoginSession&) = delete;
    WebView2LoginSession& operator=(const WebView2LoginSession&) = delete;

    bool start(const std::string& url, const std::string& user_data_dir, std::string& out_error);
    bool is_running() const;
    bool poll_result(WebView2LoginResult& out_result);
    void cancel();

private:
    void thread_main(std::string url, std::string user_data_dir);

    std::thread worker_;
    std::atomic<bool> running_{false};
    std::atomic<bool> result_ready_{false};
    std::mutex mutex_;
    WebView2LoginResult result_;
    void* hwnd_ = nullptr;
};

#endif // CHIAKI_WEBVIEW2_LOGIN_H
