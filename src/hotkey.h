#pragma once

#include <functional>
#include <memory>
#include <string>

// The key that starts and ends a dictation, watched across every window.

struct HotkeyState;  // the platform's own state, defined by the file that builds for it

/** A global key watch for one key; it reports the press and the release to the callbacks. */
class Hotkey {
public:
    /** `key` names the key: "right-shift", "right-ctrl", "right-alt" or "f1" to "f12". */
    explicit Hotkey(const std::string & key);
    ~Hotkey();
    Hotkey(const Hotkey &) = delete;
    Hotkey & operator=(const Hotkey &) = delete;

    /** Starts watching; it returns false when the key could not be watched. */
    bool start(std::function<void()> on_press, std::function<void()> on_release);
    /** Stops watching and waits for the watch's thread. */
    void stop();
    /** The key's name, for the tooltip. */
    std::string name() const;

private:
    std::unique_ptr<HotkeyState> state_;
};
