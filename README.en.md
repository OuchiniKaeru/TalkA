# TalkA

Hold a key, speak, release, and what you said is typed at the cursor of the window that has it. A Japanese
dictation tool for Windows and Linux, built on [speech.cpp](https://github.com/nyosegawa/speech.cpp)'s recognition.

```
        hold right Shift
                |
                v
        the microphone hears
                |
                v
        speech.cpp recognizes the audio
                |
                v
        the text is typed where the cursor is
```

## What it needs

- Windows 10 or 11, x64, or Linux (X11, x64).
- The engine of a speech.cpp release, in `bin/`. On Windows `speech.dll`, `ggml*.dll`, `speech.lib` and `speech.h`
  (`speech-<version>-windows-x64-vulkan.zip` from the releases page); on Linux `libspeech.so.4` and `libspeech.so`
  (`speech-<version>-linux-x64-cpu.zip`).
- One recognition model, which is not in the archive; see [Models](#models).

## Models

`TalkA --fetch` downloads a model from Hugging Face with the system's curl, into `models/` beside the config. The
download is pinned by the repository's revision and checked against the SHA-256 the catalog of speech.cpp's release
gives it, so a file is never used as something it is not. A start that finds the model missing asks on the screen
instead of fetching.

```
talka --fetch                              the config's model, at its default type
talka --fetch parakeet-tdt_ctc-0.6b-ja     the default model, at q8_0
talka --fetch parakeet-tdt_ctc-0.6b-ja q4_k
```

| model                        | default | q8_0   | f16     | q6_k   | q5_k   | q4_k   |
| ---------------------------- | ------- | ------ | ------- | ------ | ------ | ------ |
| `haas-ja-v1.5`             | q8_0    | 684 MB | 1.26 GB | 536 MB | 455 MB | 379 MB |
| `parakeet-tdt_ctc-0.6b-ja` | q8_0    | 661 MB | 1.2 GB  | 514 MB | 433 MB | 357 MB |
| `reazonspeech-v2`          | q8_0    | 661 MB | 1.2 GB  | 514 MB | 433 MB | 357 MB |
| `qwen3-asr-0.6b`           | q8_0    | 842 MB | —      | 681 MB | 594 MB | 511 MB |

The four are the Japanese-capable recognition models of the catalog. The file `--fetch` writes is named:

- `haas-ja-v1.5`: `Haas-629M-ja-v1.5-<TYPE>.gguf`, `TYPE` one of `Q8_0`, `F16`, `Q6_K`, `Q5_K`, `Q4_K` (requires `speech.cpp` 0.20.0 or later; [sakasegawa/Haas-ja-v1.5-GGUF](https://huggingface.co/sakasegawa/Haas-ja-v1.5-GGUF) / base model: [third-intelligence/Haas-ja-v1.5](https://huggingface.co/third-intelligence/Haas-ja-v1.5))
- `parakeet-tdt_ctc-0.6b-ja`: `parakeet-tdt_ctc-0.6B-ja-<TYPE>.gguf`, `TYPE` one of `Q8_0`, `F16`, `Q6_K`, `Q5_K`, `Q4_K`
- `reazonspeech-v2`: `reazonspeech-nemo-619M-v2-<TYPE>.gguf`, the same five types
- `qwen3-asr-0.6b`: `Qwen3-ASR-0.6B-<TYPE>.gguf`, `TYPE` one of `Q8_0`, `Q6_K`, `Q5_K`, `Q4_K`

To run one, name its file in `talka.json` and fetch it:

```json
{
  "model": "models/parakeet-tdt_ctc-0.6B-ja-Q4_K.gguf"
}
```

```
talka --fetch parakeet-tdt_ctc-0.6b-ja q4_k
```

To use `haas-ja-v1.5` (`q8_0`):

```json
{
  "model": "models/Haas-629M-ja-v1.5-Q8_0.gguf"
}
```

```
talka --fetch haas-ja-v1.5
```

For another weight type, pass it explicitly, e.g. `talka --fetch haas-ja-v1.5 q4_k`.

A download interrupted leaves a `.part` file beside the model, which the next fetch resumes. The progress goes to
`talka-download.log` beside the executable, which can be read while it runs.

So a release archive is small: a ZIP of `talka.exe`, `speech.dll`, `ggml*.dll` and `talka.json` on Windows, a tar.gz of `talka`,
`libspeech.so.4` and `talka.json` on Linux, with the model coming down on the first run.

### Other models (manual download)

Other GGUF models outside the `--fetch` catalog can also be placed in the `models/` folder and selected via `talka.json` or the system tray context menu:

- [SOashi/parakeet-ultra-fastconformer-Q8_0.gguf](https://huggingface.co/SOashi/parakeet-ultra-fastconformer-Q8_0.gguf)
- [SOashi/parakeet-tdt_ctc-0.6B-ja-dialogue-Q8_0.gguf](https://huggingface.co/SOashi/parakeet-tdt_ctc-0.6B-ja-dialogue-Q8_0.gguf)

## Build

```
cmake -B build
cmake --build build --config Release
```

`build\Release\talka.exe` and the `speech.dll` and `ggml*.dll` beside it are the app.

## Linux build

Put `libspeech.so.4` and `libspeech.so` from a speech.cpp Linux release
(`speech-<version>-linux-x64-cpu.zip`) into `bin/`. The needs are libx11, libxtst, libxi, libxrandr, libxext, libgio-2.0,
libgdk-pixbuf-2.0, OpenSSL, cmake and g++.

```
cmake -B build
cmake --build build
build/talka
```

The key watch and the typing are X11 features, so it runs on an X11 session rather than XWayland. The tray icon
comes from `assets/TalkA.png`. For a launcher and its icon:

```
cmake --install build --prefix ~/.local
gtk-update-icon-cache -f ~/.local/share/icons/hicolor
```

## Run

```
build\Release\talka.exe
```

Linux:

```
build/talka
```

Double-clicking the built executable (Windows) or running `build/talka` (Linux) is enough: the config is looked for
beside the executable and then in the folders above it, so the one that stands with the `models` folder is found. For
an install, put `talka.exe`, `speech.dll`, `ggml*.dll`, `talka.json` and the `models` folder (Windows) or `talka`,
`libspeech.so.4`, `talka.json` and the `models` folder (Linux) in one folder. For the Linux launcher and icon, see
`cmake --install build --prefix ~/.local`.

It sits in the tray with its icon, and writes `talka.log` beside itself. Hold **right Shift**, speak, release:
the text is typed at the cursor. While the key is held, the active model name and a live waveform appear at the
bottom-right of the focused monitor. Right-click the icon to switch among `.gguf` models in the models folder (saved to
`talka.json`) or Quit. The tooltip shows the model, the device and the rate.

The settings are in `talka.json` beside the executable, written the first time it runs. `talka.json.example` is the
same file as it is written:

```json
{
  "model": "models/parakeet-tdt_ctc-0.6B-ja-Q8_0.gguf",
  "key": "right-shift",
  "device": "auto",
  "min_seconds": 0.2,
  "max_seconds": 30,
  "dictionary": ""
}
```

- `model`: the GGUF file, relative to the config's folder or absolute.
- `key`: `right-shift`, `right-ctrl`, `right-alt` or `f1` to `f12`.
- `device`: `auto`, `gpu`, `cpu` or a device's name.
- `min_seconds`: a hold shorter than this is dropped.
- `max_seconds`: a hold longer than this is ended and transcribed, so a long dictation does not grow the model's
  memory without bound (the default model attends over the whole request).
- `dictionary`: a CSV that replaces what was recognized, relative to the config's folder or absolute. Empty or
  absent means no dictionary. It is UTF-8 of two columns (`what was recognized,replacement`); a line starting with
  `#` and an empty line are skipped, and the first comma splits a line. A key read twice stands once, the later
  line's word for it. Before the text is typed, every match is replaced, the longest that stands at each place,
  from the left, without reading a replacement again. A line with no comma and a line with nothing to replace are
  skipped and said in `talka.log` with the line's number. The spaces around a field are part of it, and the
  replacement may hold commas of its own.

### Checks

- `--console` attaches a console; `talka.log` beside the executable is written either way.
- `--mic-test SECONDS` prints the microphone's name, rate, sample count and RMS.
- `--file WAVE` transcribes a WAVE file and prints the text; with `--type` it types it instead.
- `--text TEXT` types a text, for a check of the typing.
- `--fetch [MODEL [TYPE]]` fetches a model into the config's folder and checks its SHA-256.
- `checks/dictate_smoke.ps1` holds the key, plays a recording and reads back what was typed.

## How it works

A low-level keyboard hook watches one key. The press clears the microphone's buffer and the release takes it: the
key's interval is the utterance, so no detection model cuts it. A model loaded once at the start recognizes the
buffer, and the text is sent as Unicode input, one UTF-16 code unit at a time, so it reaches the focused window
whatever the keyboard layout. The key itself is swallowed, so holding it does not act as Shift in the target.

The recognition runs on a thread of its own: a low-level hook whose procedure is slow is silently uninstalled by
Windows, so the hook hands the audio over and keeps watching. The text goes to the window that had the cursor when
the key went down, restored if the user clicked away while it was recognized.

On Linux the key is watched with XInput2's `XIGrabKeycode` (`XIAnyModifier`, `owner_events=False`) and the text is
typed with XTest and keysym substitution on spare keycodes. `XGrabKey` is taken first by an input method such as
fcitx5, so the XInput2 grab is used. The keysyms of several keycodes are set at once and sent together, so the
mapping update reaches the receiver before the keys.
