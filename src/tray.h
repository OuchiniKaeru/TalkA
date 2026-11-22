#pragma once

#include <windows.h>

#include <functional>
#include <string>

// The tray icon, the app's only window: a tooltip with the model and the key, and a Quit menu.

/** A hidden window holding the tray icon; run() is the app's message loop. */
class Tray {
public:
    /** Creates the hidden window and the icon with `tooltip`; a failure throws. */
    explicit Tray(const std::string & tooltip);
    ~Tray();
    Tray(const Tray &) = delete;
    Tray & operator=(const Tray &) = delete;

    /** Changes the tooltip; it may be called from any thread. */
    void set_text(const std::string & text);
    /** Calls `on_expire` on the message loop's thread once `milliseconds` have passed. */
    void start_timer(unsigned milliseconds, std::function<void()> on_expire);
    /** Cancels the timer. */
    void stop_timer();
    /** Runs the message loop until Quit. */
    void run();

private:
    static constexpr unsigned kTrayMessage = WM_APP + 1;
    static constexpr unsigned kRefreshMessage = WM_APP + 2;
    static constexpr unsigned kQuit = 1;

    static LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM wParam, LPARAM lParam);
    void refresh();

    HWND window_ = nullptr;
    void * icon_ = nullptr;
    unsigned long long timer_ = 0;
    std::function<void()> on_expire_;
};
