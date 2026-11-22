# Push-to-talk Japanese dictation app (design)

## Intent

A small Windows app, separate from speech.cpp, that transcribes speech into the cursor position of
whichever application is focused: hold a key, speak, release, and the recognized Japanese text is
typed at the cursor. speech.cpp is untouched and serves as the engine through its C API.

## Goals

- Hold-to-talk on one configurable key (default: right Shift, `VK_RSHIFT`).
- Model stays resident; no load wait per press.
- Text is injected at the cursor with `SendInput` Unicode, so it works in ordinary Windows apps.
- Push-to-talk defines the utterance boundary, so no VAD is needed.
- Small artifact: one exe + the release's `libspeech.dll` + one GGUF model.
- Works on Windows 10/11 x64 with the Vulkan build of speech.cpp (CPU fallback acceptable).

## Non-goals

- No TTS, talk, server, worker, or other speech.cpp features in this app.
- No partial/live streaming text display (the recognized text appears once, on release).
- No diarization, no enhancement, no multi-language switching at runtime (model is fixed at start).
- No installer yet; run from a folder.

## Anti-goals

- Not degrading silently: a failure to open the mic, load the model, or register the hotkey exits
  with a clear message on stderr.
- Not typing into apps that reject synthesized Unicode input (admin windows, some games) without
  reporting it.

## Constraints

- speech.cpp is not modified. The app links its released `libspeech.dll` and includes
  `include/speech.h`.
- The app builds with MSVC 14.51 (VS Community 18) and CMake, both present on this machine.
- Model weights are fetched by `speech pull` and pinned by revision from the catalog.
- The app's own code lives in its own folder and git repository, not inside speech.cpp.

## Approaches considered

1. **Small C++ exe + libspeech.dll** (chosen). Global keyboard hook, miniaudio mic, buffer while
   held, `speech_transcribe()` the whole buffer on release, `SendInput` Unicode. Lowest latency,
   single artifact, matches the project's C++ style.
2. **Python app + `speech worker` subprocess**. No compiler, but Python runtime and process
   management per press; slightly more latency and moving parts.
3. **`speech serve` + Realtime WebSocket**. Server and WS client are overkill for a personal tool.

## The parts of the how, as decided

- Folder: `C:\Users\ooa42\Documents\oshi-talk`, its own git repository.
- Model: `parakeet-tdt_ctc-0.6b-ja` (Japanese-specialized, fast CTC) by default, configurable in a
  config file; `reazonspeech-v2` and `qwen3-asr-0.6b` are valid alternatives.
- Key: hold right Shift (`VK_RSHIFT`, distinguishable from left Shift by the extended-key flag) by
  default, configurable.
- Mic: miniaudio, same capture path as `tools/cli/microphone.cpp`, mono at the device rate,
  resampled by the library to the model's rate.
- Recognition: one `speech_model` held for the app's lifetime; each release makes a request with
  the buffered samples and reads `speech_result_text()`.
- Injection: `SendInput` with `KEYEVENTF_UNICODE`, one input per UTF-16 code unit, restoring the
  previous keyboard state (Shift/Alt/Ctrl) after each char so the user's modifiers are unaffected.
- No VAD: the key interval is the utterance. A long hold is one request; the recognition family
  handles long audio (FastConformer local attention; Qwen3-ASR splits past 1200 s).
- UI: a tray icon with a tooltip showing the model and key; right-click menu with Quit. No window.
- Config: a small `oshi-talk.toml`/`json` beside the exe with model path, model name, key, and
  optional silence padding (0 default).

## What's left to the builder

- Exact linking against the release DLL: the release ships `speech.lib`, so the app links it directly.
- The release archive and the model are fetched, both pinned (the release by version, the model by revision and
  SHA-256).
- The behavior on key auto-repeat (ignored) and on release with an empty buffer (nothing happens).
- No beep or overlay while holding; the tray tooltip says `recording`.

## Decided after the design

- Key: right Shift (`VK_RSHIFT`), which a keyboard reports either as its own virtual key or as `VK_SHIFT` with the
  extended flag; both are watched.
- Model: `parakeet-tdt_ctc-0.6b-ja`, revision `f7cb5387e1e76385456b7a792054565ecf177417`.
- A relative model path is the config file's folder, so the config sits beside the models.
- The release's work runs on a worker thread, so the hook's thread is never busy: Windows silently uninstalls a
  low-level hook whose procedure takes too long, and a blocked hook would miss the next key.
- The text goes to the window that had the cursor when the key went down, restored with `SetForegroundWindow` if
  the user clicked away during the recognition.
- A hold is capped at `max_seconds` (default 30): the parakeet models attend over the whole request, so their memory
  grows with its square, and a long hold is ended at the cap rather than growing without bound.
- Device: measured on this machine, the Intel HD 620 through Vulkan is faster than the CPU for this model
  (RTFx 2.2 against 1.6 on a 5.7 s utterance), so `auto` stays the default.
