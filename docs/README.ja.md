# th06ds | 東方紅魔郷 Nintendo DS 移植版

[한국어](../README.md) · [English](README.en.md) · 日本語 · [简体中文](README.zh-CN.md)

th06ds は [GensokyoClub/th06](https://github.com/GensokyoClub/th06) の逆コンパイルプロジェクトをもとにした、『東方紅魔郷 ～ the Embodiment of Scarlet Devil.』の Nintendo DS 移植版です。上画面でゲームをプレイし、下のタッチ画面で操作方法やプレイ状況の確認、ボム、低速移動の切り替え、一時停止、消音ができます。

本編、エキストラ、プラクティス、リプレイ、ミュージックルームに対応しています。ミュージックルームでは、変換した楽曲を日本語の曲名と解説付きで再生できます。ビルドには、ご自身が所有する PC 版のインストールデータが必要です。

| タイトル | ステージ 1 | ミュージックルーム |
| --- | --- | --- |
| ![melonDS でのタイトル画面](images/th06ds_title.png) | ![melonDS でのステージ 1](images/th06ds_gameplay.png) | ![melonDS で楽曲を再生中のミュージックルーム](images/th06ds_music_room.png) |

## Windows ビルドウィザード

1. [GitHub Releases](https://github.com/jeong-jimin-github/NDS_TH06/releases) から `TH06DS-Build-Wizard-win-x64.zip` をダウンロードし、すべて展開します。
2. `TH06DS-Build-Wizard.exe` を起動します。東方紅魔郷のインストールフォルダーと出力先フォルダーを選択します。入力欄にゲームの実行ファイルのパスを直接入力することもできます。
3. **ROM 빌드**（ROM をビルド）をクリックします。出力先の `th06ds.nds` を melonDS で開きます。同じフォルダーにビルドログも保存されます。

ZIP には devkitPro、変換ツール、日本語の代替フォント、Opus/Ogg デコーダーが同梱されています。展開後はオフラインでもビルドできます。[同梱ツールとライセンス](WINDOWS-TOOLCHAIN.md)

- **ディスク版**は `MD/IN/TL/CM/ST/ED` のアーカイブがあるインストールフォルダーを選択します。楽曲を含めるには、`bgm/th06_NN.wav` を `bgm` フォルダーに置きます。
- **Steam Classic 版**は Steam の **管理 → ローカルファイルを閲覧** から、`th06c.exe` のあるフォルダーを開きます。ウィザードは PKGL アーカイブ、DDS テクスチャ、Opus/Ogg 音声の変換に対応しています。[Steam Classic](https://store.steampowered.com/app/4924840/)
- GitHub Releases の `th06ds-no-assets.nds` はコンパイル確認用 ROM です。プレイ用の `th06ds.nds` はウィザードで作成します。

## 操作方法

| 入力 | 操作 |
| --- | --- |
| 十字キー | 移動・メニュー操作 |
| A / Y | ショット・決定 |
| B / X | ボム・戻る |
| R | 低速移動 |
| L | 会話をスキップ |
| START | メニューで決定 |
| タッチ画面 | ボム、低速移動の固定、一時停止、消音 |

ミュージックルームでは上下で曲を選択し、A で再生、左右で解説のページ切り替え、B で戻ります。本編をクリアするとエキストラが解放されます。

## 開発とゲームデータ

手動ビルドの手順は [英語版の Manual build](README.en.md#manual-build)、移植状況や計測値は [開発状況](STATUS.md) をご覧ください。GitHub Actions はプッシュ時に Windows ウィザードとコンパイル確認用 ROM をビルドします。

原作のゲームデータの著作権は ZUN に帰属します。変換ツールはご自身のインストールデータを読み込みます。変換済みの `nitrofiles/` や原作データを含む ROM の再配布はお控えください。
