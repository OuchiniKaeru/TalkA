#pragma once

#include <string>

// Text at the cursor of the focused window, through the keyboard input the system injects.

/** Types `utf8` at the cursor as Unicode input, one UTF-16 code unit at a time. */
void type_text(const std::string & utf8);
