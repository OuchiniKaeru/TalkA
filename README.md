# TalkA

キーを押している間話し、離すと、そのときカーソルがあるウィンドウに文字が入力されます。Windows のための日本語の
音声入力ツールで、[speech.cpp](https://github.com/nyosegawa/speech.cpp) の認識エンジンの上で動きます。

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

- Windows 10 または 11、x64。
- speech.cpp のリリースにある `speech.dll`、`speech.lib`、`speech.h` を `bin/` に置く。リリースは1つのアーカイブ:
  releases ページの `speech-<version>-windows-x64-vulkan.zip`。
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
| `parakeet-tdt_ctc-0.6b-ja` | q8_0 | 661 MB | 1.2 GB | 514 MB | 433 MB | 357 MB |
| `reazonspeech-v2` | q8_0 | 661 MB | 1.2 GB | 514 MB | 433 MB | 357 MB |
| `qwen3-asr-0.6b` | q8_0 | 842 MB | — | 681 MB | 594 MB | 511 MB |

この3つがカタログの日本語に対応する認識モデルです。`--fetch` が書くファイル名は:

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

ダウンロードが中断すると、モデルの隣に `.part` が残り、次回の取得はそれを再開します。進捗は実行ファイルの隣の
`talka-download.log` に出ます。実行中でも読めます。

そのためリリースフォルダのZIPは小さくできます: `talka.exe`、`speech.dll`、`talka.json` だけで、モデルは初回起動時に
ダウンロードされます。

## ビルド

```
cmake -B build
cmake --build build --config Release
```

`build\Release\talka.exe` と、その隣の `speech.dll` がアプリです。

## 実行

```
build\Release\talka.exe
```

ダブルクリックだけで起動できます。設定は実行ファイルの隣、そしてその上位のフォルダから探すので、`models` フォルダと
一緒にある設定が見つかります。インストールするときは、`talka.exe`、`speech.dll`、`talka.json`、`models`
フォルダを1つのフォルダに置き、実行ファイルをダブルクリックしてください。

トレイにアイコンと共に常駐し、自身の隣に `talka.log` を書きます。**右Shift** を押して話し、離すと文字が
カーソル位置に入力されます。アイコンを右クリックすると Quit があります。ツールチップにはモデル、デバイス、
サンプルレートが表示されます。

## 設定

設定は実行ファイルの隣の `talka.json` にあります。最初の実行で書き出されます。`talka.json.example` がその書き出した
ものと同じです:

```json
{
  "model": "models/parakeet-tdt_ctc-0.6B-ja-Q8_0.gguf",
  "key": "right-shift",
  "device": "auto",
  "min_seconds": 0.2,
  "max_seconds": 30
}
```

- `model`: GGUF ファイル。設定ファイルからの相対パスか、絶対パス。
- `key`: `right-shift`、`right-ctrl`、`right-alt`、`f1` から `f12`。
- `device`: `auto`、`gpu`、`cpu`、またはデバイス名。
- `min_seconds`: それより短い押下は捨てられます。
- `max_seconds`: それより長い押下はその長さで区切って認識します。既定のモデルは要求全体にattendするため、
  長く押し続けるとメモリが際限なく増えるからです。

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
