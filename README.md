# TalkA

キーを押している間話し、離すと、そのときカーソルがあるウィンドウに文字が入力されます。Windows と Linux のための
日本語の音声入力ツールで、[speech.cpp](https://github.com/nyosegawa/speech.cpp) の認識エンジンの上で動きます。

```
        右Shiftを押す
                |
                v
        マイクが音を拾う
                |
                v
        speech.cpp が音声を認識する
                |
                v
        カーソル位置に文字が入力される
```

## 必要なもの

- Windows 10 または 11、x64。または Linux（X11、x64）。
- speech.cpp のリリースにあるエンジンを `bin/` に置く。Windows は `speech.dll`、`ggml*.dll`、`speech.lib`、`speech.h`
  （releases ページの `speech-<version>-windows-x64-vulkan.zip`）、Linux は `libspeech.so.4` と `libspeech.so`
  （`speech-<version>-linux-x64-cpu.zip`）。
- 認識モデルは1つ。アーカイブには含まれません。[モデル](#モデル) を参照。

## モデル

`TalkA --fetch` がシステムの curl でモデルを Hugging Face からダウンロードし、設定の隣の `models/` に置きます。
ダウンロードはリポジトリのリビジョンで固定され、speech.cpp のリリースのカタログが持つ SHA-256 で検証するので、
別のファイルをモデルとして使うことはありません。起動時にモデルが無ければ、取得せずに画面で尋ねます。

```
talka --fetch                             設定のモデルを、既定のタイプで
talka --fetch parakeet-tdt_ctc-0.6b-ja    既定のモデルを q8_0 で
talka --fetch parakeet-tdt_ctc-0.6b-ja q4_k
```

| モデル | 既定 | q8_0 | f16 | q6_k | q5_k | q4_k |
|---|---|---|---|---|---|---|
| `haas-ja-v1.5` | q8_0 | 684 MB | 1.26 GB | 536 MB | 455 MB | 379 MB |
| `parakeet-tdt_ctc-0.6b-ja` | q8_0 | 661 MB | 1.2 GB | 514 MB | 433 MB | 357 MB |
| `reazonspeech-v2` | q8_0 | 661 MB | 1.2 GB | 514 MB | 433 MB | 357 MB |
| `qwen3-asr-0.6b` | q8_0 | 842 MB | — | 681 MB | 594 MB | 511 MB |

この4つがカタログの日本語に対応する認識モデルです。`--fetch` が書くファイル名は:

- `haas-ja-v1.5`: `Haas-629M-ja-v1.5-<TYPE>.gguf`、`TYPE` は `Q8_0`、`F16`、`Q6_K`、`Q5_K`、`Q4_K`（`speech.cpp` 0.20.0 以降が必要。[sakasegawa/Haas-ja-v1.5-GGUF](https://huggingface.co/sakasegawa/Haas-ja-v1.5-GGUF) / 元モデル: [third-intelligence/Haas-ja-v1.5](https://huggingface.co/third-intelligence/Haas-ja-v1.5)）
- `parakeet-tdt_ctc-0.6b-ja`: `parakeet-tdt_ctc-0.6B-ja-<TYPE>.gguf`、`TYPE` は `Q8_0`、`F16`、`Q6_K`、`Q5_K`、`Q4_K`
- `reazonspeech-v2`: `reazonspeech-nemo-619M-v2-<TYPE>.gguf`、同じ5タイプ
- `qwen3-asr-0.6b`: `Qwen3-ASR-0.6B-<TYPE>.gguf`、`TYPE` は `Q8_0`、`Q6_K`、`Q5_K`、`Q4_K`

使うには、そのファイル名を `talka.json` に書いて取得してください。

```json
{
  "model": "models/parakeet-tdt_ctc-0.6B-ja-Q4_K.gguf"
}
```

```
talka --fetch parakeet-tdt_ctc-0.6b-ja q4_k
```

`haas-ja-v1.5`（`q8_0`）を使う場合:

```json
{
  "model": "models/Haas-629M-ja-v1.5-Q8_0.gguf"
}
```

```
talka --fetch haas-ja-v1.5
```

別の量子化タイプを指定する場合は `talka --fetch haas-ja-v1.5 q4_k` のように実行します。

ダウンロードが中断すると、モデルの隣に `.part` が残り、次回の取得はそれを再開します。進捗は実行ファイルの隣の
`talka-download.log` に出ます。実行中でも読めます。

そのためリリースのアーカイブは小さくできます。Windows は `talka.exe`、`speech.dll`、`ggml*.dll`、`talka.json` のZIP、
Linux は `talka`、`libspeech.so.4`、`talka.json` のtar.gz だけで、モデルは初回起動時にダウンロードされます。

### その他のモデル（手動配置）

`--fetch` カタログ以外の GGUF モデルも、`models/` フォルダに配置すれば `talka.json` での指定やタスクトレイの右クリックメニューから切り替えて使用できます。

- [SOashi/parakeet-ultra-fastconformer-Q8_0.gguf](https://huggingface.co/SOashi/parakeet-ultra-fastconformer-Q8_0.gguf)
- [SOashi/parakeet-tdt_ctc-0.6B-ja-dialogue-Q8_0.gguf](https://huggingface.co/SOashi/parakeet-tdt_ctc-0.6B-ja-dialogue-Q8_0.gguf)

## ビルド

```
cmake -B build
cmake --build build --config Release
```

`build\Release\talka.exe` と、その隣の `speech.dll`、`ggml*.dll` がアプリです。

## Linux ビルド

speech.cpp の Linux リリース（`speech-<version>-linux-x64-cpu.zip`）から `libspeech.so.4` と `libspeech.so` を
`bin/` に置きます。必要なものは libx11、libxtst、libxi、libxrandr、libxext、libgio-2.0、libgdk-pixbuf-2.0、OpenSSL、cmake、g++ です。

```
cmake -B build
cmake --build build
build/talka
```

キーの監視と文字の入力は X11 の機能なので、XWayland ではなく X11 のセッションで動きます。タスクトレイのアイコンは
`assets/TalkA.png` から送られます。ランチャとそのアイコンを入れるには:

```
cmake --install build --prefix ~/.local
gtk-update-icon-cache -f ~/.local/share/icons/hicolor
```

## 実行

Windows:

```
build\Release\talka.exe
```

Linux:

```
build/talka
```

ダブルクリック（Windows）か `build/talka`（Linux）で起動できます。設定は実行ファイルの隣、そしてその上位のフォルダから
探すので、`models` フォルダと一緒にある設定が見つかります。インストールするときは、Windows は `talka.exe`、
`speech.dll`、`ggml*.dll`、`talka.json`、`models` フォルダを、Linux は `talka`、`libspeech.so.4`、`talka.json`、`models`
フォルダを1つのフォルダに置いてください。Linux のランチャとアイコンは
`cmake --install build --prefix ~/.local` を参照。

トレイにアイコンと共に常駐し、自身の隣に `talka.log` を書きます。**右Shift** を押して話し、離すと文字が
カーソル位置に入力されます。キーを押している間は現在フォーカスがあるモニタの右下にモデル名と音声波形が
表示されます。アイコンを右クリックするとモデルフォルダ内の `.gguf` モデル一覧からモデルの切り替えと Quit が
選べます（切り替えは `talka.json` に保存されます）。ツールチップにはモデル、デバイス、サンプルレートが表示されます。

## 設定

設定は実行ファイルの隣の `talka.json` にあります。最初の実行で書き出されます。`talka.json.example` がその書き出した
ものと同じです:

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

- `model`: GGUF ファイル。設定ファイルからの相対パスか、絶対パス。
- `key`: `right-shift`、`right-ctrl`、`right-alt`、`f1` から `f12`。
- `device`: `auto`、`gpu`、`cpu`、またはデバイス名。
- `min_seconds`: それより短い押下は捨てられます。
- `max_seconds`: それより長い押下はその長さで区切って認識します。既定のモデルは要求全体にattendするため、
  長く押し続けるとメモリが際限なく増えるからです。
- `dictionary`: 認識の結果を置き換える CSV の、設定からの相対パスか絶対パス。空か無ければ辞書なしです。
  書式は 2 列（`元の認識結果,変換後の表記`）の UTF-8 で、先頭が `#` の行と空行は無視し、最初のカンマで
  区切ります。同じ元の文字があれば後の行が勝ちます。認識が出した文字を入力の前に、最長一致・左から・
  全出現で置き換えます。カンマの無い行と、置き換える元の文字が空の行は読み飛ばし、`talka.log` に
  行番号と共に出ます。前後の空白はそのまま文字として扱います。変換後の表記にカンマを書くこともできます。

### 確認用

- `--console` を付けるとコンソールを開きます。`talka.log` はどちらの場合も実行ファイルの隣に書かれます。
- `--mic-test SECONDS` はマイクの名前、サンプルレート、サンプル数、RMS を出力します。
- `--file WAVE` は WAVE ファイルを認識して文字を出力します。`--type` を付けると、その代わりに入力します。
- `--text TEXT` は任意の文字を入力します（入力の確認用）。
- `--fetch [MODEL [TYPE]]` はモデルを設定フォルダに取得し、SHA-256 を検証します。
- `checks/dictate_smoke.ps1` はキーを押し、録音を再生し、入力された文字を読み戻します。

## 仕組み

キーを1つ監視する低水準キーボードフックがあります。押した時点でマイクのバッファを空にし、離した時点でその内容を
取ります。つまりキーの押下区間が発話の区切りで、検出モデルで区切る必要はありません。開始時に一度だけ読み込んだ
モデルがそのバッファを認識し、文字は Unicode 入力として UTF-16 のコード単位ごとに送られるので、キーボード配列に
依らずフォアグラウンドのウィンドウに届きます。キーそのものは呑むので、押している間、入力先のアプリでShiftとして
働くこともありません。

認識は専用のスレッドで走ります。手遅れになる低水準フックは Windows が黙ってアンインストールするので、フックは
音声を渡すだけにして監視を続けます。文字は、キーを押した時点でカーソルがあったウィンドウへ入力します。認識の
途中でユーザーが別のウィンドウをクリックしていた場合は、入力の直前にそのウィンドウへ戻します。

Linux ではキーの監視に XInput2 の `XIGrabKeycode`（`XIAnyModifier`、`owner_events=False`）を使い、文字の入力は
XTest と未使用 keycode の keysym 差し替えで行います。`XGrabKey` は fcitx5 などのインプットメソッドに先取される
ため、XInput2 の grab にしています。文字は複数の keycode にまとめて keysym を置いて一度に送ることで、マッピングの
更新が受信側に追いつくようにしています。
