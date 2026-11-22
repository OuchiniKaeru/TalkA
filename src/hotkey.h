#pragma once

#include <windows.h>

#include <functional>
#include <string>
#include <thread>

// The key that starts and ends a dictation, watched with a low-level keyboard hook.

/** A global key hook for one key; it reports the press and the release to the callbacks. */
class Hotkey {
public:
    /** `key` names the key: "right-shift", "right-ctrl", "right-alt" or "f1" to "f12". */
    explicit Hotkey(const std::string & key);
    ~Hotkey();
    Hotkey(const Hotkey &) = delete;
    Hotkey & operator=(const Hotkey &) = delete;

    /** Starts watching; it returns false when the hook could not be installed. */
    bool start(std::function<void()> on_press, std::function<void()> on_release);
    /** Stops watching and waits for the hook's thread. */
    void stop();
    /** The key's name, for the tooltip. */
    std::string name() const { return name_; }

private:
    static LRESULT CALLBACK hook(int code, WPARAM wParam, LPARAM lParam);

    std::string name_;
    int vk_ = 0;
    int vk_right_ = 0;
    bool extended_ = false;
    bool pressed_ = false;
    bool busy_ = false;
    void * hook_ = nullptr;
    std::thread thread_;
    std::function<void()> on_press_;
    std::function<void()> on_release_;

    // The hook procedure has no `this`, so the one hotkey installs itself here.
    static Hotkey * watching_;
};
