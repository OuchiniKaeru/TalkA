#pragma once

#include <string>
#include <vector>

// The platform's own services, which the app's code asks for rather than naming an operating system: the folder of
// the executable, the command line as UTF-8, the console, the log, and a failure or a question said to the user.

/** Prepares the platform before any other call; a second call does nothing. */
void platform_startup();

/** The folder the executable stands in, without a trailing separator; a failure throws std::runtime_error. */
std::string exe_directory();

/** The command line as UTF-8, argv[0] first; a failure throws std::runtime_error. */
std::vector<std::string> command_arguments(int argc, char ** argv);

/** Attaches to the caller's console, or opens one, so that --console has a place to write. */
void attach_console();

/** Opens the log beside the executable, once; the file stays open for the app's life. */
void open_log(const std::string & directory);

/** Says a failure to the user, in a box where there is one, besides the log and stderr. */
void report_error(const std::string & message);

/** Asks a yes-no question; false when there is no one to ask or the answer is no. On Linux a start without a terminal
 *  asks through a zenity box when there is a display and zenity to draw it. */
bool ask_question(const std::string & question);
