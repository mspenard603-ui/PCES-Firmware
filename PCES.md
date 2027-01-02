# PCES repeater firmware (MeshCore v1.18.0 + PCES)

Official MeshCore v1.18.0 (`81dbae592ffad40b4212bc0b37e82b38da08f4bc`) repeater firmware plus two
measurements for PCES, the Path Computation Element Service (a best-path service for MeshCore, named
after RFC 4655), on branch `main` of this repo. Specs: [`docs/pces/link-stats_protocol_spec.md`](docs/pces/link-stats_protocol_spec.md) (using `linkstats`: [`docs/pces/link-stats_using.md`](docs/pces/link-stats_using.md))
and [`docs/pces/load_protocol_spec.md`](docs/pces/load_protocol_spec.md) (using `load`: [`docs/pces/load_using.md`](docs/pces/load_using.md)); firmware updates over the mesh (the `*_pces_ota` envs): how to use them,
[`docs/pces/ota-using.md`](docs/pces/ota-using.md), and the protocol, [`docs/pces/ota_protocol_spec.md`](docs/pces/ota_protocol_spec.md). What PCES is and how it scores links: [`docs/pces/PCES_about.md`](docs/pces/PCES_about.md).

A repeater with this change measures how well it hears each neighboring repeater from the
packets it receives anyway (nothing is sent on its own), and answers one anonymous request,
`0x1C`, when the request arrives direct. It also measures the channel
load around it (own TX airtime, decoded RX airtime, how often the channel is busy, its TX queue) and
answers `0x1D` the same way. Its adverts carry feature 1 = `0xC50C`
(`0xC504` with link stats only, `0xC508` with load only). Everything else
is stock MeshCore v1.18.0 simple_repeater: once it is on air it repeats and adverts like any repeater.

**Status: beta.** Link stats have run on a SenseCAP Solar since 2026-11-18, channel load since 2026-11-21.
Firmware updates over the mesh on the SenseCAP Solar and MeshTower S1 V2 since 2026-12-04/05.
The other boards are built from the same source and not yet tested on hardware. `ver` answers
the release, e.g. `v1.18.0-pces_v1.1.0 (Build: 6 Dec 2026)`.

## Beta testing

Testers welcome, on any of the boards below. What helps most:

- **Your board runs it**: it boots, repeats, adverts, and stays up for days (uptime: `stats-core` over USB serial, or the status
  page of a MeshCore app).
- **`linkstats` and `load` look sane** after a day: neighbors you expect, SNRs that match what you know,
  load shares that make sense for your site.
- **The update path you used** worked or didn't (phone app, web flasher, OTA over Wi-Fi), with the board
  and bootloader version (`INFO_UF2.TXT` on nRF52 boards).

Report it as an issue on this repo ("Beta report" template). Nothing is collected from your repeater
unless someone sends it a direct request; to stop answering, `set pces.linkstats off` and
`set pces.load off`. To go back to stock, install stock MeshCore v1.18.0 the same way (settings are kept).

The change: new `src/helpers/LinkStats.{h,cpp}` and `src/helpers/LoadStats.{h,cpp}`; hooks in `examples/simple_repeater/MyMesh.{h,cpp}`;
`CommonCLI::buildAdvertData` gets an optional feature-1 argument. Host tests: `test/pces/test_linkstats.cpp`, `test/pces/test_loadstats.cpp`.
`git diff 81dbae5 main` shows all of it (the firmware-update code is compiled only with `-D PCES_OTA`).
`main` (2026-12-06) merges the former branches `pces-linkstats` (link stats, load, TX LED) and `pces-ota`
(firmware updates over the mesh); both are kept as they were at the merge.

## Images (GitHub release [`v1.18.0-pces_v1.1.0`](https://github.com/mspenard603-ui/PCES-Firmware/releases/tag/v1.18.0-pces_v1.1.0))

One zip per board, holding `about.txt` (what this firmware is and how it works), `install.txt` (the
steps for that board), the images and their `SHA256SUMS`. Boards without firmware updates over the
mesh have `NO_OTA` in the zip name: `<env>_NO_OTA-<tag>.zip`. An nRF52 board's DFU package is inside as
`-dfu.zip`: hand it to the DFU tool as it is. Tested on hardware: SenseCAP Solar and MeshTower S1 V2.
The others are built from the same source and not yet tested.

| board | updates over the mesh | files | use |
|---|---|---|---|
| Seeed SenseCAP Solar (nRF52840) | yes | `update-sensecap_solar_p1_bootloader-*.uf2` | the OTA bootloader: once, over USB (UF2 drive), before the repeater |
| | | `SenseCap_Solar_repeater_pces_ota-<tag>.uf2`, `-dfu.zip` | the repeater: UF2 drive, or DFU package (Bluetooth `start ota` with the nRF DFU phone app, USB serial DFU, web flasher); needs SoftDevice S140 7.3.0 |
| | | `.hex`, `deltas/` | keep the .hex: deltas over the mesh are made from it; `deltas/` holds one from every earlier release image |
| Heltec MeshTower S1 V2 (nRF52840) | yes | `update-heltec_t114_bootloader-*.uf2`, `Heltec_tower_v2_repeater_pces_ota-<tag>.uf2`, `-dfu.zip`, `.hex`, `deltas/` | as the SenseCAP (`TOWER_V2_OTA`; its factory bootloader is the T114's, HT-n5262); the 22 dBm setting gives about 29 dBm at the antenna |
| Heltec V4 (ESP32-S3, 16 MB) | yes | `heltec_v4_repeater_pces_ota-<tag>-merged.bin` | USB at 0x0 without erase: first install or update; keeps identity and settings, starts from app slot A |
| | | `-update.bin`, `deltas/` | as the Station G3. The same partition table as the earlier V4 builds: from one of those, `-update.bin` updates it (Wi-Fi `start ota` web page, or USB at 0x10000) |
| Heltec V3 (ESP32-S3, 8 MB) | yes | `Heltec_v3_repeater_pces_ota-<tag>-merged.bin` | USB at 0x0 without erase: first install or update; keeps identity and settings, starts from app slot A |
| | | `-update.bin`, `deltas/` | as the Station G3; the V3 runs at 80 MHz and installs at 240 MHz |
| B&Q Station G2 (ESP32-S3, 16 MB) | NO_OTA | `Station_G2_repeater-<tag>-update.bin`, `-merged.bin` | as the V4. Default 7 dBm = about 27 dBm out after its PA; MeshCore caps it at 19 |
| B&Q Station G3 (ESP32-S3, 16 MB) | yes | `Station_G3_ESP32_repeater_pces_ota-<tag>-merged.bin` | USB at 0x0 without erase: first install or update; keeps identity and settings, starts from app slot A. From v1.18.0-pces_v1.1.8 it brings the G3's own partition table (two 2.5 MB app slots, the filesystem unmoved): flash it once on every G3, as updates over the mesh keep the old table (`ota status`: `old table`) |
| | | `-update.bin`, `deltas/` | keep the -update.bin: deltas over the mesh are made from it (also the Wi-Fi `start ota` file); no bootloader to install. Default 7 dBm is the PA's input; its output depends on the board's PA level (PL1 / PL2) |
| RAK WisBlock RAK4631 (nRF52840) | yes | `update-wiscore_rak4631_board_bootloader-*.uf2`, `RAK_4631_repeater_pces_ota-<tag>.uf2`, `-dfu.zip`, `.hex`, `deltas/` | as the SenseCAP (`RAK4631_OTA`; bootloader drive `RAK4631`); needs SoftDevice S140 6.1.1, as RAK ships it |
| PeakMesh MicroMag (RAK4631 on a RAK19003) | yes | `PeakMesh_MicroMag_repeater-<tag>.zip`: the RAK4631's files (`RAK_4631_repeater_pces_ota-<tag>.uf2` …) | the RAK4631 build under the product's name (boards.json `same_image_as`); deltas from earlier RAK4631 zips too, so a MicroMag on the RAK4631 release updates from either |
| RAK WisBlock RAK3401 + RAK13302 1 W (nRF52840) | yes | `update-wiscore_rak4631_board_bootloader-*.uf2`, `RAK_3401_repeater_pces_ota-<tag>.uf2`, `-dfu.zip`, `.hex`, `deltas/` | as the RAK4631, whose bootloader it shares (`RAK3401_OTA`; bootloader drive `RAK4631`); needs SoftDevice S140 6.1.1; the 22 dBm setting gives about 1 W out of the RAK13302 |
| Seeed XIAO nRF52840 + Wio-SX1262 | NO_OTA | `Xiao_nrf52_repeater-<tag>.uf2`, `-dfu.zip`, `.hex` | the repeater only, over the XIAO's own UF2 bootloader (drive, DFU package or Bluetooth `start ota`, as `XIAO_NRF52_OTA`); needs SoftDevice S140 7.3.0, as Seeed ships it. For the Wio-SX1262 for XIAO module; the XIAO alone has no LoRa radio |
| Heltec T114, with display (nRF52840) | yes | `update-heltec_t114_bootloader-*.uf2`, `Heltec_t114_repeater_pces_ota-<tag>.uf2`, `-dfu.zip`, `.hex`, `deltas/` | as the SenseCAP (`T114_OTA`; bootloader drive `HT-n5262`, the MeshTower's bootloader file); needs SoftDevice S140 6.1.1 |
| Heltec T114, without display | yes | `update-heltec_t114_bootloader-*.uf2`, `Heltec_t114_without_display_repeater_pces_ota-<tag>.uf2`, `-dfu.zip`, `.hex`, `deltas/` | as the T114 with display; a delta for one build is never taken by the other |

`make_delta.exe` (Windows) is attached to the release too: it makes a `.mota` between two builds of a
board with updates over the mesh, without Python.

Releases after v1.18.0-pces1 are built by the `PCES Release` Action from a tag `vX.Y.Z-pces_vA.B.C`:
X.Y.Z the MeshCore version it is built on (changes only when MeshCore does), A.B.C the version of the
PCES additions (v1.18.0-pces1 counts as PCES v1.0.0). `ver` shows the tag; the image's packed version
carries both (docs/pces/ota_protocol_spec.md, "Versions"). Each board's zip then also holds `deltas/`: a `.mota` from every earlier
release image of that board to the new one, checked by applying it, listed by body hash in
`deltas/README.txt` and in the release's `images.json`. A pair too big to stage is listed as USB only.

Check a download: `sha256sum -c SHA256SUMS` next to the downloaded files.

## Install

### Before you start

- **Settings.** An update over a running MeshCore repeater keeps its saved settings (name,
  passwords, radio, power: prefs on the internal file system). A first install, or a full
  erase, starts from MeshCore's compile-time defaults: **869.618 MHz / 62.5 kHz / SF8**, the
  board's power (**SenseCAP Solar 22 dBm**, Heltec V4 its default), name "`<board>` Repeater",
  admin password **`password`**. Set them before it goes on air.
- **Keep a stock image** for the board, to go back to: MeshCore v1.18.0 from
  [flasher.meshcore.co.uk](https://flasher.meshcore.co.uk) or the MeshCore releases.

### Seeed SenseCAP Solar: over the air (BLE), from an iPhone

Worked on a SenseCAP Solar with bootloader 0.9.2-OTAFIX2.2-BP1.3 (2026-11-21).

1. On the phone: Nordic's **nRF Device Firmware Update** app. In its Settings: **Packet Receipt
   Notifications on, number of packets 8** (the default, off, can outrun the bootloader). Put
   `SenseCap_Solar_repeater_pces_ota-v1.18.0-pces_v1.1.0-dfu.zip` in Files, as a zip. **Set Auto-Lock to Never** for
   the update: a locked phone stalls it.
2. On the node, as admin (USB serial, or a MeshCore app's remote CLI): `start ota`
   (reply `OK - mac: …`; advertises as **`SENSECAP_SOLAR_OTA`**).
3. In the app: the zip (Distribution packet), the `SENSECAP_SOLAR_OTA` device, **Upload**; phone within
   a meter, app on screen, about 4 minutes. The LED blinks blue very fast during the transfer.
4. If the app loses the node right after it starts (the bootloader may come up on another BLE address,
   OTAFIX issue #63), or the transfer stops: press RST once. With the old image partly erased the
   bootloader comes up in BLE mode by itself (fast blue blink, **`SCAP_DFU`**); pick that device and
   Upload again.
5. Afterwards: slow blue blink, then check (below).

### Seeed SenseCAP Solar: BLE from a Windows PC (failed here, not recommended)

[nrf_dfu_py](https://github.com/recrof/nrf_dfu_py) / `NordicDFU-Windows-x64.exe` failed twice on a
SenseCAP Solar (2026-11-18 and 2026-11-21, PRN 8): the tool reports success, the image in flash is
byte-identical to `firmware.bin` (read back from `CURRENT.UF2`), yet the node stays in the bootloader
(fast blue blink, `SCAP_DFU`). The bootloader's "valid app" flag in its settings page (0xFF000) was
not written. In OTA mode OTAFIX 2.2 erases that page and writes it again as two SoftDevice flash
operations after the disconnect; a reset between them leaves it blank. Suspected, not proven: the
bootloader's disconnect handler (`dfu_transport_ble.c`, `sd_ble_gatts_sys_attr_get` under
`APP_ERROR_CHECK`) resets when the Windows client left no system attributes (reported:
[OTAFIX #64](https://github.com/oltaco/Adafruit_nRF52_Bootloader_OTAFIX/issues/64)). Recovery: USB (below);
settings and identity are kept.

Holding the user button while pressing RST did not enter BLE DFU mode on our node (the bootloader
reads P1.01); use `start ota`.

### Over USB with the MeshCore web flasher (both boards, easiest)

Chrome or Edge on a computer (Web Serial). At [flasher.meshcore.co.uk](https://flasher.meshcore.co.uk) pick
**Custom Firmware** and choose the file; keep its name as it is:

- SenseCAP Solar: `SenseCap_Solar_repeater_pces_ota-v1.18.0-pces_v1.1.0-dfu.zip`, as it is (serial DFU; the flasher's
  **Enter DFU mode** button, or double-press reset).
- Heltec V4: `…-merged.bin`, for a first install. To update over USB without erasing, use esptool (below):
  the flasher erases the whole flash for a `-merged.bin`. The flasher goes by the name: a file ending in `-merged.bin` is written at 0x0 after
  erasing the whole flash (it warns first).

Don't use **Erase Flash** unless you mean to wipe the node's identity and settings.

### Seeed SenseCAP Solar: over USB, from the command line

1. Double-press its reset button: the bootloader starts (a USB drive and serial port appear).
2. `adafruit-nrfutil dfu serial --package SenseCap_Solar_repeater_pces_ota-v1.18.0-pces_v1.1.0-dfu.zip -p <port> -b 115200`
   (`pip install adafruit-nrfutil`; `<port>` is COMx on Windows, `/dev/ttyACM0` on Linux).
   Windows: find the port after the double press (Device Manager > Ports (COM & LPT), or PowerShell
   `[System.IO.Ports.SerialPort]::GetPortNames()`); the bootloader's COM number can differ from the firmware's.

### Heltec V4: over the air (Wi-Fi)

For a V4 already running a MeshCore repeater:

1. Log in as admin, send `start ota`. It answers `Started: http://192.168.4.1/update` and opens a
   Wi-Fi access point **`MeshCore-OTA`**.
2. Join `MeshCore-OTA` from a phone or laptop, open `http://192.168.4.1/update`, upload
   `heltec_v4_repeater_pces_ota-<tag>-update.bin`. It restarts when done. The web page writes the
   other app slot, so this works whichever slot the V4 runs from.

### Heltec V4: over USB, from the command line

- First install or update:
  `esptool.py --chip esp32s3 write_flash 0x0 heltec_v4_repeater_pces_ota-<tag>-merged.bin`, without
  erasing (hold BOOT while plugging in if it doesn't connect). It keeps identity and settings, and
  starts the board from app slot A whichever slot an update over the mesh left it on.
- Don't write the `-update.bin` at 0x10000 on a V4 that has been updated over the mesh: it may be running
  from the other slot and would go on booting that one. From an earlier (NO_OTA) V4 build it is fine:
  `esptool.py --chip esp32s3 write_flash 0x10000 heltec_v4_repeater_pces_ota-<tag>-update.bin`.
- Windows: `pip install esptool`, then the same with `python -m esptool --chip esp32s3 --port COM5 …`
  (the port from Device Manager > Ports (COM & LPT); no driver needed on Windows 10/11).
- Checksums on Windows: `certutil -hashfile <file> SHA256`, compared with `SHA256SUMS`.

### After installing: check

| command | expect |
|---|---|
| `ver` | `v1.18.0-pces_v1.1.0 (Build: 6 Dec 2026)` (the release you installed) |
| `get pces.linkstats` | `> on` |
| `get pces.load` | `> on` |
| `get freq`, `get radio`, `get tx` | your mesh's settings (set them if a first install) |
| `linkstats` | `0 links` at first; neighbors appear as packets are heard (relayed floods, zero-hop repeater adverts) |

## CLI (admin, on the repeater)

| command | |
|---|---|
| `get pces.linkstats` / `set pces.linkstats on\|off` | default on; off: no samples, no answers, no marker (from the next advert). Saved in `/pces_ls` |
| `linkstats [N]` | the table, highest weight first, from entry N: `key snr/sd wW age`; `key?` = a hash not resolved yet (the neighbor not heard advertising since the restart, or a hash several share). Over the air the first line is a legend (`N links: key SNR/sd dB, w=weight, age`) and about 4 rows fit; a last line `more: linkstats N` gives the command for the rest. Step by step in [`docs/pces/link-stats_using.md`](docs/pces/link-stats_using.md) |
| `linkstats clear` | empty the table |
| `get pces.load` / `set pces.load on\|off` | default on; off: no sampling, no answers to `0x1D`, marker bit `0x0008` off (from the next advert). Saved in `/pces_ls` (2nd byte; a 1-byte file from a build without load reads as on) |
| `load` | percent of time spent on TX / RX (decoded) / channel busy, then queue avg/max, for `1m` `15m` `1h` `24h` and `peak-Nh` (the busiest complete hour of the day, N hours ago). After a restart a window covers only the complete minutes / hours so far: a short one says so (`15m(4)`, `24h(3h)`), one that would repeat the window before it is left out, and `peak` appears from 2 hours. Step by step in [`docs/pces/load_using.md`](docs/pces/load_using.md) |
| `load clear` | empty the load history |
| `get pces.reserve` / `set pces.reserve <0-100>` | airtime reserve for region-scoped floods: under load, unscoped floods are dropped before scoped ones, the busiest unscoped senders first. Default **0** (off). Saved in `/pces_ls` (5th byte). More in [`docs/pces/airtime-reserve_protocol_spec.md`](docs/pces/airtime-reserve_protocol_spec.md); step by step in [`docs/pces/airtime-reserve_using.md`](docs/pces/airtime-reserve_using.md) |
| `get pces.reserve.fair` / `set pces.reserve.fair on\|off` | the reserve's heavy-sources-first stage; default **on**, off: the reserve behaves as in v1.1.1. Saved in `/pces_ls` (6th byte; a shorter file reads as on) |
| `get pces.reserve.stats` | since the restart or `clear stats`: floods passed (`pass_scoped`, `pass_unscoped`), unscoped dropped from heavy sources (`drop_heavy`) and past the hard limit (`drop_tx`, `drop_ch`), `airtime_saved` |
| `get pces.reserve.load` | the reserve's inputs over the last minute: `1min_load_tx` (own TX / duty-cycle allowance) and `1min_load_ch` (own TX + decoded packets / 60 s) |
| `get pces.reserve.top` | the three busiest sources of unscoped floods in the last minute: demand / forwarded / soft limit in ms (counted even when the reserve is 0) |
| `get pces.reserve.throttle` / `set pces.reserve.throttle on\|off` | persistent sources: one active in at least 9 of the last twelve 5-minute slots with at least 3 % of the hour's unscoped airtime is held to 2 % of it, in the heavy-sources-first stage only. Default **on**; acts only with the reserve above 0 and `pces.reserve.fair` on. Saved in `/pces_ls` (7th byte; a shorter file reads as on) |
| `get pces.bridge` / `set pces.bridge on\|off` / `set pces.bridge.reach <km>` / `set pces.bridge.link <km>` | bridge guard (docs/pces/bridge-guard_protocol_spec.md): a flood advert from farther than reach + (links - 1) x link km (defaults 400, 150) is not relayed, and the 2-byte-or-wider hops that far adverts from 2 origins came through (and no advert from within reach km) are learned: floods through them are not relayed for a day. Needs the repeater's position. Default **off**. Saved in `/pces_ls` (bytes 8 to 12; a shorter file reads as off, 400, 150) |
| `get pces.standby` / `get pces.standby.cfg` / `get pces.standby.key` / `set pces.standby <key>\|off` / `set pces.standby.<floods\|window\|ratio\|floods_n\|margin\|advert\|recover> <value>` | standby repeater (docs/pces/standby_protocol_spec.md): watching the primary (8+ hex digits of its key; its full key pinned from its first advert heard directly, or at once from all 64), it relays no floods (all, or unscoped only) while the primary is healthy, and takes over when the primary stops relaying the floods it heard (so few relays that a primary at ratio x its baseline would do that badly less than 1 in 10,000 times, over floods_n, 2x, 4x ... up to 200 floods; defaults 0.5, 20, window 4 s), its link margin from link stats stays under margin dB for 15 min (default 0), or no new advert comes for advert hours (default 0 = off; only adverts heard directly, from the pinned key, newer than the last; the first after a start no older than advert hours, 24 h when off, by a set clock). Starts active; stands down after recover minutes healthy (default 120). Direct packets always relayed. Advert marker bit 0x0020 while standing by. Default **off**. Saved in `/pces_ls` (bytes 13 to 24, the pinned key 25 to 56; a shorter file reads as off / not pinned) |
| `get phycrcfix.tail` / `set phycrcfix.tail off\|count\|on` / `phycrcfix.tail.clear` | packet guard, tail check (docs/pces/packet-guard_protocol_spec.md): a flood of an encrypted type (16+ bytes) that misses the stock seen-table but matches a seen flood in all but its last two payload bytes (MeshCore #4040: damage the LoRa CRC misses) is counted (`count`) or also treated as seen (`on`: not relayed). A second 160-entry table of 8-byte keys (PcesMeshTables). Default **on** (also with a `/pces_ls` from before v1.1.9, too short to hold it). Saved in `/pces_ls` (byte 58: 0 off, 1 count, 2 on) |
| `get phycrcfix.chan` / `set phycrcfix.chan off\|count\|on` / `get phycrcfix.chan.tags` / `set phycrcfix.chan.tags <names>\|none` / `phycrcfix.chan.clear` | packet guard, channel check: a flood group text on Public or a listed hashtag channel (up to 7, `/pces_ch`) whose MAC fails but whose blocks before the last decrypt to readable text is counted or not relayed; its tail key is forgotten so the intact copy passes. Default **on**. Saved in `/pces_ls` (byte 59). Marker bit 0x0040 while either check is on |
| `get prune` / `set prune off\|count\|on` / `get prune.from` / `set prune.from <hashes>\|none` / `get prune.expire` / `set prune.expire <h>` / `prune.clear` | flood pruning (docs/pces/flood-prune_protocol_spec.md, a test): a flood whose last hop (the newest path hash) starts with a listed 2- or 3-byte hash (up to 16) is counted (`count`) or not relayed (`on`). From v1.1.11 also purge on hear: a listed hop's copy heard while this repeater's own relay of the same flood is still queued drops that relay (`get prune` shows `queued` / `purged`). Never: direct packets, empty paths, 1-byte path hashes. The list lapses `prune.expire` hours after it was set (default 48, 0 never; with a lapse it needs a set clock). Default **off**. Saved in `/pces_pr` (mode, lapse, set time, list). Marker bit 0x0080 while on and in force. Guests may run the `get` |
| `get prune.server` / `prune.server.clear` / `prune.server.ask` | while `prune` is count or on, the first PCES server advert heard (marker bit 0x0002, valid signature) pins that server (`/pces_ps`); the repeater asks it for its list with anonymous request 0x1F, direct along the advert path reversed, never flooded, 2 min after a route is known and then every 12 h (a miss: 1 h, doubling to 12 h), and takes an answer only with the server's Ed25519 signature over its own key, the request tag and the list (docs/pces/PCES_protocol_spec.md 8a). Each answer replaces `prune.from`. Guests may run the `get` |
| `pces.bridge.list` / `pces.bridge.clear` | the marked hops (`HHHH o=origins d=dropped Nh`), newest first; forget them and the counts (RAM only, a reboot does too) |
| `get minhash` / `set minhash 1\|2\|3` | the smallest path hash size relayed (the size the sender's companion chose with path.hash.mode; relays keep it). 2: floods with 1-byte paths are not relayed, 3: only 3-byte. Every sender still on 1-byte paths (the companion default) loses this repeater: channel messages, DMs, ACKs, adverts. Direct packets never filtered. `get` shows the floods dropped since the restart or `clear stats`. Default **1** (off). Saved in `/pces_ls` (byte 57; 0 or a shorter file reads as 1). Guests may run the `get` |
| `get pces.reserve.hour` | the persistent sources (up to three): slots active of 12, share of the hour's unscoped airtime, demand / forwarded over the hour in ms; `held` = floods dropped for being over their share since the restart or `clear stats` (also in `drop_heavy`). Worked out whatever the switches say |
| `get txled` / `set txled on\|off` | the blue TX LED (SenseCAP Solar; other boards answer `n/a`); default on, off: dark while transmitting. Saved in `/pces_ls` (4th byte; the 3rd is `pces.ota`) |
| `get pces.ota` / `set pces.ota on\|off` | `*_pces_ota` builds only: firmware updates over the mesh. Default **off**; on: answers `0x1E` from an admin, marker bit `0x0010`. Saved in `/pces_ls` (3rd byte) |
| `ota status` | `*_pces_ota` builds: what is staged (state, blocks, version), the boot state, and on nRF52 `bl: ok` or why it can't install |
| `ota image` | `*_pces_ota` builds: the running image, `<board> <version> target <id> body <hash> len <bytes>`; a delta is made for that body hash |
| `ota install` / `ota abort` | install the complete staged firmware and reboot / drop it. More in [`docs/pces/ota-using.md`](docs/pces/ota-using.md) |
| `ota confirm` | ESP32 `*_pces_ota` builds: keep a new image that is pending verify (an admin login over LoRa or its own advert relayed does the same) |

Over USB serial, `linkstats` prints every entry with RSSI and sample count, and `load` adds the
held-by-airtime-budget share and the packet counts (rx, tx, flood, dup, err) per window.

Load sampling: the RSSI is read 20 times a second while the radio is receiving (never while it
transmits, nor before the noise floor is calibrated) and counts as busy above the noise floor + 6 dB.
A LoRa packet weaker than that (SNR below about +5 dB) doesn't register as busy; the decoded RX share
covers those it decodes. One minute is kept per bucket for the last hour, one hour for the last day:
about 3.4 kB of RAM. Nothing is sent.

Battery: no wake-ups are added. With `powersaving` off (the default) the MCU runs its loop
continuously and the radio receives continuously anyway; the RSSI reads add about 1 ms of SPI work a
second. With `powersaving on` the MCU sleeps between radio events: busy is then not sampled (its
share reads "-", answer flag bit 3), the counter-based shares (TX, RX, queue, counts) still are.

## Firmware updates over the mesh (beta)

Built by the `*_pces_ota` envs, which are the release images of the boards marked "yes" in the table above. A station logged in as the repeater's
admin sends it a firmware delta (`.mota`) over LoRa, a block of 1 KB at a time, direct along a route the
station chooses and never flooded; the repeater checks every block against the manifest, keeps what it
has across a reboot, and installs only on `ota install` (which checks every block again first). Nothing
is answered unless `set pces.ota on`.

- **nRF52 (SenseCAP Solar, MeshTower S1 V2, RAK4631, RAK3401, T114):** needs the OTA bootloader
  (vk496/Adafruit_nRF52_Bootloader_OTAFIX, branch `feature/ota-delta-apply`, with the resume patch in
  `tools/bootloader/`; boards `sensecap_solar_p1`, `heltec_t114` for the T114 and the MeshTower, whose
  factory bootloader is the T114's, and `wiscore_rak4631_board` for the RAK4631 and the RAK3401), installed once over USB. In-place
  deltas only, **no rollback**: a failed write needs USB or BLE at the node, so update only repeaters
  someone can reach, with an image that has run on a bench unit.
- **ESP32 (Station G3, Heltec V3, Heltec V4):** A/B slots, rollback until the new image is confirmed.
  Run on air on the G3, the V3 and the V4 (2026-12-18, one update over one relay).
- On air: SenseCAP Solar (2026-12-04/05) and MeshTower S1 V2 (2026-12-05/06), several updates over one
  relay, power cut mid-transfer, wrong-board and wrong-base files refused; RAK3401 (2026-12-16), one
  update over one relay. How to use it:
  [`docs/pces/ota-using.md`](docs/pces/ota-using.md); the protocol and the test record:
  [`docs/pces/ota_protocol_spec.md`](docs/pces/ota_protocol_spec.md).

## Build

```
pio run -e heltec_v4_repeater
# a larger packet pool for a busy hub (stock 32; about 260 bytes of heap each):
PLATFORMIO_BUILD_FLAGS="-D PACKET_POOL_SIZE=64" pio run -e heltec_v4_repeater
pio run -e SenseCap_Solar_repeater
pio run -e RAK_4631_repeater          # and Heltec_v3_repeater, Heltec_t114_repeater,
                                      # Heltec_t114_without_display_repeater,
                                      # Station_G2_repeater, Xiao_nrf52_repeater
```

Output in `.pio/build/<env>/`: `firmware.bin` (ESP32) or `firmware.zip` / `.hex` (nRF52).
Building one env wipes the others' output there. The V4 merged image is made with:

```
esptool.py --chip esp32s3 merge_bin -o firmware-merged.bin --flash_mode keep --flash_freq keep --flash_size keep \
  0x0 bootloader.bin 0x8000 partitions.bin \
  0xe000 ~/.platformio/packages/framework-arduinoespressif32/tools/partitions/boot_app0.bin 0x10000 firmware.bin
```

nRF52 `.uf2`: `uf2conv.py -c -f 0xADA52840 firmware.hex` (Adafruit nRF52 package).

Flash used (2026-11-21): SenseCAP Solar 46.5 %, RAK4631 55.5 %, T114 50.2 % / 46.3 % (without display),
Heltec V3 35.5 %, Heltec V4 18.1 %, Station G2 93.0 % (of its 1.25 MB app partition).
RAM for the additions: about 1 KB (link stats) + 3.4 KB (load). No compiler warnings from the changed files.

## New MeshCore release

`git fetch upstream --tags && git rebase --rebase-merges --onto <new tag> 81dbae5 main`, build, run the
host test, check on a bench node, then a new release (`v<MeshCore version>-pces_v<PCES version>`).

## Test

```
g++ -std=c++17 -I src/helpers -o /tmp/t test/pces/test_linkstats.cpp src/helpers/LinkStats.cpp && /tmp/t
g++ -std=c++17 -I src/helpers -o /tmp/tl test/pces/test_loadstats.cpp src/helpers/LoadStats.cpp && /tmp/tl
g++ -std=c++17 -I src/helpers -o /tmp/tb test/pces/test_bridgeguard.cpp src/helpers/BridgeGuard.cpp && /tmp/tb
g++ -std=c++17 -I src/helpers -o /tmp/ts test/pces/test_standby.cpp src/helpers/StandbyWatch.cpp && /tmp/ts
g++ -std=c++17 -I src/helpers -o /tmp/tg test/pces/test_guestcli.cpp src/helpers/PcesGuestCli.cpp && /tmp/tg
g++ -std=c++17 -I src/helpers -o /tmp/tf test/pces/test_pathhashfilter.cpp src/helpers/PathHashFilter.cpp && /tmp/tf
g++ -std=c++17 -I src/helpers -o /tmp/tp test/pces/test_packetguard.cpp src/helpers/PacketGuard.cpp && /tmp/tp
```
