#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

// A small always-on-top, non-activating overlay at the bottom-right of the focused monitor, showing the active
// model name and a live audio waveform while the dictation key is held.

struct OverlayState;

/** Non-activating bottom-right status overlay showing the active model name and live microphone levels. */
class Overlay {
public:
    /** Creates the overlay (initially hidden); `level_provider` returns normalized levels in [0.0, 1.0]. */
    explicit Overlay(std::function<std::vector<float>()> level_provider);
    ~Overlay();
    Overlay(const Overlay &) = delete;
    Overlay & operator=(const Overlay &) = delete;

    /** Updates the displayed model name; safe to call from any thread. */
    void set_model_name(const std::string & model_name);

    /** Shows the overlay on the monitor holding `target_window` (or foreground/primary); safe from any thread. */
    void show(void * target_window = nullptr);

    /** Hides the overlay and stops its animation timer; safe from any thread. */
    void hide();

private:
    std::unique_ptr<OverlayState> state_;
};
