#pragma once

#include <string>

// Text at the cursor of the focused window, through the keyboard input the system injects.

/** Types `utf8` at the cursor as Unicode input, one code point at a time. */
void type_text(const std::string & utf8);

/** The window that has the cursor, or nullptr when none can be had. */
void * foreground_window();

/** Brings a window back, so that text is typed where the cursor was. */
void set_foreground_window(void * window);
