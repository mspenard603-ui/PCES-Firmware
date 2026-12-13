# LoRa-OTA: Updating repeater firmware over the mesh 

🌐 [Español](ota-using.es.md) · [Français](ota-using.fr.md) · [Deutsch](ota-using.de.md) · [日本語](ota-using.ja.md) · [简体中文](ota-using.zh.md) (machine translations)

## Overview 
With PCES repeater firmware a repeater can take a firmware update over LoRa: a station logged in as
its admin sends it a `.mota` file block by block, the repeater checks and keeps every block, and it
installs only when the admin types `ota install`. The station sends these blocks **direct** along a route it chooses,
**never floods**, and **paces itself** to an airtime budget you set ("windows").

This page is the operator's side: what you need, how to send an update, how to read the repeater's
answers, and what to do when something goes wrong. The protocol itself, for anyone writing a sender or
receiver, is in [`ota_protocol_spec.md`](ota_protocol_spec.md).


## Supported Hardware

| Board | Platform | How it installs | Room for a `.mota` |
|---|---|---|---|
| Seeed SenseCAP Solar | nRF52 | OTA bootloader (`sensecap_solar_p1`), no rollback | 84 KB |
| Heltec MeshTower S1 V2 | nRF52 | OTA bootloader (`heltec_t114`), no rollback | 88 KB |
| RAK WisBlock RAK4631 | nRF52 | OTA bootloader (`wiscore_rak4631_board`), no rollback | 88 KB |
| RAK WisBlock RAK3401 + RAK13302 1 W | nRF52 | the RAK4631's OTA bootloader, no rollback | 88 KB |
| Heltec T114 (with / without display) | nRF52 | OTA bootloader (`heltec_t114`), no rollback | 88 KB |
| B&Q Station G3 | ESP32 | A/B app slots, rollback | about 56 KB |
| Heltec WiFi LoRa 32 V3 | ESP32 | A/B app slots, rollback | about 2 MB |
| Heltec V4 | ESP32 | A/B app slots, rollback | about 5 MB |

- **No rollback (nRF52):** the bootloader writes the new image over the old one. If that write fails,
  the node needs USB or Bluetooth DFU on site, so update only repeaters someone can reach, with an image
  that has run on a bench unit. With the resume bootloader (`ota status` says `bl: ok, resumes`), a
  power cut during the write is finished at the next power-on.
- **Rollback (ESP32):** the new image goes into the other app slot. It must be confirmed within an hour
  (step 5), or the repeater goes back to the old image by itself.
- **Room for a `.mota`:** the largest delta the board can stage. A version-only change is 1 or 2
  blocks; a larger code change can be tens of KB (on ESP32, LZMA compression keeps it small). A delta
  too big to stage is USB only.
- The details of each board (flash layout, bootloader pins, what was tested) are in the spec's
  appendix A.

## 1. Bench Prepare the Repeater

1. Install the board's bootloader and repeater software over USB (its release zip has `install.txt`).
2. Turn updates on: `set pces.ota on` (default **off**: until then the repeater answers no update
   requests). 
3. Check: `ota status` should say `ota on, idle; boot normal;` and then `slots: A/B` (ESP32) or
   `bl: ok, resumes` (nRF52). Anything else after `bl:` means it can't install yet (step 4).
4. Field deploy your repeater

## 2. Get the right `.mota` Delta File

A delta is made for one exact hardware and repeater firmware combination. Ask the repeater which one it runs. For example:

```
ota image
> Heltec_t114 1.18.0-pces_v1.1.2 target 517ea76a body c4714b3031e9823d len 425340
```

The `body` hash is what matters for .mota delta file generation (the version is for people). You have two options.
Use the .mota file(s) provided within the board .zip file or generator your own file:

- **Included Deltas:** each board's zip has a `deltas/` folder, a `.mota` from every earlier release image to the
  new one, and `deltas/README.txt` lists them by body hash. A pair listed without a `file` is too big to stage: USB only.
- **Generate a Delta:** For Windows, `make_delta.exe OLD NEW -o your.mota` from the release->assets page subsection. Or,
use`tools/mota/make_delta.py ` with the same arguments. It checks the delta by applying it, and exits with status 2 when
it is too big to stage.

## 3. Send the Delta File

1. Establish a direct path to the repeater to be upgraded; login as admin for a MeshCore path or use PCES Find Best Path
2. Select the .mota file required for upgrading your repeater
3. Select how many data windows in an hour (i.e., the airtime burden) you would like to use (60/hr is fastest)
4. Click Start/Send

| **Firmware on the home screen** | **The file checks out** | **Select repeater and route** | **Windows per hour, then Start** |
|---|---|---|---|
| ![Firmware tile](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-1-home.png) | ![File checked](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-2-file.png) | ![Repeater and route](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-3-repeater.png) | ![Budget and Start](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-4-start.png) |
 
- What to expect over one relay at SF7 / 62.5 kHz: a 13-block delta at 60 windows an hour took about
26 minutes, a 20-block one about an hour.
- Each DATA window is about 4.5 s on air at each transmitter on
the path.
- A transfer survives the sender restarting and the repeater rebooting: it carries on from the
blocks already staged.

## 4. Monitor Progress

Once started the OTA upgrade will progress with the following steps:
1. Send a manifest of data needed. Then the hashes of those data blocks ("leaves")
2. Check if there are already data blocks of this manifest on hand (a resume)
3. Send and stage the data blocks

Status on the repeater side can be checked using `ota status`. Some example outputs:

```
ota on, idle; boot normal; bl: ok, resumes
ota on, receiving 12/32 blocks, leaves 32, drops 0, 3CA8FC77 1.18.0-pces_v1.1.2 delta; boot normal; bl: ok, resumes
ota on, complete 32/32 blocks, leaves 32, drops 0, 3CA8FC77 1.18.0-pces_v1.1.2 delta; boot normal; bl: ok, resumes
ota on, idle; boot pending verify, 47 min left; slots: A/B
ota on, idle; boot normal, confirmed by own advert relayed; slots: A/B
```
These represent the different states your repeater could be in: Idle, in the process of receiving blocks, fully staged and awaiting install, installed but
awaiting confirmation to prevent rollover and confirmed.

| **Sending blocks** | **Staged and checked** | **Install, after you confirm** | **Installed, confirmed** |
|---|---|---|---|
| ![Sending blocks](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-5-sending.png) | ![Ready to install](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-6-staged.png) | ![Install button](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-7-install.png) | ![Installed](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-8-installed.png) |

### Interpreting what `ota status` is reporting

`ota on` / `ota off` is `set pces.ota`. Then `idle` when nothing is staged, else
`<state> <have>/<total> blocks, leaves <n>, drops <n>, <id> <version> full|delta`:

| State | Meaning |
|---|---|
| `idle` | nothing staged |
| `manifest` | a sender has started; the update's description (size, target, hashes) is arriving |
| `leaves` | the check hashes are arriving (4 bytes per block). After a reboot mid-transfer it comes back here: the hashes were in RAM, the received blocks are kept |
| `receiving` | blocks are arriving |
| `complete` | every block is in and checked: ready for `ota install` |
| `failed` | the update was refused or dropped; the sender has to start again (`ota abort`, then send again) |

| Receiving Fields | Meaning |
|---|---|
| `12/32 blocks` | blocks (1 KB each) received, of the total |
| `leaves 32` | check hashes received; a block can only be checked once its hash is in |
| `drops 0` | blocks thrown away because they didn't match their hash (damaged on the way; they are sent again). A count that keeps climbing points to a bad link |
| `3CA8FC77` | the first 4 bytes of the update's id, to tell transfers apart |
| `1.18.0-pces_v1.1.2` | the version the update installs (`?` until known) |
| `delta` / `full` | a change from the image it runs now, or a whole image |

| Boot Fields | Meaning |
|---|---|
| `normal` | running as usual |
| `normal, confirmed by <how>` | ESP32, first boot after an install: the new image is kept. `<how>`: `admin login`, `own advert relayed` (another repeater repeated its advert, so it transmits and receives) or `ota confirm` |
| `pending verify, N min left` | ESP32: the new image is on trial; without a confirmation in time it goes back to the previous image |
| `last update rolled back` | ESP32: the last new image wasn't confirmed; the previous one runs again |
| `last install failed` | nRF52: the bootloader refused the update before writing; the old image still runs |

| Install Fields | Meaning |
|---|---|
| `slots: A/B` | ESP32: no special bootloader needed; rollback works |
| `bl: ok, resumes` | nRF52: the OTA bootloader with resume: a power cut during the install finishes at the next power-on |
| `bl: ok` | nRF52: an OTA bootloader without resume (or firmware too old to report it): works, but a power cut during the install needs USB |
| `bl: no OTA bootloader` | nRF52: the stock bootloader; updates are refused before any block is sent. Install the OTA bootloader over USB |
| `bl: too old` | nRF52: an OTA bootloader that can't apply this kind of update |
| `bl: built for another app start` | nRF52: this firmware was built for another SoftDevice layout than the board has |

## 5. Install

**!First and foremost make sure you have good margin on your battery!**

`ota on, complete 32/32 blocks, leaves 32, drops 0, 3CA8FC77 1.18.0-pces_v1.1.2 delta; boot normal; bl: ok, resumes`

When `ota status` says `complete`, send `ota install`. The repeater checks every block again, answers `OK - ...`, and restarts.

Or, monitor and install using Wadamesh:

| **Staged and checked** | **Install, after you confirm** | **Installed, confirmed** |
|---|---|---|
| ![Ready to install](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-6-staged.png) | ![Install button](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-7-install.png) | ![Installed](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-8-installed.png) |


- **nRF52:** the bootloader writes the new image (about 45 s for a 470 KB image) and boots it.
- **ESP32:** it boots the new image **pending verify**. It is kept when, within the hour, either an
  admin logs in over LoRa (Wadamesh does this by itself about 90 s after Install), or the repeater hears
  its own advert relayed by a neighbour (it sends one 20 s after the boot, then every 15 minutes), or you
  type `ota confirm` at the node. Otherwise it goes back to the old image. A power cut in that hour also
  rolls back: resend the .mota file again.
- **Set the clock** afterwards on boards without a battery-backed clock (the nRF52 boards): they come
  back at MeshCore's default date, and other nodes ignore their adverts until it is set. Wadamesh sends
  `time <seconds>` by itself; otherwise send `clock sync`.
- **Check:** `ver` shows the new version, `ota image` the new body hash (the next delta is made from it),
  `ota status` `boot normal`.

No answer to `ota install`? The repeater restarts right after it answers, so it has usually installed.
Wait a minute or two and check with `ver`.

## 6. Troubleshooting

| you see | what it means / what to do |
|---|---|
| The sender says the manifest was refused (bad manifest) | the `.mota` is for another board or another image (check `ota image` against the file's base), or the board can't apply its codec (nRF52 without the OTA bootloader) |
| `busy` | another update is staged; `ota abort` it first |
| A power cut or reboot during the transfer | nothing to do: the sender carries on from the blocks already staged |
| `drops` keeps climbing | a bad link: choose another route or a lower rate |
| `Err - nothing complete staged` after `ota install` | an install already ran: check `ver` and `ota status` |
| `last update rolled back` (ESP32) | the new image wasn't confirmed within the hour; the old one runs. Install again and make sure an admin logs in |
| `last install failed` (nRF52) | the bootloader refused it before writing (wrong base or codec); the old image runs |
| nRF52 stuck in the bootloader, no app (LED dark, UF2 drive or DFU only) | the write failed, or was cut on a bootloader without resume: reflash over USB (UF2 or serial DFU) or Bluetooth DFU |

## 7. Abort

Sending `ota abort` via CLI or ABORT from an upgrade app drops the staged update. A complete update is already in flash and comes back after a reboot until it is installed or aborted.

## CLI

| Command | |
|---|---|
| `get pces.ota` / `set pces.ota on\|off` | updates over the mesh on or off. Default **off**|
| `ota status` | the update, the boot state and the installer (step 4) |
| `ota image` | the running image: `<hw_id> <version> target <target_id> body <body hash> len <body length>`; a delta is made for that body hash |
| `ota install` | install the complete staged update and restart |
| `ota abort` | drop the staged update |
| `ota confirm` | ESP32: keep a new image that is pending verify |

## Building your own complete firmware images

- `pio run -e <env>` for a board's `*_pces_ota` env:

  | board | env |
  |---|---|
  | Seeed SenseCAP Solar | `SenseCap_Solar_repeater_pces_ota` |
  | Heltec MeshTower S1 V2 | `Heltec_tower_v2_repeater_pces_ota` |
  | RAK WisBlock RAK4631 | `RAK_4631_repeater_pces_ota` |
  | RAK WisBlock RAK3401 + RAK13302 1 W | `RAK_3401_repeater_pces_ota` |
  | Heltec T114 (with / without display) | `Heltec_t114_repeater_pces_ota`, `Heltec_t114_without_display_repeater_pces_ota` |
  | B&Q Station G3 | `Station_G3_ESP32_repeater_pces_ota` |
  | Heltec WiFi LoRa 32 V3 | `Heltec_v3_repeater_pces_ota` |
  | Heltec V4 | `heltec_v4_repeater_pces_ota` |

  The `EndF` hook (`tools/mota/pio_endf.py`) appends
  the image's identity; on nRF52 it needs `intelhex` in PlatformIO's own Python (`<platformio python> -m
  pip install intelhex`, or `<venv>/bin/pip install intelhex` for a venv install); without it the build
  stops at the `.hex`.
- Only images from the same env are accepted (the target id is derived from the env name). An OTA
  env is the board's repeater env plus `-D PCES_OTA -D OTA_FLASH_STORE -D MOTA_HW_ID='"<board>"'`,
  `src/helpers/ota/` and the `EndF` post-build hook; the SenseCAP adds
  `-D MOTA_NRF52_APP_BASE_ADDR=0x27000` (its SoftDevice is S140 7.3.0).
- nRF52 bootloaders: `make BOARD=<board>` in the bootloader repo (vk496/Adafruit_nRF52_Bootloader_OTAFIX,
  branch `feature/ota-delta-apply`, with the patches in `tools/bootloader/`): `sensecap_solar_p1`,
  `heltec_t114` (the T114 and the MeshTower), `wiscore_rak4631_board` (the RAK4631 and the RAK3401).
  Install it over USB (its `update-*.uf2` onto the UF2 drive). The release carries them built.
- **Build reproducibly.** A delta is made from the exact image a node runs. Libraries compile
  `__DATE__ __TIME__` into the image (RadioLib, Crypto's RNG: 11 bytes), so set `SOURCE_DATE_EPOCH` for
  every build: the same source and the same value then give the same image, byte for byte, and a delta
  can be made from a rebuild. Without it, keep each flashed `firmware.hex` (or the `.bin` in the DFU
  `.zip`, which carries `EndF`) and make the next delta from it.
- **Releases.** The `PCES Release` Action (`.github/workflows/pces-release.yml`, on a pushed tag or Run
  workflow) builds every board in `tools/release/boards.json` with the tag as version and
  `SOURCE_DATE_EPOCH` set to the time of the last commit that changed anything outside `docs/`, `tools/`,
  `.github/` and `*.md` (an annotated tag can pin it with a line `source-date-epoch: <seconds>`). For
  each board with updates over the mesh it makes one zip with the images, the nRF52 OTA bootloader,
  `install.txt`, `about.txt`, `SHA256SUMS` and `deltas/` (a `.mota` from each earlier release image,
  each checked by applying it; one too big to stage is listed as USB only), plus `images.json` for the
  release. The nRF52 bootloader is carried over from the newest earlier zip, else taken from
`tools/release/bootloaders/`. Boards are listed by kind in `boards.json`: `nrf52_ota` and `esp32_ota`
have updates over the mesh, `nrf52` and `esp32` don't and get a `<env>_NO_OTA-<tag>.zip` with their USB,
Bluetooth or Wi-Fi images. `tools/release/release.py` assembles it all. The release is left as a draft to check
  and publish. Tests: `pytest tools/mota tools/release`.
