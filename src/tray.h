#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

// The tray icon, the app's only window: a tooltip with the model and the key, a model switcher, and a Quit menu.

struct TrayState;  // the platform's own state, defined by the file that builds for it

/** One entry in the tray's model submenu. */
struct ModelItem {
    std::string label;
    std::string path;
    bool selected = false;
    bool enabled = true;
};

/** A hidden window holding the tray icon; run() is the app's main loop. */
class Tray {
public:
    /** Creates the tray icon with `tooltip` and the icon at `icon_path` (empty for a generic one); a failure throws. */
    explicit Tray(const std::string & tooltip, const std::string & icon_path = std::string());
    ~Tray();
    Tray(const Tray &) = delete;
    Tray & operator=(const Tray &) = delete;

    /** Registers the model list provider and selection handler for the right-click menu. */
    void set_model_menu(std::function<std::vector<ModelItem>()> provider,
                        std::function<void(const std::string & path)> on_select);

    /** Changes the tooltip; it may be called from any thread. */
    void set_text(const std::string & text);
    /** Calls `on_expire` on the main loop's thread once `milliseconds` have passed. */
    void start_timer(unsigned milliseconds, std::function<void()> on_expire);
    /** Cancels the timer. */
    void stop_timer();
    /** Runs the main loop until Quit. */
    void run();

private:
    std::unique_ptr<TrayState> state_;
};
