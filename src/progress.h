#pragma once

#include <string>

// The download's progress, read from the log the fetch writes, for a box that shows it.

/** The percentage the last line of `log_text` that has one says, or nothing when no line does. */
std::string progress_line(const std::string & log_text);

/** Whether a progress box can be drawn here: a display, and zenity to draw it. */
bool progress_box_available();