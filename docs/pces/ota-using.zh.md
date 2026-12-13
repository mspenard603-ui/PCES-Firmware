🌐 [English](ota-using.md) · **简体中文（机器翻译）**
<!-- Machine translation of ota-using.md at 70d6f1af, made by tools/release/translate_docs.py. Edit the English page, not this one. -->

# LoRa-OTA：通过 mesh 网络更新中继固件 

## 概述 
使用 PCES 中继固件，中继可以通过 LoRa 接收固件更新：以其管理员身份登录的站点将 `.mota` 文件逐块发送给它，中继校验并保存每一块，
只有在管理员输入 `ota install` 时才会安装。站点沿其选定的路由以 **direct** 方式发送这些块，
**从不 flood**，并按你设定的空口时间预算**自行控制节奏**（"窗口"）。

本页面向操作员：你需要准备什么、如何发送更新、如何解读中继的
应答，以及出现问题时该怎么办。协议本身（供编写发送端或
接收端的人参考）见 [`ota_protocol_spec.md`](ota_protocol_spec.md)。


## 支持的硬件

| 板子 | 平台 | 安装方式 | `.mota` 可用空间 |
|---|---|---|---|
| Seeed SenseCAP Solar | nRF52 | OTA bootloader（`sensecap_solar_p1`），无回滚 | 84 KB |
| Heltec MeshTower S1 V2 | nRF52 | OTA bootloader（`heltec_t114`），无回滚 | 88 KB |
| RAK WisBlock RAK4631 | nRF52 | OTA bootloader（`wiscore_rak4631_board`），无回滚 | 88 KB |
| RAK WisBlock RAK3401 + RAK13302 1 W | nRF52 | RAK4631 的 OTA bootloader，无回滚 | 88 KB |
| Heltec T114（带 / 不带显示屏） | nRF52 | OTA bootloader（`heltec_t114`），无回滚 | 88 KB |
| B&Q Station G3 | ESP32 | A/B 应用分区，可回滚 | 约 56 KB |
| Heltec WiFi LoRa 32 V3 | ESP32 | A/B 应用分区，可回滚 | 约 2 MB |
| Heltec V4 | ESP32 | A/B 应用分区，可回滚 | 约 5 MB |

- **无回滚（nRF52）：**bootloader 会用新镜像覆盖旧镜像。如果写入失败，
  该节点需要在现场通过 USB 或蓝牙 DFU 恢复，因此只更新有人能够到达的中继，并且只使用
  已在台架设备上运行过的镜像。使用支持续传的 bootloader（`ota status` 显示 `bl: ok, resumes`）时，
  写入过程中断电会在下次上电时完成写入。
- **可回滚（ESP32）：**新镜像写入另一个应用分区。必须在一小时内确认
  （第 5 步），否则中继会自行回到旧镜像。
- **`.mota` 可用空间：**板子能够暂存的最大 delta。仅改版本号的变更为 1 或 2
  块；较大的代码变更可能有几十 KB（在 ESP32 上，LZMA 压缩可使其保持较小）。
  大到无法暂存的 delta 只能通过 USB 安装。
- 各板子的详细信息（闪存布局、bootloader 引脚、已测试内容）见规范的
  附录 A。

## 1. 在台架上准备中继

1. 通过 USB 安装板子的 bootloader 和中继软件（其发布 zip 中有 `install.txt`）。
2. 开启更新：`set pces.ota on`（默认**关闭**：在此之前中继不应答任何更新
   请求）。 
3. 检查：`ota status` 应显示 `ota on, idle; boot normal;`，随后是 `slots: A/B`（ESP32）或
   `bl: ok, resumes`（nRF52）。`bl:` 后面如果是其他内容，说明它目前还无法安装（第 4 步）。
4. 将中继部署到现场

## 2. 获取正确的 `.mota` Delta 文件

delta 是针对某一确切的硬件与中继固件组合制作的。询问中继它运行的是哪一个。例如：

```
ota image
> Heltec_t114 1.18.0-pces_v1.1.2 target 517ea76a body c4714b3031e9823d len 425340
```

生成 .mota delta 文件时关键的是 `body` 哈希（版本号是给人看的）。你有两种选择。
使用板子 .zip 文件中提供的 .mota 文件，或者自己生成文件：

- **随附的 Delta：**每个板子的 zip 中都有一个 `deltas/` 文件夹，其中包含从每个更早发布镜像到
  新镜像的 `.mota`，`deltas/README.txt` 按 body 哈希列出它们。列出但没有 `file` 的组合大到无法暂存：只能用 USB。
- **生成 Delta：**在 Windows 上，使用发布页面 assets 小节中的 `make_delta.exe OLD NEW -o your.mota`。或者，
使用`tools/mota/make_delta.py `，参数相同。它会通过应用 delta 来校验，当 delta
大到无法暂存时以状态码 2 退出。

## 3. 发送 Delta 文件

1. 建立到待升级中继的 direct 路径；以管理员身份登录以获得 MeshCore 路径，或使用 PCES 的 Find Best Path
2. 选择升级你的中继所需的 .mota 文件
3. 选择每小时希望使用多少个数据窗口（即空口时间负担）（60/小时最快）
4. 点击 Start/Send

| **主屏幕上的 Firmware** | **文件校验通过** | **选择中继和路由** | **每小时窗口数，然后 Start** |
|---|---|---|---|
| ![Firmware 磁贴](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-1-home.png) | ![文件已校验](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-2-file.png) | ![中继和路由](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-3-repeater.png) | ![预算和 Start](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-4-start.png) |
 
- 在 SF7 / 62.5 kHz 下经过一个中继的预期情况：13 块的 delta 以每小时 60 个窗口发送约需
26 分钟，20 块的约需一小时。
- 每个 DATA 窗口在路径上每个发射端的空口时间约为
4.5 s。
- 传输可以在发送端重启和中继重启后继续：从
已暂存的块接着进行。

## 4. 监控进度

开始后，OTA 升级将按以下步骤进行：
1. 发送所需数据的清单（manifest）。然后发送这些数据块的哈希（"leaves"）
2. 检查手头是否已有此清单的数据块（续传）
3. 发送并暂存数据块

可以在中继端使用 `ota status` 查看状态。一些输出示例：

```
ota on, idle; boot normal; bl: ok, resumes
ota on, receiving 12/32 blocks, leaves 32, drops 0, 3CA8FC77 1.18.0-pces_v1.1.2 delta; boot normal; bl: ok, resumes
ota on, complete 32/32 blocks, leaves 32, drops 0, 3CA8FC77 1.18.0-pces_v1.1.2 delta; boot normal; bl: ok, resumes
ota on, idle; boot pending verify, 47 min left; slots: A/B
ota on, idle; boot normal, confirmed by own advert relayed; slots: A/B
```
这些表示你的中继可能处于的不同状态：空闲、正在接收块、已全部暂存并等待安装、已安装但
等待确认以防止回滚，以及已确认。

| **正在发送块** | **已暂存并校验** | **安装（你确认之后）** | **已安装，已确认** |
|---|---|---|---|
| ![正在发送块](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-5-sending.png) | ![准备安装](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-6-staged.png) | ![安装按钮](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-7-install.png) | ![已安装](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-8-installed.png) |

### 解读 `ota status` 报告的内容

`ota on` / `ota off` 对应 `set pces.ota`。之后，没有暂存内容时为 `idle`，否则为
`<state> <have>/<total> blocks, leaves <n>, drops <n>, <id> <version> full|delta`：

| 状态 | 含义 |
|---|---|
| `idle` | 没有暂存内容 |
| `manifest` | 发送端已开始；更新的描述信息（大小、目标、哈希）正在到达 |
| `leaves` | 校验哈希正在到达（每块 4 字节）。传输中途重启后会回到这里：哈希保存在 RAM 中，已接收的块会保留 |
| `receiving` | 块正在到达 |
| `complete` | 所有块都已收到并校验：可以执行 `ota install` |
| `failed` | 更新被拒绝或丢弃；发送端必须重新开始（先 `ota abort`，再重新发送） |

| 接收字段 | 含义 |
|---|---|
| `12/32 blocks` | 已接收的块数（每块 1 KB）/ 总块数 |
| `leaves 32` | 已接收的校验哈希数；块只有在其哈希到达后才能校验 |
| `drops 0` | 因与其哈希不匹配而丢弃的块（途中损坏；会重新发送）。计数持续上升说明链路不良 |
| `3CA8FC77` | 更新 id 的前 4 个字节，用于区分不同的传输 |
| `1.18.0-pces_v1.1.2` | 更新将安装的版本（未知时为 `?`） |
| `delta` / `full` | 相对于当前运行镜像的变更，或完整镜像 |

| 启动字段 | 含义 |
|---|---|
| `normal` | 正常运行 |
| `normal, confirmed by <how>` | ESP32，安装后首次启动：新镜像被保留。`<how>`：`admin login`、`own advert relayed`（另一个中继转发了它的 advert，说明它能发射也能接收）或 `ota confirm` |
| `pending verify, N min left` | ESP32：新镜像处于试运行；未在时限内确认则回到之前的镜像 |
| `last update rolled back` | ESP32：上一个新镜像未被确认；之前的镜像重新运行 |
| `last install failed` | nRF52：bootloader 在写入前拒绝了更新；旧镜像仍在运行 |

| 安装字段 | 含义 |
|---|---|
| `slots: A/B` | ESP32：无需特殊 bootloader；回滚可用 |
| `bl: ok, resumes` | nRF52：支持续传的 OTA bootloader：安装过程中断电会在下次上电时完成 |
| `bl: ok` | nRF52：不支持续传的 OTA bootloader（或固件太旧无法报告）：可用，但安装过程中断电需要 USB 恢复 |
| `bl: no OTA bootloader` | nRF52：原厂 bootloader；在发送任何块之前更新就会被拒绝。请通过 USB 安装 OTA bootloader |
| `bl: too old` | nRF52：该 OTA bootloader 无法应用这类更新 |
| `bl: built for another app start` | nRF52：此固件是针对与板子不同的 SoftDevice 布局编译的 |

## 5. 安装

**！首先，务必确保你的电池电量有充足余量！**

`ota on, complete 32/32 blocks, leaves 32, drops 0, 3CA8FC77 1.18.0-pces_v1.1.2 delta; boot normal; bl: ok, resumes`

当 `ota status` 显示 `complete` 时，发送 `ota install`。中继会再次校验每一块，应答 `OK - ...`，然后重启。

或者，使用 Wadamesh 监控并安装：

| **已暂存并校验** | **安装（你确认之后）** | **已安装，已确认** |
|---|---|---|
| ![准备安装](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-6-staged.png) | ![安装按钮](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-7-install.png) | ![已安装](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-8-installed.png) |


- **nRF52：**bootloader 写入新镜像（470 KB 的镜像约需 45 s）并启动它。
- **ESP32：**它以 **pending verify** 状态启动新镜像。在一小时内满足以下任一条件即保留新镜像：
  管理员通过 LoRa 登录（Wadamesh 会在 Install 后约 90 s 自动执行），或者中继听到
  邻居转发了它自己的 advert（启动后 20 s 发送一次，之后每 15 分钟一次），或者你
  在节点上输入 `ota confirm`。否则它会回到旧镜像。这一小时内断电也会
  导致回滚：请重新发送 .mota 文件。
- 在没有电池供电时钟的板子（nRF52 板子）上，之后要**设置时钟**：它们重启后
  回到 MeshCore 的默认日期，在设置之前其他节点会忽略它们的 advert。Wadamesh 会自动发送
  `time <seconds>`；否则请发送 `clock sync`。
- **检查：**`ver` 显示新版本，`ota image` 显示新的 body 哈希（下一个 delta 以它为基础制作），
  `ota status` 显示 `boot normal`。

`ota install` 没有应答？中继在应答后会立即重启，所以通常已经安装好了。
等一两分钟，然后用 `ver` 检查。

## 6. 故障排除

| 你看到的现象 | 含义 / 处理方法 |
|---|---|
| 发送端提示清单被拒绝（bad manifest） | 该 `.mota` 是针对其他板子或其他镜像的（将 `ota image` 与文件的基础镜像对照），或者板子无法应用其编码方式（没有 OTA bootloader 的 nRF52） |
| `busy` | 已有另一个更新处于暂存状态；先对其执行 `ota abort` |
| 传输期间断电或重启 | 无需处理：发送端会从已暂存的块继续 |
| `drops` 持续上升 | 链路不良：选择其他路由或降低速率 |
| `ota install` 之后出现 `Err - nothing complete staged` | 安装已经执行过：检查 `ver` 和 `ota status` |
| `last update rolled back`（ESP32） | 新镜像未在一小时内确认；旧镜像在运行。重新安装，并确保有管理员登录 |
| `last install failed`（nRF52） | bootloader 在写入前拒绝了它（基础镜像或编码方式不对）；旧镜像在运行 |
| nRF52 停在 bootloader 中，没有应用程序（LED 不亮，只有 UF2 驱动器或 DFU） | 写入失败，或在不支持续传的 bootloader 上被中断：通过 USB（UF2 或串口 DFU）或蓝牙 DFU 重新刷写 |

## 7. 中止

通过 CLI 发送 `ota abort`，或在升级应用中执行 ABORT，会丢弃暂存的更新。完整的更新已经存放在闪存中，重启后仍会存在，直到被安装或中止。

## CLI

| 命令 | |
|---|---|
| `get pces.ota` / `set pces.ota on\|off` | 开启或关闭通过 mesh 网络的更新。默认**关闭**|
| `ota status` | 更新、启动状态和安装器（第 4 步） |
| `ota image` | 正在运行的镜像：`<hw_id> <version> target <target_id> body <body hash> len <body length>`；delta 针对该 body 哈希制作 |
| `ota install` | 安装已完整暂存的更新并重启 |
| `ota abort` | 丢弃暂存的更新 |
| `ota confirm` | ESP32：保留处于 pending verify 状态的新镜像 |

## 自行编译完整的固件镜像

- 对板子的 `*_pces_ota` env 执行 `pio run -e <env>`：

  | 板子 | env |
  |---|---|
  | Seeed SenseCAP Solar | `SenseCap_Solar_repeater_pces_ota` |
  | Heltec MeshTower S1 V2 | `Heltec_tower_v2_repeater_pces_ota` |
  | RAK WisBlock RAK4631 | `RAK_4631_repeater_pces_ota` |
  | RAK WisBlock RAK3401 + RAK13302 1 W | `RAK_3401_repeater_pces_ota` |
  | Heltec T114（带 / 不带显示屏） | `Heltec_t114_repeater_pces_ota`, `Heltec_t114_without_display_repeater_pces_ota` |
  | B&Q Station G3 | `Station_G3_ESP32_repeater_pces_ota` |
  | Heltec WiFi LoRa 32 V3 | `Heltec_v3_repeater_pces_ota` |
  | Heltec V4 | `heltec_v4_repeater_pces_ota` |

  `EndF` 钩子（`tools/mota/pio_endf.py`）会追加
  镜像的身份信息；在 nRF52 上，它需要在 PlatformIO 自带的 Python 中安装 `intelhex`（`<platformio python> -m
  pip install intelhex`，venv 方式安装则用 `<venv>/bin/pip install intelhex`）；没有它，编译
  会停在 `.hex`。
- 只接受来自同一 env 的镜像（target id 由 env 名称派生）。OTA
  env 是板子的中继 env 加上 `-D PCES_OTA -D OTA_FLASH_STORE -D MOTA_HW_ID='"<board>"'`、
  `src/helpers/ota/` 和 `EndF` 编译后钩子；SenseCAP 还要加上
  `-D MOTA_NRF52_APP_BASE_ADDR=0x27000`（其 SoftDevice 为 S140 7.3.0）。
- nRF52 bootloader：在 bootloader 仓库（vk496/Adafruit_nRF52_Bootloader_OTAFIX，
  分支 `feature/ota-delta-apply`，打上 `tools/bootloader/` 中的补丁）中执行 `make BOARD=<board>`：`sensecap_solar_p1`、
  `heltec_t114`（T114 和 MeshTower）、`wiscore_rak4631_board`（RAK4631 和 RAK3401）。
  通过 USB 安装（将其 `update-*.uf2` 拷到 UF2 驱动器上）。发布版本中带有编译好的 bootloader。
- **可复现地编译。**delta 是根据节点运行的确切镜像制作的。一些库会把
  `__DATE__ __TIME__` 编译进镜像（RadioLib、Crypto 的 RNG：11 字节），所以每次编译都要设置 `SOURCE_DATE_EPOCH`：
  这样相同的源码和相同的值就会产生逐字节相同的镜像，delta
  可以根据重新编译的镜像制作。如果不设置，请保留每个刷写过的 `firmware.hex`（或 DFU
  `.zip` 中带有 `EndF` 的 `.bin`），并据此制作下一个 delta。
- **发布。**`PCES Release` Action（`.github/workflows/pces-release.yml`，在推送 tag 或手动 Run
  workflow 时运行）以 tag 作为版本号，编译 `tools/release/boards.json` 中的每个板子，并将
  `SOURCE_DATE_EPOCH` 设为最后一次修改了 `docs/`、`tools/`、
  `.github/` 和 `*.md` 之外任何内容的提交时间（附注 tag 可以用一行 `source-date-epoch: <seconds>` 固定该值）。对于
  每个支持通过 mesh 网络更新的板子，它会生成一个 zip，包含镜像、nRF52 OTA bootloader、
  `install.txt`、`about.txt`、`SHA256SUMS` 和 `deltas/`（从每个更早发布镜像生成的 `.mota`，
  每个都经过应用校验；大到无法暂存的列为仅限 USB），另外还为该
  发布生成 `images.json`。nRF52 bootloader 沿用最新的较早 zip 中的版本，否则取自
`tools/release/bootloaders/`。板子在 `boards.json` 中按类型列出：`nrf52_ota` 和 `esp32_ota`
支持通过 mesh 网络更新，`nrf52` 和 `esp32` 不支持，它们会得到一个包含其 USB、
蓝牙或 Wi-Fi 镜像的 `<env>_NO_OTA-<tag>.zip`。`tools/release/release.py` 负责组装全部内容。发布会保留为草稿，供检查
  后再发布。测试：`pytest tools/mota tools/release`。
