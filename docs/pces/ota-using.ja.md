🌐 [English](ota-using.md) · **日本語（機械翻訳）**
<!-- Machine translation of ota-using.md at 70d6f1af, made by tools/release/translate_docs.py. Edit the English page, not this one. -->

# LoRa-OTA: メッシュ経由でリピーターのファームウェアを更新する 

## 概要 
PCES リピーターファームウェアを使うと、リピーターは LoRa 経由でファームウェア更新を受け取れます。そのリピーターに
admin としてログインしたステーションが `.mota` ファイルをブロックごとに送り、リピーターはすべてのブロックを検査して保持し、
admin が `ota install` と入力したときにのみインストールします。ステーションはこれらのブロックを自ら選んだルートに沿って **direct** で送り、
**flood は決して行わず**、設定したエアタイム予算（「ウィンドウ」）に合わせて**送信ペースを自ら調整します**。

このページはオペレーター側の説明です。必要なもの、更新の送り方、リピーターの応答の読み方、
問題が起きたときの対処を扱います。送信側や受信側を実装する方向けのプロトコル自体は
[`ota_protocol_spec.md`](ota_protocol_spec.md) にあります。


## 対応ハードウェア

| ボード | プラットフォーム | インストール方式 | `.mota` の格納容量 |
|---|---|---|---|
| Seeed SenseCAP Solar | nRF52 | OTA ブートローダー（`sensecap_solar_p1`）、ロールバックなし | 84 KB |
| Heltec MeshTower S1 V2 | nRF52 | OTA ブートローダー（`heltec_t114`）、ロールバックなし | 88 KB |
| RAK WisBlock RAK4631 | nRF52 | OTA ブートローダー（`wiscore_rak4631_board`）、ロールバックなし | 88 KB |
| RAK WisBlock RAK3401 + RAK13302 1 W | nRF52 | RAK4631 の OTA ブートローダー、ロールバックなし | 88 KB |
| Heltec T114（ディスプレイあり / なし） | nRF52 | OTA ブートローダー（`heltec_t114`）、ロールバックなし | 88 KB |
| B&Q Station G3 | ESP32 | A/B アプリスロット、ロールバックあり | 約 56 KB |
| Heltec WiFi LoRa 32 V3 | ESP32 | A/B アプリスロット、ロールバックあり | 約 2 MB |
| Heltec V4 | ESP32 | A/B アプリスロット、ロールバックあり | 約 5 MB |

- **ロールバックなし（nRF52）:** ブートローダーは新しいイメージを古いイメージの上に書き込みます。この書き込みに失敗すると、
  ノードは現地での USB または Bluetooth DFU が必要になります。そのため、誰かが行けるリピーターだけを、ベンチ機で動作実績のある
  イメージで更新してください。レジューム対応ブートローダー（`ota status` が `bl: ok, resumes` と表示）であれば、
  書き込み中の電源断は次回の電源投入時に完了されます。
- **ロールバックあり（ESP32）:** 新しいイメージはもう一方のアプリスロットに入ります。1 時間以内に確定する必要があり
  （手順 5）、確定されなければリピーターは自動的に古いイメージに戻ります。
- **`.mota` の格納容量:** そのボードがステージできる最大の delta です。バージョンのみの変更は 1〜2
  ブロック、より大きなコード変更は数十 KB になることがあります（ESP32 では LZMA 圧縮により小さく抑えられます）。
  ステージするには大きすぎる delta は USB のみとなります。
- 各ボードの詳細（フラッシュレイアウト、ブートローダーのピン、テスト内容）は仕様書の
  付録 A にあります。

## 1. ベンチでリピーターを準備する

1. ボードのブートローダーとリピーターソフトウェアを USB でインストールします（リリース zip に `install.txt` があります）。
2. 更新を有効にします: `set pces.ota on`（デフォルトは **off**: それまでリピーターは更新
   リクエストに一切応答しません）。 
3. 確認: `ota status` が `ota on, idle; boot normal;` と表示し、続いて `slots: A/B`（ESP32）または
   `bl: ok, resumes`（nRF52）と表示されるはずです。`bl:` の後にそれ以外が表示される場合は、まだインストールできません（手順 4）。
4. リピーターを現場に設置します

## 2. 正しい `.mota` delta ファイルを入手する

delta は、特定のハードウェアとリピーターファームウェアの組み合わせ 1 つに対して作られます。リピーターにどれを実行しているか問い合わせてください。例:

```
ota image
> Heltec_t114 1.18.0-pces_v1.1.2 target 517ea76a body c4714b3031e9823d len 425340
```

.mota delta ファイルの生成で重要なのは `body` ハッシュです（バージョンは人が読むためのものです）。選択肢は 2 つあります。
ボードの .zip ファイルに同梱された .mota ファイルを使うか、自分でファイルを生成します:

- **同梱の delta:** 各ボードの zip には `deltas/` フォルダーがあり、過去のすべてのリリースイメージから
  新しいイメージへの `.mota` が入っています。`deltas/README.txt` には body ハッシュごとに一覧があります。`file` なしで記載されている組み合わせはステージするには大きすぎるため、USB のみです。
- **delta を生成する:** Windows では、リリースの assets ページのサブセクションにある `make_delta.exe OLD NEW -o your.mota` を使います。または、
同じ引数で`tools/mota/make_delta.py ` を使います。delta を適用して検査し、ステージするには大きすぎる場合は
ステータス 2 で終了します。

## 3. delta ファイルを送る

1. 更新するリピーターへの direct パスを確立します。MeshCore パスの場合は admin としてログインするか、PCES Find Best Path を使います
2. リピーターの更新に必要な .mota ファイルを選択します
3. 1 時間あたりに使うデータウィンドウ数（つまりエアタイム負荷）を選択します（60/hr が最速です）
4. Start/Send をクリックします

| **ホーム画面の Firmware** | **ファイルの検査結果が正常** | **リピーターとルートを選択** | **1 時間あたりのウィンドウ数を選び、Start** |
|---|---|---|---|
| ![Firmware タイル](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-1-home.png) | ![ファイル検査済み](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-2-file.png) | ![リピーターとルート](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-3-repeater.png) | ![予算と Start](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-4-start.png) |
 
- SF7 / 62.5 kHz で中継 1 つを経由する場合の目安: 13 ブロックの delta を 1 時間 60 ウィンドウで送ると約
26 分、20 ブロックでは約 1 時間かかりました。
- 各 DATA ウィンドウは、パス上の各送信機で約 4.5 s の
送信時間です。
- 転送は送信側の再起動やリピーターのリブートを経ても継続します。すでにステージ済みの
ブロックから再開します。

## 4. 進行状況を監視する

開始すると、OTA 更新は次の手順で進みます:
1. 必要なデータのマニフェストを送ります。続いてそれらのデータブロックのハッシュ（「leaves」）を送ります
2. このマニフェストのデータブロックがすでに手元にあるか確認します（レジューム）
3. データブロックを送信してステージします

リピーター側の状態は `ota status` で確認できます。出力例:

```
ota on, idle; boot normal; bl: ok, resumes
ota on, receiving 12/32 blocks, leaves 32, drops 0, 3CA8FC77 1.18.0-pces_v1.1.2 delta; boot normal; bl: ok, resumes
ota on, complete 32/32 blocks, leaves 32, drops 0, 3CA8FC77 1.18.0-pces_v1.1.2 delta; boot normal; bl: ok, resumes
ota on, idle; boot pending verify, 47 min left; slots: A/B
ota on, idle; boot normal, confirmed by own advert relayed; slots: A/B
```
これらはリピーターが取りうるさまざまな状態を表します: アイドル、ブロック受信中、ステージ完了でインストール待ち、インストール済みだが
ロールバックを防ぐための確定待ち、そして確定済みです。

| **ブロック送信中** | **ステージ済み・検査済み** | **確認後にインストール** | **インストール済み・確定済み** |
|---|---|---|---|
| ![ブロック送信中](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-5-sending.png) | ![インストール準備完了](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-6-staged.png) | ![インストールボタン](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-7-install.png) | ![インストール済み](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-8-installed.png) |

### `ota status` の表示内容の読み方

`ota on` / `ota off` は `set pces.ota` の設定です。続いて、何もステージされていなければ `idle`、そうでなければ
`<state> <have>/<total> blocks, leaves <n>, drops <n>, <id> <version> full|delta` と表示されます:

| 状態 | 意味 |
|---|---|
| `idle` | 何もステージされていません |
| `manifest` | 送信側が開始し、更新の内容説明（サイズ、ターゲット、ハッシュ）が届いているところです |
| `leaves` | 検査用ハッシュ（1 ブロックあたり 4 バイト）が届いているところです。転送途中でリブートした場合はここに戻ります: ハッシュは RAM にあったためですが、受信済みのブロックは保持されています |
| `receiving` | ブロックが届いているところです |
| `complete` | すべてのブロックが揃い検査済みです: `ota install` の準備ができています |
| `failed` | 更新が拒否または破棄されました。送信側は最初からやり直す必要があります（`ota abort` の後、再送信） |

| 受信フィールド | 意味 |
|---|---|
| `12/32 blocks` | 受信済みブロック数（各 1 KB）/ 総数 |
| `leaves 32` | 受信済みの検査用ハッシュ数。ブロックはそのハッシュが届いて初めて検査できます |
| `drops 0` | ハッシュと一致せず破棄されたブロック数（途中で破損したもので、再送されます）。増え続ける場合はリンク不良を示します |
| `3CA8FC77` | 転送を区別するための、更新 ID の先頭 4 バイト |
| `1.18.0-pces_v1.1.2` | 更新でインストールされるバージョン（判明するまでは `?`） |
| `delta` / `full` | 現在実行中のイメージからの差分か、イメージ全体か |

| ブートフィールド | 意味 |
|---|---|
| `normal` | 通常どおり動作しています |
| `normal, confirmed by <how>` | ESP32、インストール後の初回ブート: 新しいイメージが保持されます。`<how>`: `admin login`、`own advert relayed`（別のリピーターがその advert を中継したため、送受信ができていることがわかる）または `ota confirm` |
| `pending verify, N min left` | ESP32: 新しいイメージは試用中です。時間内に確定されなければ以前のイメージに戻ります |
| `last update rolled back` | ESP32: 前回の新しいイメージは確定されませんでした。以前のイメージが再び動作しています |
| `last install failed` | nRF52: ブートローダーが書き込み前に更新を拒否しました。古いイメージがそのまま動作しています |

| インストーラーフィールド | 意味 |
|---|---|
| `slots: A/B` | ESP32: 特別なブートローダーは不要で、ロールバックが機能します |
| `bl: ok, resumes` | nRF52: レジューム対応の OTA ブートローダー: インストール中に電源が切れても次回の電源投入時に完了します |
| `bl: ok` | nRF52: レジューム非対応の OTA ブートローダー（またはそれを報告できない古いファームウェア）: 動作しますが、インストール中の電源断には USB が必要です |
| `bl: no OTA bootloader` | nRF52: 標準ブートローダーです。ブロックが送られる前に更新は拒否されます。USB で OTA ブートローダーをインストールしてください |
| `bl: too old` | nRF52: この種の更新を適用できない OTA ブートローダーです |
| `bl: built for another app start` | nRF52: このファームウェアは、ボードとは別の SoftDevice レイアウト向けにビルドされています |

## 5. インストール

**!何よりもまず、バッテリーに十分な余裕があることを確認してください!**

`ota on, complete 32/32 blocks, leaves 32, drops 0, 3CA8FC77 1.18.0-pces_v1.1.2 delta; boot normal; bl: ok, resumes`

`ota status` が `complete` と表示したら、`ota install` を送ります。リピーターはすべてのブロックを再検査し、`OK - ...` と応答して再起動します。

または、Wadamesh を使って監視とインストールを行います:

| **ステージ済み・検査済み** | **確認後にインストール** | **インストール済み・確定済み** |
|---|---|---|
| ![インストール準備完了](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-6-staged.png) | ![インストールボタン](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-7-install.png) | ![インストール済み](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-8-installed.png) |


- **nRF52:** ブートローダーが新しいイメージを書き込み（470 KB のイメージで約 45 s）、それを起動します。
- **ESP32:** 新しいイメージを **pending verify** で起動します。1 時間以内に次のいずれかがあれば保持されます:
  admin が LoRa 経由でログインする（Wadamesh は Install の約 90 s 後に自動でこれを行います）、リピーターが
  自身の advert が隣接ノードに中継されるのを受信する（ブートの 20 s 後に 1 回送り、その後 15 分ごとに送ります）、または
  ノードで `ota confirm` と入力する。そうでなければ古いイメージに戻ります。その 1 時間の間に電源が切れた場合も
  ロールバックされます: .mota ファイルを再送してください。
- バッテリーバックアップ付きの時計がないボード（nRF52 ボード）では、その後**時計を設定**してください: これらは
  MeshCore のデフォルト日付で起動し、設定されるまで他のノードはその advert を無視します。Wadamesh は
  `time <seconds>` を自動で送ります。それ以外の場合は `clock sync` を送ってください。
- **確認:** `ver` に新しいバージョン、`ota image` に新しい body ハッシュ（次の delta はこれから作られます）、
  `ota status` に `boot normal` が表示されます。

`ota install` に応答がない場合: リピーターは応答した直後に再起動するため、通常はインストールされています。
1〜2 分待ってから `ver` で確認してください。

## 6. トラブルシューティング

| 表示内容 | 意味 / 対処 |
|---|---|
| 送信側がマニフェストを拒否されたと表示する（bad manifest） | `.mota` が別のボードまたは別のイメージ向けです（`ota image` をファイルのベースと照合してください）。またはボードがそのコーデックを適用できません（OTA ブートローダーのない nRF52） |
| `busy` | 別の更新がステージされています。先にそれを `ota abort` してください |
| 転送中の電源断やリブート | 何もする必要はありません: 送信側はすでにステージ済みのブロックから再開します |
| `drops` が増え続ける | リンク不良です: 別のルートか低いレートを選んでください |
| `ota install` の後に `Err - nothing complete staged` | インストールはすでに実行されています: `ver` と `ota status` を確認してください |
| `last update rolled back`（ESP32） | 新しいイメージが 1 時間以内に確定されず、古いイメージが動作しています。再度インストールし、必ず admin がログインするようにしてください |
| `last install failed`（nRF52） | ブートローダーが書き込み前に拒否しました（ベースまたはコーデックの誤り）。古いイメージが動作しています |
| nRF52 がブートローダーで止まり、アプリがない（LED 消灯、UF2 ドライブまたは DFU のみ） | 書き込みに失敗したか、レジューム非対応のブートローダーで中断されました: USB（UF2 またはシリアル DFU）または Bluetooth DFU で再書き込みしてください |

## 7. 中止

CLI で `ota abort` を送るか、更新アプリから ABORT を送ると、ステージされた更新が破棄されます。完了した更新はすでにフラッシュ上にあり、インストールまたは中止されるまではリブート後も残ります。

## CLI

| コマンド | |
|---|---|
| `get pces.ota` / `set pces.ota on\|off` | メッシュ経由の更新のオン / オフ。デフォルトは **off**|
| `ota status` | 更新、ブート状態、インストーラー（手順 4） |
| `ota image` | 実行中のイメージ: `<hw_id> <version> target <target_id> body <body hash> len <body length>`。delta はその body ハッシュに対して作られます |
| `ota install` | ステージ完了した更新をインストールして再起動します |
| `ota abort` | ステージされた更新を破棄します |
| `ota confirm` | ESP32: pending verify 状態の新しいイメージを保持します |

## 完全なファームウェアイメージを自分でビルドする

- ボードの `*_pces_ota` env に対して `pio run -e <env>` を実行します:

  | ボード | env |
  |---|---|
  | Seeed SenseCAP Solar | `SenseCap_Solar_repeater_pces_ota` |
  | Heltec MeshTower S1 V2 | `Heltec_tower_v2_repeater_pces_ota` |
  | RAK WisBlock RAK4631 | `RAK_4631_repeater_pces_ota` |
  | RAK WisBlock RAK3401 + RAK13302 1 W | `RAK_3401_repeater_pces_ota` |
  | Heltec T114（ディスプレイあり / なし） | `Heltec_t114_repeater_pces_ota`, `Heltec_t114_without_display_repeater_pces_ota` |
  | B&Q Station G3 | `Station_G3_ESP32_repeater_pces_ota` |
  | Heltec WiFi LoRa 32 V3 | `Heltec_v3_repeater_pces_ota` |
  | Heltec V4 | `heltec_v4_repeater_pces_ota` |

  `EndF` フック（`tools/mota/pio_endf.py`）は
  イメージの識別情報を付加します。nRF52 では PlatformIO 自身の Python に `intelhex` が必要です（`<platformio python> -m
  pip install intelhex`、venv インストールの場合は `<venv>/bin/pip install intelhex`）。これがないとビルドは
  `.hex` で止まります。
- 受け付けられるのは同じ env のイメージだけです（ターゲット ID は env 名から導出されます）。OTA
  env は、ボードのリピーター env に `-D PCES_OTA -D OTA_FLASH_STORE -D MOTA_HW_ID='"<board>"'`、
  `src/helpers/ota/`、`EndF` ポストビルドフックを加えたものです。SenseCAP ではさらに
  `-D MOTA_NRF52_APP_BASE_ADDR=0x27000` を加えます（その SoftDevice は S140 7.3.0 です）。
- nRF52 ブートローダー: ブートローダーのリポジトリ（vk496/Adafruit_nRF52_Bootloader_OTAFIX、
  ブランチ `feature/ota-delta-apply`、`tools/bootloader/` のパッチを適用）で `make BOARD=<board>` を実行します: `sensecap_solar_p1`、
  `heltec_t114`（T114 と MeshTower）、`wiscore_rak4631_board`（RAK4631 と RAK3401）。
  USB でインストールします（その `update-*.uf2` を UF2 ドライブにコピー）。リリースにはビルド済みのものが含まれています。
- **再現可能なビルドを行ってください。** delta はノードが実行している正確なイメージから作られます。ライブラリは
  `__DATE__ __TIME__` をイメージに埋め込む（RadioLib、Crypto の RNG: 11 バイト）ため、すべてのビルドで
  `SOURCE_DATE_EPOCH` を設定してください: そうすれば同じソースと同じ値からバイト単位で同一のイメージが得られ、
  再ビルドから delta を作れます。設定しない場合は、書き込んだ `firmware.hex`（または `EndF` を含む DFU
  `.zip` 内の `.bin`）をそれぞれ保管し、次の delta はそれから作ってください。
- **リリース。** `PCES Release` Action（`.github/workflows/pces-release.yml`、タグのプッシュまたは Run
  workflow で実行）は、`tools/release/boards.json` のすべてのボードを、タグをバージョンとし、
  `SOURCE_DATE_EPOCH` を `docs/`、`tools/`、`.github/`、`*.md` 以外の何かを変更した最後のコミットの時刻に設定して
  ビルドします（注釈付きタグでは `source-date-epoch: <seconds>` という行で固定できます）。
  メッシュ経由の更新に対応した各ボードについて、イメージ、nRF52 OTA ブートローダー、
  `install.txt`、`about.txt`、`SHA256SUMS`、`deltas/`（過去の各リリースイメージからの `.mota`、
  それぞれ適用して検査済み。ステージするには大きすぎるものは USB のみとして記載）を含む zip を 1 つ作り、さらに
  リリース用の `images.json` を作ります。nRF52 ブートローダーは最新の過去の zip から引き継がれ、なければ
`tools/release/bootloaders/` から取得されます。ボードは `boards.json` に種類別に記載されています: `nrf52_ota` と `esp32_ota`
はメッシュ経由の更新に対応し、`nrf52` と `esp32` は非対応で、USB、
Bluetooth または Wi-Fi 用イメージを含む `<env>_NO_OTA-<tag>.zip` が作られます。`tools/release/release.py` がすべてをまとめます。リリースは確認と
  公開のためにドラフトのまま残されます。テスト: `pytest tools/mota tools/release`。
