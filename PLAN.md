# Oshi-talk (push-to-talk Japanese dictation) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A Windows tray app that transcribes speech into the cursor position of the focused window while the user holds right Shift.

**Architecture:** A small C++17 Win32 GUI app links speech.cpp's released `speech.lib`/`speech.dll` (C API) and vendors miniaudio for capture. A low-level keyboard hook marks the hold interval; the mic thread fills a buffer; on release the buffer is transcribed by a resident model and injected with `SendInput` Unicode.

**Tech Stack:** C++17, Win32 API, miniaudio (vendored from speech.cpp), speech.cpp C API 0.11.2, CMake + MSVC 14.51.

**Spec:** `C:\Users\ooa42\Documents\oshi-talk\DESIGN.md`

## Global Constraints

- speech.cpp is not modified; the app lives in `C:\Users\ooa42\Documents\oshi-talk` with its own git repository.
- `speech.h`, `speech.lib`, `speech.dll` come from `speech-0.11.2-windows-x64-vulkan.zip` (already in `bin/`).
- Model: `models/parakeet-tdt_ctc-0.6B-ja-Q8_0.gguf`, revision `f7cb5387e1e76385456b7a792054565ecf177417`, sha256 `6ff90c5240f0778dfb44816916eb3c8e634645e120170d6ae43c0f50a11d79d0`.
- Default key: right Shift (`VK_SHIFT` with `LLKHF_EXTENDED`).
- Errors are reported, never silently dropped: mic open failure, model load failure, and hook failure exit with a message.
- No VAD; the key interval is the utterance.
- `--console` attaches a console and logs to stderr; `--file WAV` runs the pipeline from a file; `--no-type` prints instead of typing.

## Review Focus

- A hold shorter than `min_seconds` (0.2) must not transcribe or type anything.
- An empty/zero buffer must not reach `speech_request_set_audio` (it refuses zero samples).
- Right Shift must not reach the target app while it is the hotkey (suppressed by the hook).
- Auto-repeat key-down must not restart recording.
- A model that fails to load must exit with a message naming the file, not crash.
- Text with characters outside the BMP must be typed as surrogate pairs.

---

### Task 1: Scaffold, config, vendored miniaudio

**Files:**
- Create: `CMakeLists.txt`, `src/config.h`, `src/config.cpp`, `src/main.cpp` (stub), `src/miniaudio.h`, `src/miniaudio.c`, `.gitignore`
- Copy: `vendor/miniaudio/miniaudio.h` from speech.cpp into `src/miniaudio.h`; `src/miniaudio.c` is `#define MINIAUDIO_IMPLEMENTATION` + include.

**Interfaces:**
- Produces: `struct Config { std::string model; std::string key; std::string device; double min_seconds; };` and `Config load_config(const std::string & path)`; `bool config_exists(path)`.

- [ ] Step 1: Write `CMakeLists.txt` that builds `oshi-talk.exe` from `src/*.cpp` and `src/miniaudio.c`, includes `bin/` and `src/`, links `bin/speech.lib`, and sets `/SUBSYSTEM:WINDOWS` with `/ENTRY:mainCRTStartup` unless `SPEECH_CONSOLE` is defined.
- [ ] Step 2: Write `src/config.h`/`src/config.cpp`: a JSON object `{ "model": "...", "key": "right-shift", "device": "auto", "min_seconds": 0.2 }`, read with a small hand-rolled parser (no external dependency); missing file or key falls back to the default.
- [ ] Step 3: Write `src/main.cpp` stub that loads the config and, with `--console`, prints the four values.
- [ ] Step 4: Build and run `build\oshi-talk.exe --console --config oshi-talk.json`; expect the four values printed.
- [ ] Step 5: Commit `Scaffold the app, read a JSON config, vendor miniaudio`.

### Task 2: Microphone capture

**Files:**
- Create: `src/microphone.h`, `src/microphone.cpp`
- Modify: `src/main.cpp`

**Interfaces:**
- Consumes: `src/miniaudio.h`.
- Produces: `class Microphone { Microphone(); ~Microphone(); int rate() const; std::string name() const; void clear(); std::vector<float> take(); }` — `take()` returns the samples captured since `clear()`.

- [ ] Step 1: Port `tools/cli/microphone.cpp`'s capture path (miniaudio, mono f32, device rate, `sampleRate = 0`), with `clear()` dropping the buffer and `take()` swapping it out under the mutex.
- [ ] Step 2: Add `--mic-test SECONDS` to `main.cpp`: open the mic, wait, print rate, name, sample count and RMS to stderr.
- [ ] Step 3: Run `build\oshi-talk.exe --console --mic-test 2`; expect a rate (e.g. 48000), a device name, ~96000 samples and a nonzero RMS while the room is not silent.
- [ ] Step 4: Commit `Capture the default microphone with miniaudio`.

### Task 3: Load the model and transcribe a file

**Files:**
- Create: `src/recognizer.h`, `src/recognizer.cpp`
- Modify: `src/main.cpp`

**Interfaces:**
- Consumes: `speech.h` from `bin/`.
- Produces: `class Recognizer { Recognizer(const Config &); ~Recognizer(); std::string transcribe(const std::vector<float> & samples, int rate); }` — loads the model once, makes a request per call, returns `speech_result_text()` or throws `std::runtime_error` with `speech_last_error()`.

- [ ] Step 1: Write `recognizer.cpp`: `speech_model_load(path, params, &model)` with `device` from config and `warmup` on; `transcribe` makes a request, `speech_request_set_audio`, `speech_transcribe`, returns the text.
- [ ] Step 2: Add `--file WAV` to `main.cpp`: read 16-bit PCM mono from the WAVE file (same reader rules as `src/common/wav.cpp`), call `transcribe`, print the text to stderr with `--no-type` (default for `--file`).
- [ ] Step 3: Generate a Japanese speech WAV (Windows SAPI to a wave file, or any speech WAV found), run `build\oshi-talk.exe --console --file sample.wav`, and compare the text with `bin\speech.exe asr models\parakeet-tdt_ctc-0.6B-ja-Q8_0.gguf sample.wav --format text`; expect the same text.
- [ ] Step 4: Commit `Load the model once and transcribe a file through the C API`.

### Task 4: Type text at the cursor

**Files:**
- Create: `src/inject.h`, `src/inject.cpp`
- Modify: `src/main.cpp`

**Interfaces:**
- Produces: `void type_text(const std::string & utf8)` — converts UTF-8 to UTF-16 and sends one `KEYEVENTF_UNICODE` input per code unit.

- [ ] Step 1: Write `inject.cpp`: UTF-8 → UTF-16 (surrogate pairs), then for each code unit `SendInput` with `KEYEVENTF_UNICODE`; a code unit of 0 is refused.
- [ ] Step 2: Add `--type TEXT` to `main.cpp` to type an arbitrary UTF-8 string (test string: `こんにちは、テスト123`).
- [ ] Step 3: Run `build\oshi-talk.exe --console --type "こんにちは"` with Notepad focused; expect the text at the cursor.
- [ ] Step 4: Commit `Type UTF-8 text at the cursor with SendInput`.

### Task 5: Hotkey, tray and the hold loop

**Files:**
- Create: `src/hotkey.h`, `src/hotkey.cpp`, `src/tray.h`, `src/tray.cpp`
- Modify: `src/main.cpp`

**Interfaces:**
- Produces: `class Hotkey { Hotkey(int vk, bool extended); ~Hotkey(); void start(std::function<void()> on_press, std::function<void()> on_release); }` (a `WH_KEYBOARD_LL` hook on its own thread); `class Tray { Tray(HWND hidden); void set_text(const std::string &); void run(); }`.

- [ ] Step 1: Write `hotkey.cpp`: a `WH_KEYBOARD_LL` hook that reports press/release of `VK_SHIFT` with `LLKHF_EXTENDED`, ignores auto-repeat (`LLKHF_INJECTED` not required), suppresses the key (`return 1`), and runs the callbacks on the hook thread.
- [ ] Step 2: Write `tray.cpp`: a hidden window, `Shell_NotifyIcon` with `IDI_APPLICATION`, a tooltip showing the model and key, and a `Quit` menu item that posts `WM_QUIT`.
- [ ] Step 3: Write the `main` loop: load config and model, start the mic, start the hotkey; on press `mic.clear()` and set the tray tooltip to `recording…`; on release take the buffer, and if it is at least `min_seconds` long, transcribe and `type_text`; on `WM_QUIT`, free the model and exit.
- [ ] Step 4: Run the app, hold right Shift, speak, release; expect the text at the cursor and the tooltip back to the model name. Check that right Shift alone does not reach Notepad.
- [ ] Step 5: Commit `Hold right Shift to dictate, with a tray icon`.

### Task 6: Robustness and README

**Files:**
- Modify: `src/main.cpp`, `src/recognizer.cpp`, `src/hotkey.cpp`
- Create: `README.md`

- [ ] Step 1: Refuse to start with a message naming the file when the model is missing or fails to load, when the mic does not open, or when the hook fails.
- [ ] Step 2: Handle a release with an empty buffer (do nothing) and a hold under `min_seconds` (do nothing).
- [ ] Step 3: Write `README.md`: what it is, the default key, the config file, how to change the model, and how to build.
- [ ] Step 4: Run the app once more end to end; commit `Report failures, handle empty holds, document the app`.
