# LoRa-OTA: Updating repeater firmware over the mesh 

🌐 [Español](#translation-es) · [Français](#translation-fr) · [Deutsch](#translation-de) · [日本語](#translation-ja) · [简体中文](#translation-zh) (machine translations, at the end of this page)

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
| B&Q Station G3 | ESP32 | A/B app slots, rollback | about 1.3 MB; 32 KB on the stock table (below) |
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
- **Station G3 partition table:** from v1.18.0-pces_v1.1.8 the G3 build has two 2.5 MB app slots in place of the stock table's 1.25 MB. An update over the mesh doesn't change the table: flash the `-merged.bin` over USB once (at 0x0, without erase). Identity and settings stay, as the filesystem doesn't move. Until then `ota status` shows `old table` and only deltas up to about 32 KB fit.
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

<!-- translations -->
<!-- Machine translations of the English above, last run at a2d93416 by tools/release/translate_docs.py. Edit the English, not these. -->

---

<a id="translations"></a>

## Translations

<a id="translation-es"></a>

<details>
<summary><b>Español (traducción automática)</b></summary>

<a id="es-lora-ota-updating-repeater-firmware-over-the-mesh"></a>

# LoRa-OTA: actualizar el firmware de un repetidor a través de la malla 

<a id="es-overview"></a>

## Descripción general 
Con el firmware de repetidor PCES, un repetidor puede recibir una actualización de firmware por LoRa: una estación con sesión iniciada como
su administrador le envía un archivo `.mota` bloque a bloque, el repetidor comprueba y guarda cada bloque, y
solo instala cuando el administrador escribe `ota install`. La estación envía estos bloques en modo **direct** por una ruta que elige,
**nunca hace flood** y **regula su ritmo** según un presupuesto de tiempo en el aire que tú fijas ("ventanas").

Esta página cubre la parte del operador: qué necesitas, cómo enviar una actualización, cómo leer las
respuestas del repetidor y qué hacer cuando algo sale mal. El protocolo en sí, para quien escriba un emisor o un
receptor, está en [`ota_protocol_spec.md`](ota_protocol_spec.md).


<a id="es-supported-hardware"></a>

## Hardware compatible

| Placa | Plataforma | Cómo se instala | Espacio para un `.mota` |
|---|---|---|---|
| Seeed SenseCAP Solar | nRF52 | Bootloader OTA (`sensecap_solar_p1`), sin rollback | 84 KB |
| Heltec MeshTower S1 V2 | nRF52 | Bootloader OTA (`heltec_t114`), sin rollback | 88 KB |
| RAK WisBlock RAK4631 | nRF52 | Bootloader OTA (`wiscore_rak4631_board`), sin rollback | 88 KB |
| RAK WisBlock RAK3401 + RAK13302 1 W | nRF52 | el bootloader OTA de la RAK4631, sin rollback | 88 KB |
| Heltec T114 (con / sin pantalla) | nRF52 | Bootloader OTA (`heltec_t114`), sin rollback | 88 KB |
| B&Q Station G3 | ESP32 | Ranuras de aplicación A/B, rollback | unos 1,3 MB; 32 KB con la tabla de serie (abajo) |
| Heltec WiFi LoRa 32 V3 | ESP32 | Ranuras de aplicación A/B, rollback | unos 2 MB |
| Heltec V4 | ESP32 | Ranuras de aplicación A/B, rollback | unos 5 MB |

- **Sin rollback (nRF52):** el bootloader escribe la nueva imagen sobre la anterior. Si esa escritura falla,
  el nodo necesita DFU por USB o Bluetooth in situ, así que actualiza solo repetidores a los que alguien pueda llegar, con una imagen
  que ya haya funcionado en una unidad de banco. Con el bootloader con reanudación (`ota status` dice `bl: ok, resumes`), un
  corte de alimentación durante la escritura se completa en el siguiente encendido.
- **Rollback (ESP32):** la nueva imagen va a la otra ranura de aplicación. Debe confirmarse en menos de una hora
  (paso 5), o el repetidor vuelve por sí solo a la imagen anterior.
- **Espacio para un `.mota`:** el delta más grande que la placa puede preparar. Un cambio solo de versión ocupa 1 o 2
  bloques; un cambio de código mayor puede ocupar decenas de KB (en ESP32, la compresión LZMA lo mantiene pequeño). Un delta
  demasiado grande para prepararse es solo por USB.
- **Tabla de particiones de la Station G3:** desde v1.18.0-pces_v1.1.8 la compilación para G3 tiene dos ranuras de aplicación de 2,5 MB en lugar de las de 1,25 MB de la tabla de serie. Una actualización por la malla no cambia la tabla: grabe el `-merged.bin` por USB una vez (en 0x0, sin borrar). La identidad y los ajustes se conservan, porque el sistema de archivos no se mueve. Hasta entonces `ota status` muestra `old table` y solo caben deltas de hasta unos 32 KB.
- Los detalles de cada placa (distribución de la flash, pines del bootloader, qué se probó) están en el
  apéndice A de la especificación.

<a id="es-1-bench-prepare-the-repeater"></a>

## 1. Preparar el repetidor en el banco

1. Instala el bootloader de la placa y el software de repetidor por USB (su zip de la versión trae `install.txt`).
2. Activa las actualizaciones: `set pces.ota on` (por defecto **off**: hasta entonces el repetidor no responde a ninguna solicitud de
   actualización). 
3. Comprueba: `ota status` debe decir `ota on, idle; boot normal;` y luego `slots: A/B` (ESP32) o
   `bl: ok, resumes` (nRF52). Cualquier otra cosa después de `bl:` significa que todavía no puede instalar (paso 4).
4. Despliega tu repetidor en campo

<a id="es-2-get-the-right-mota-delta-file"></a>

## 2. Obtener el archivo delta `.mota` correcto

Un delta se crea para una combinación exacta de hardware y firmware de repetidor. Pregúntale al repetidor cuál ejecuta. Por ejemplo:

```
ota image
> Heltec_t114 1.18.0-pces_v1.1.2 target 517ea76a body c4714b3031e9823d len 425340
```

El hash `body` es lo que importa para generar el archivo delta .mota (la versión es para las personas). Tienes dos opciones.
Usa el o los archivos .mota incluidos en el archivo .zip de la placa o genera tu propio archivo:

- **Deltas incluidos:** el zip de cada placa tiene una carpeta `deltas/`, un `.mota` desde cada imagen de versión anterior hasta la
  nueva, y `deltas/README.txt` los lista por hash de body. Un par listado sin `file` es demasiado grande para prepararse: solo por USB.
- **Generar un delta:** en Windows, `make_delta.exe OLD NEW -o your.mota`, de la subsección de la página de la versión->assets. O bien,
usa `tools/mota/make_delta.py ` con los mismos argumentos. Comprueba el delta aplicándolo y termina con el estado 2 cuando
es demasiado grande para prepararse.

<a id="es-3-send-the-delta-file"></a>

## 3. Enviar el archivo delta

1. Establece una ruta directa al repetidor que vas a actualizar; inicia sesión como administrador para obtener una ruta MeshCore o usa PCES Find Best Path
2. Selecciona el archivo .mota necesario para actualizar tu repetidor
3. Selecciona cuántas ventanas de datos por hora (es decir, la carga de tiempo en el aire) quieres usar (60/h es lo más rápido)
4. Haz clic en Start/Send

| **Firmware en la pantalla de inicio** | **El archivo pasa la comprobación** | **Selecciona repetidor y ruta** | **Ventanas por hora, luego Start** |
|---|---|---|---|
| ![Mosaico de Firmware](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-1-home.png) | ![Archivo comprobado](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-2-file.png) | ![Repetidor y ruta](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-3-repeater.png) | ![Presupuesto y Start](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-4-start.png) |
 
- Qué esperar a través de un relé a SF7 / 62.5 kHz: un delta de 13 bloques a 60 ventanas por hora tardó unos
26 minutos, uno de 20 bloques alrededor de una hora.
- Cada ventana DATA dura unos 4.5 s en el aire en cada transmisor de
la ruta.
- Una transferencia sobrevive a que el emisor se reinicie y a que el repetidor se reinicie: continúa a partir de los
bloques ya preparados.

<a id="es-4-monitor-progress"></a>

## 4. Supervisar el progreso

Una vez iniciada, la actualización OTA avanzará con los siguientes pasos:
1. Enviar un manifiesto de los datos necesarios. Luego los hashes de esos bloques de datos ("leaves")
2. Comprobar si ya hay bloques de datos de este manifiesto disponibles (una reanudación)
3. Enviar y preparar los bloques de datos

El estado en el lado del repetidor se puede comprobar con `ota status`. Algunos ejemplos de salida:

```
ota on, idle; boot normal; bl: ok, resumes
ota on, receiving 12/32 blocks, leaves 32, drops 0, 3CA8FC77 1.18.0-pces_v1.1.2 delta; boot normal; bl: ok, resumes
ota on, complete 32/32 blocks, leaves 32, drops 0, 3CA8FC77 1.18.0-pces_v1.1.2 delta; boot normal; bl: ok, resumes
ota on, idle; boot pending verify, 47 min left; slots: A/B
ota on, idle; boot normal, confirmed by own advert relayed; slots: A/B
```
Estos representan los distintos estados en los que puede estar tu repetidor: inactivo, recibiendo bloques, totalmente preparado y a la espera de instalación, instalado pero
a la espera de confirmación para evitar el rollback, y confirmado.

| **Enviando bloques** | **Preparado y comprobado** | **Instalar, tras confirmar** | **Instalado, confirmado** |
|---|---|---|---|
| ![Enviando bloques](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-5-sending.png) | ![Listo para instalar](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-6-staged.png) | ![Botón de instalar](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-7-install.png) | ![Instalado](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-8-installed.png) |

<a id="es-interpreting-what-ota-status-is-reporting"></a>

### Interpretar lo que informa `ota status`

`ota on` / `ota off` es `set pces.ota`. Luego `idle` cuando no hay nada preparado; si no,
`<state> <have>/<total> blocks, leaves <n>, drops <n>, <id> <version> full|delta`:

| Estado | Significado |
|---|---|
| `idle` | no hay nada preparado |
| `manifest` | un emisor ha empezado; está llegando la descripción de la actualización (tamaño, destino, hashes) |
| `leaves` | están llegando los hashes de comprobación (4 bytes por bloque). Tras un reinicio a mitad de la transferencia vuelve aquí: los hashes estaban en RAM, los bloques recibidos se conservan |
| `receiving` | están llegando bloques |
| `complete` | todos los bloques han llegado y están comprobados: listo para `ota install` |
| `failed` | la actualización fue rechazada o descartada; el emisor tiene que empezar de nuevo (`ota abort`, y luego enviar otra vez) |

| Campos de recepción | Significado |
|---|---|
| `12/32 blocks` | bloques (de 1 KB cada uno) recibidos, del total |
| `leaves 32` | hashes de comprobación recibidos; un bloque solo se puede comprobar cuando ha llegado su hash |
| `drops 0` | bloques descartados porque no coincidían con su hash (dañados por el camino; se envían de nuevo). Un contador que no deja de subir indica un enlace malo |
| `3CA8FC77` | los primeros 4 bytes del id de la actualización, para distinguir transferencias |
| `1.18.0-pces_v1.1.2` | la versión que instala la actualización (`?` hasta que se conoce) |
| `delta` / `full` | un cambio respecto a la imagen que ejecuta ahora, o una imagen completa |

| Campos de arranque | Significado |
|---|---|
| `normal` | funcionando con normalidad |
| `normal, confirmed by <how>` | ESP32, primer arranque tras una instalación: la nueva imagen se conserva. `<how>`: `admin login`, `own advert relayed` (otro repetidor repitió su advert, así que transmite y recibe) u `ota confirm` |
| `pending verify, N min left` | ESP32: la nueva imagen está a prueba; sin una confirmación a tiempo vuelve a la imagen anterior |
| `last update rolled back` | ESP32: la última imagen nueva no se confirmó; se vuelve a ejecutar la anterior |
| `last install failed` | nRF52: el bootloader rechazó la actualización antes de escribir; la imagen anterior sigue en ejecución |

| Campos de instalación | Significado |
|---|---|
| `slots: A/B` | ESP32: no se necesita un bootloader especial; el rollback funciona |
| `bl: ok, resumes` | nRF52: el bootloader OTA con reanudación: un corte de alimentación durante la instalación se completa en el siguiente encendido |
| `bl: ok` | nRF52: un bootloader OTA sin reanudación (o un firmware demasiado antiguo para informarlo): funciona, pero un corte de alimentación durante la instalación requiere USB |
| `bl: no OTA bootloader` | nRF52: el bootloader de fábrica; las actualizaciones se rechazan antes de enviar ningún bloque. Instala el bootloader OTA por USB |
| `bl: too old` | nRF52: un bootloader OTA que no puede aplicar este tipo de actualización |
| `bl: built for another app start` | nRF52: este firmware se compiló para una distribución de SoftDevice distinta de la que tiene la placa |

<a id="es-5-install"></a>

## 5. Instalar

**!Ante todo, asegúrate de tener un buen margen de batería!**

`ota on, complete 32/32 blocks, leaves 32, drops 0, 3CA8FC77 1.18.0-pces_v1.1.2 delta; boot normal; bl: ok, resumes`

Cuando `ota status` diga `complete`, envía `ota install`. El repetidor vuelve a comprobar cada bloque, responde `OK - ...` y se reinicia.

O bien, supervisa e instala con Wadamesh:

| **Preparado y comprobado** | **Instalar, tras confirmar** | **Instalado, confirmado** |
|---|---|---|
| ![Listo para instalar](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-6-staged.png) | ![Botón de instalar](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-7-install.png) | ![Instalado](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-8-installed.png) |


- **nRF52:** el bootloader escribe la nueva imagen (unos 45 s para una imagen de 470 KB) y arranca con ella.
- **ESP32:** arranca la nueva imagen en **pending verify**. Se conserva si, dentro de la hora, un
  administrador inicia sesión por LoRa (Wadamesh lo hace por sí solo unos 90 s después de Install), o el repetidor oye
  su propio advert retransmitido por un vecino (envía uno 20 s después del arranque y luego cada 15 minutos), o
  escribes `ota confirm` en el nodo. Si no, vuelve a la imagen anterior. Un corte de alimentación en esa hora también
  provoca el rollback: vuelve a enviar el archivo .mota.
- **Ajusta el reloj** después, en las placas sin reloj respaldado por batería (las placas nRF52): vuelven
  con la fecha por defecto de MeshCore, y los demás nodos ignoran sus adverts hasta que se ajusta. Wadamesh envía
  `time <seconds>` por sí solo; si no, envía `clock sync`.
- **Comprueba:** `ver` muestra la nueva versión, `ota image` el nuevo hash de body (el siguiente delta se crea a partir de él),
  `ota status` `boot normal`.

¿No hay respuesta a `ota install`? El repetidor se reinicia justo después de responder, así que normalmente ya ha instalado.
Espera uno o dos minutos y comprueba con `ver`.

<a id="es-6-troubleshooting"></a>

## 6. Solución de problemas

| ves | qué significa / qué hacer |
|---|---|
| El emisor dice que el manifiesto fue rechazado (manifiesto incorrecto) | el `.mota` es para otra placa u otra imagen (compara `ota image` con la base del archivo), o la placa no puede aplicar su códec (nRF52 sin el bootloader OTA) |
| `busy` | hay otra actualización preparada; primero hazle `ota abort` |
| Un corte de alimentación o un reinicio durante la transferencia | no hay nada que hacer: el emisor continúa a partir de los bloques ya preparados |
| `drops` no deja de subir | un enlace malo: elige otra ruta o un ritmo menor |
| `Err - nothing complete staged` después de `ota install` | ya se ejecutó una instalación: comprueba `ver` y `ota status` |
| `last update rolled back` (ESP32) | la nueva imagen no se confirmó dentro de la hora; se ejecuta la anterior. Vuelve a instalar y asegúrate de que un administrador inicie sesión |
| `last install failed` (nRF52) | el bootloader la rechazó antes de escribir (base o códec incorrectos); se ejecuta la imagen anterior |
| nRF52 atascado en el bootloader, sin aplicación (LED apagado, solo unidad UF2 o DFU) | la escritura falló, o se interrumpió en un bootloader sin reanudación: vuelve a flashear por USB (UF2 o DFU por serie) o por DFU Bluetooth |

<a id="es-7-abort"></a>

## 7. Abortar

Enviar `ota abort` por CLI o ABORT desde una aplicación de actualización descarta la actualización preparada. Una actualización completa ya está en la flash y vuelve tras un reinicio hasta que se instala o se aborta.

<a id="es-cli"></a>

## CLI

| Comando | |
|---|---|
| `get pces.ota` / `set pces.ota on\|off` | actualizaciones a través de la malla activadas o desactivadas. Por defecto **off**|
| `ota status` | la actualización, el estado de arranque y el instalador (paso 4) |
| `ota image` | la imagen en ejecución: `<hw_id> <version> target <target_id> body <body hash> len <body length>`; un delta se crea para ese hash de body |
| `ota install` | instala la actualización preparada completa y reinicia |
| `ota abort` | descarta la actualización preparada |
| `ota confirm` | ESP32: conserva una nueva imagen que está en pending verify |

<a id="es-building-your-own-complete-firmware-images"></a>

## Compilar tus propias imágenes de firmware completas

- `pio run -e <env>` para el env `*_pces_ota` de una placa:

  | placa | env |
  |---|---|
  | Seeed SenseCAP Solar | `SenseCap_Solar_repeater_pces_ota` |
  | Heltec MeshTower S1 V2 | `Heltec_tower_v2_repeater_pces_ota` |
  | RAK WisBlock RAK4631 | `RAK_4631_repeater_pces_ota` |
  | RAK WisBlock RAK3401 + RAK13302 1 W | `RAK_3401_repeater_pces_ota` |
  | Heltec T114 (con / sin pantalla) | `Heltec_t114_repeater_pces_ota`, `Heltec_t114_without_display_repeater_pces_ota` |
  | B&Q Station G3 | `Station_G3_ESP32_repeater_pces_ota` |
  | Heltec WiFi LoRa 32 V3 | `Heltec_v3_repeater_pces_ota` |
  | Heltec V4 | `heltec_v4_repeater_pces_ota` |

  El hook `EndF` (`tools/mota/pio_endf.py`) añade
  la identidad de la imagen; en nRF52 necesita `intelhex` en el Python propio de PlatformIO (`<platformio python> -m
  pip install intelhex`, o `<venv>/bin/pip install intelhex` para una instalación en venv); sin él la compilación
  se detiene en el `.hex`.
- Solo se aceptan imágenes del mismo env (el id de destino se deriva del nombre del env). Un env
  OTA es el env de repetidor de la placa más `-D PCES_OTA -D OTA_FLASH_STORE -D MOTA_HW_ID='"<board>"'`,
  `src/helpers/ota/` y el hook posterior a la compilación `EndF`; la SenseCAP añade
  `-D MOTA_NRF52_APP_BASE_ADDR=0x27000` (su SoftDevice es S140 7.3.0).
- Bootloaders nRF52: `make BOARD=<board>` en el repositorio del bootloader (vk496/Adafruit_nRF52_Bootloader_OTAFIX,
  rama `feature/ota-delta-apply`, con los parches de `tools/bootloader/`): `sensecap_solar_p1`,
  `heltec_t114` (la T114 y la MeshTower), `wiscore_rak4631_board` (la RAK4631 y la RAK3401).
  Instálalo por USB (su `update-*.uf2` en la unidad UF2). La versión publicada los incluye ya compilados.
- **Compila de forma reproducible.** Un delta se crea a partir de la imagen exacta que ejecuta un nodo. Las bibliotecas compilan
  `__DATE__ __TIME__` dentro de la imagen (RadioLib, el RNG de Crypto: 11 bytes), así que fija `SOURCE_DATE_EPOCH` en
  cada compilación: el mismo código fuente y el mismo valor dan entonces la misma imagen, byte a byte, y se puede crear un delta
  a partir de una recompilación. Sin ello, guarda cada `firmware.hex` flasheado (o el `.bin` del `.zip` de DFU,
  que lleva `EndF`) y crea el siguiente delta a partir de él.
- **Versiones publicadas.** La Action `PCES Release` (`.github/workflows/pces-release.yml`, al hacer push de una etiqueta o con Run
  workflow) compila cada placa de `tools/release/boards.json` con la etiqueta como versión y
  `SOURCE_DATE_EPOCH` fijado a la hora del último commit que cambió algo fuera de `docs/`, `tools/`,
  `.github/` y `*.md` (una etiqueta anotada puede fijarlo con una línea `source-date-epoch: <seconds>`). Para
  cada placa con actualizaciones a través de la malla crea un zip con las imágenes, el bootloader OTA nRF52,
  `install.txt`, `about.txt`, `SHA256SUMS` y `deltas/` (un `.mota` desde cada imagen de versión anterior,
  cada uno comprobado aplicándolo; uno demasiado grande para prepararse se lista como solo USB), más `images.json` para la
  versión. El bootloader nRF52 se toma del zip anterior más reciente o, si no, de
`tools/release/bootloaders/`. Las placas se listan por tipo en `boards.json`: `nrf52_ota` y `esp32_ota`
tienen actualizaciones a través de la malla, `nrf52` y `esp32` no, y reciben un `<env>_NO_OTA-<tag>.zip` con sus imágenes para USB,
Bluetooth o Wi-Fi. `tools/release/release.py` lo ensambla todo. La versión queda como borrador para revisarla
  y publicarla. Pruebas: `pytest tools/mota tools/release`.

</details>

<a id="translation-fr"></a>

<details>
<summary><b>Français (traduction automatique)</b></summary>

<a id="fr-lora-ota-updating-repeater-firmware-over-the-mesh"></a>

# LoRa-OTA : mettre à jour le firmware d'un répéteur par le mesh 

<a id="fr-overview"></a>

## Présentation 
Avec le firmware de répéteur PCES, un répéteur peut recevoir une mise à jour de firmware par LoRa : une station connectée en tant
qu'administrateur lui envoie un fichier `.mota` bloc par bloc, le répéteur vérifie et conserve chaque bloc, et il
ne l'installe que lorsque l'administrateur tape `ota install`. La station envoie ces blocs **en direct** le long d'une route qu'elle choisit,
**jamais en flood**, et **règle elle-même son rythme** sur un budget de temps d'antenne que vous fixez (des « fenêtres »).

Cette page présente le côté opérateur : ce qu'il vous faut, comment envoyer une mise à jour, comment lire les
réponses du répéteur et que faire quand quelque chose tourne mal. Le protocole lui-même, pour qui écrit un émetteur ou un
récepteur, se trouve dans [`ota_protocol_spec.md`](ota_protocol_spec.md).


<a id="fr-supported-hardware"></a>

## Matériel pris en charge

| Carte | Plateforme | Mode d'installation | Place pour un `.mota` |
|---|---|---|---|
| Seeed SenseCAP Solar | nRF52 | bootloader OTA (`sensecap_solar_p1`), sans rollback | 84 Ko |
| Heltec MeshTower S1 V2 | nRF52 | bootloader OTA (`heltec_t114`), sans rollback | 88 Ko |
| RAK WisBlock RAK4631 | nRF52 | bootloader OTA (`wiscore_rak4631_board`), sans rollback | 88 Ko |
| RAK WisBlock RAK3401 + RAK13302 1 W | nRF52 | le bootloader OTA du RAK4631, sans rollback | 88 Ko |
| Heltec T114 (avec / sans écran) | nRF52 | bootloader OTA (`heltec_t114`), sans rollback | 88 Ko |
| B&Q Station G3 | ESP32 | emplacements d'application A/B, rollback | environ 1,3 Mo ; 32 Ko avec la table d'origine (ci-dessous) |
| Heltec WiFi LoRa 32 V3 | ESP32 | emplacements d'application A/B, rollback | environ 2 Mo |
| Heltec V4 | ESP32 | emplacements d'application A/B, rollback | environ 5 Mo |

- **Sans rollback (nRF52) :** le bootloader écrit la nouvelle image par-dessus l'ancienne. Si cette écriture échoue,
  le nœud nécessite un DFU par USB ou Bluetooth sur place ; ne mettez donc à jour que des répéteurs accessibles à quelqu'un, avec une image
  qui a déjà tourné sur une unité de banc. Avec le bootloader à reprise (`ota status` indique `bl: ok, resumes`), une
  coupure de courant pendant l'écriture est rattrapée à la mise sous tension suivante.
- **Rollback (ESP32) :** la nouvelle image va dans l'autre emplacement d'application. Elle doit être confirmée dans l'heure
  (étape 5), sinon le répéteur revient de lui-même à l'ancienne image.
- **Place pour un `.mota` :** le plus gros delta que la carte peut mettre en attente. Un simple changement de version tient en 1 ou 2
  blocs ; une modification de code plus importante peut atteindre des dizaines de Ko (sur ESP32, la compression LZMA le garde petit). Un delta
  trop gros pour être mis en attente ne peut passer que par USB.
- **Table de partitions de la Station G3 :** depuis v1.18.0-pces_v1.1.8, la version G3 a deux emplacements d'application de 2,5 Mo au lieu des 1,25 Mo de la table d'origine. Une mise à jour par le maillage ne change pas la table : flashez le `-merged.bin` par USB une fois (à 0x0, sans effacement). L'identité et les réglages restent, car le système de fichiers ne bouge pas. D'ici là, `ota status` affiche `old table` et seuls les deltas jusqu'à environ 32 Ko tiennent.
- Les détails de chaque carte (organisation de la flash, broches du bootloader, ce qui a été testé) figurent dans l'annexe A
  de la spécification.

<a id="fr-1-bench-prepare-the-repeater"></a>

## 1. Préparer le répéteur sur le banc

1. Installez le bootloader de la carte et le logiciel de répéteur par USB (le zip de sa version contient `install.txt`).
2. Activez les mises à jour : `set pces.ota on` (par défaut **désactivé** : jusque-là, le répéteur ne répond à aucune requête
   de mise à jour). 
3. Vérifiez : `ota status` doit indiquer `ota on, idle; boot normal;` puis `slots: A/B` (ESP32) ou
   `bl: ok, resumes` (nRF52). Toute autre chose après `bl:` signifie qu'il ne peut pas encore installer (étape 4).
4. Déployez votre répéteur sur le terrain

<a id="fr-2-get-the-right-mota-delta-file"></a>

## 2. Obtenir le bon fichier delta `.mota`

Un delta est fait pour une combinaison exacte de matériel et de firmware de répéteur. Demandez au répéteur laquelle il exécute. Par exemple :

```
ota image
> Heltec_t114 1.18.0-pces_v1.1.2 target 517ea76a body c4714b3031e9823d len 425340
```

C'est le hash `body` qui compte pour la génération du fichier delta .mota (la version est destinée aux humains). Vous avez deux possibilités.
Utilisez le ou les fichiers .mota fournis dans le fichier .zip de la carte, ou générez votre propre fichier :

- **Deltas inclus :** le zip de chaque carte contient un dossier `deltas/`, un `.mota` depuis chaque image de version antérieure vers la
  nouvelle, et `deltas/README.txt` les liste par hash de body. Une paire listée sans `file` est trop grosse pour être mise en attente : USB uniquement.
- **Générer un delta :** sous Windows, `make_delta.exe OLD NEW -o your.mota`, depuis la sous-section release->assets de la page. Ou bien,
utilisez`tools/mota/make_delta.py ` avec les mêmes arguments. Il vérifie le delta en l'appliquant, et se termine avec le code de sortie 2 lorsqu'il
est trop gros pour être mis en attente.

<a id="fr-3-send-the-delta-file"></a>

## 3. Envoyer le fichier delta

1. Établissez une route directe vers le répéteur à mettre à jour ; connectez-vous en administrateur pour une route MeshCore ou utilisez PCES Find Best Path
2. Sélectionnez le fichier .mota nécessaire à la mise à jour de votre répéteur
3. Sélectionnez le nombre de fenêtres de données par heure (c'est-à-dire la charge en temps d'antenne) que vous souhaitez utiliser (60/h est le plus rapide)
4. Cliquez sur Start/Send

| **Firmware sur l'écran d'accueil** | **Le fichier est validé** | **Choisir le répéteur et la route** | **Fenêtres par heure, puis Start** |
|---|---|---|---|
| ![Tuile Firmware](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-1-home.png) | ![Fichier vérifié](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-2-file.png) | ![Répéteur et route](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-3-repeater.png) | ![Budget et Start](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-4-start.png) |
 
- À quoi s'attendre via un relais à SF7 / 62,5 kHz : un delta de 13 blocs à 60 fenêtres par heure a pris environ
26 minutes, un delta de 20 blocs environ une heure.
- Chaque fenêtre DATA représente environ 4,5 s d'émission à chaque émetteur de
la route.
- Un transfert survit au redémarrage de l'émetteur et au redémarrage du répéteur : il reprend à partir des
blocs déjà mis en attente.

<a id="fr-4-monitor-progress"></a>

## 4. Suivre la progression

Une fois lancée, la mise à jour OTA progresse selon les étapes suivantes :
1. Envoi d'un manifeste des données nécessaires. Puis des hashs de ces blocs de données (les « feuilles »)
2. Vérification de la présence éventuelle de blocs de données de ce manifeste (une reprise)
3. Envoi et mise en attente des blocs de données

L'état côté répéteur peut être consulté avec `ota status`. Quelques exemples de sortie :

```
ota on, idle; boot normal; bl: ok, resumes
ota on, receiving 12/32 blocks, leaves 32, drops 0, 3CA8FC77 1.18.0-pces_v1.1.2 delta; boot normal; bl: ok, resumes
ota on, complete 32/32 blocks, leaves 32, drops 0, 3CA8FC77 1.18.0-pces_v1.1.2 delta; boot normal; bl: ok, resumes
ota on, idle; boot pending verify, 47 min left; slots: A/B
ota on, idle; boot normal, confirmed by own advert relayed; slots: A/B
```
Ils représentent les différents états dans lesquels votre répéteur peut se trouver : inactif, en cours de réception de blocs, entièrement mis en attente et en attente d'installation, installé mais
en attente de confirmation pour éviter le retour arrière, et confirmé.

| **Envoi des blocs** | **Mis en attente et vérifié** | **Installation, après votre confirmation** | **Installé, confirmé** |
|---|---|---|---|
| ![Envoi des blocs](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-5-sending.png) | ![Prêt à installer](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-6-staged.png) | ![Bouton d'installation](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-7-install.png) | ![Installé](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-8-installed.png) |

<a id="fr-interpreting-what-ota-status-is-reporting"></a>

### Interpréter ce que rapporte `ota status`

`ota on` / `ota off` correspond à `set pces.ota`. Vient ensuite `idle` quand rien n'est en attente, sinon
`<state> <have>/<total> blocks, leaves <n>, drops <n>, <id> <version> full|delta` :

| État | Signification |
|---|---|
| `idle` | rien en attente |
| `manifest` | un émetteur a commencé ; la description de la mise à jour (taille, cible, hashs) est en cours d'arrivée |
| `leaves` | les hashs de vérification arrivent (4 octets par bloc). Après un redémarrage en cours de transfert, l'état revient ici : les hashs étaient en RAM, les blocs reçus sont conservés |
| `receiving` | les blocs arrivent |
| `complete` | tous les blocs sont arrivés et vérifiés : prêt pour `ota install` |
| `failed` | la mise à jour a été refusée ou abandonnée ; l'émetteur doit recommencer (`ota abort`, puis renvoyer) |

| Champs de réception | Signification |
|---|---|
| `12/32 blocks` | blocs (1 Ko chacun) reçus, sur le total |
| `leaves 32` | hashs de vérification reçus ; un bloc ne peut être vérifié qu'une fois son hash arrivé |
| `drops 0` | blocs rejetés parce qu'ils ne correspondaient pas à leur hash (endommagés en route ; ils sont renvoyés). Un compteur qui ne cesse de monter signale une mauvaise liaison |
| `3CA8FC77` | les 4 premiers octets de l'id de la mise à jour, pour distinguer les transferts |
| `1.18.0-pces_v1.1.2` | la version que la mise à jour installe (`?` tant qu'elle n'est pas connue) |
| `delta` / `full` | une modification par rapport à l'image actuellement exécutée, ou une image complète |

| Champs de démarrage | Signification |
|---|---|
| `normal` | fonctionnement habituel |
| `normal, confirmed by <how>` | ESP32, premier démarrage après une installation : la nouvelle image est conservée. `<how>` : `admin login`, `own advert relayed` (un autre répéteur a répété son advert, donc il émet et reçoit) ou `ota confirm` |
| `pending verify, N min left` | ESP32 : la nouvelle image est à l'essai ; sans confirmation à temps, il revient à l'image précédente |
| `last update rolled back` | ESP32 : la dernière nouvelle image n'a pas été confirmée ; la précédente tourne de nouveau |
| `last install failed` | nRF52 : le bootloader a refusé la mise à jour avant d'écrire ; l'ancienne image tourne toujours |

| Champs d'installation | Signification |
|---|---|
| `slots: A/B` | ESP32 : aucun bootloader spécial nécessaire ; le rollback fonctionne |
| `bl: ok, resumes` | nRF52 : le bootloader OTA avec reprise : une coupure de courant pendant l'installation est rattrapée à la mise sous tension suivante |
| `bl: ok` | nRF52 : un bootloader OTA sans reprise (ou un firmware trop ancien pour l'indiquer) : fonctionne, mais une coupure de courant pendant l'installation nécessite l'USB |
| `bl: no OTA bootloader` | nRF52 : le bootloader d'origine ; les mises à jour sont refusées avant l'envoi du moindre bloc. Installez le bootloader OTA par USB |
| `bl: too old` | nRF52 : un bootloader OTA qui ne sait pas appliquer ce type de mise à jour |
| `bl: built for another app start` | nRF52 : ce firmware a été compilé pour une autre organisation SoftDevice que celle de la carte |

<a id="fr-5-install"></a>

## 5. Installer

**!Avant tout, assurez-vous d'avoir une bonne marge sur votre batterie !**

`ota on, complete 32/32 blocks, leaves 32, drops 0, 3CA8FC77 1.18.0-pces_v1.1.2 delta; boot normal; bl: ok, resumes`

Quand `ota status` indique `complete`, envoyez `ota install`. Le répéteur vérifie de nouveau chaque bloc, répond `OK - ...` et redémarre.

Ou bien, suivez et installez avec Wadamesh :

| **Mis en attente et vérifié** | **Installation, après votre confirmation** | **Installé, confirmé** |
|---|---|---|
| ![Prêt à installer](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-6-staged.png) | ![Bouton d'installation](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-7-install.png) | ![Installé](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-8-installed.png) |


- **nRF52 :** le bootloader écrit la nouvelle image (environ 45 s pour une image de 470 Ko) et la démarre.
- **ESP32 :** il démarre la nouvelle image en **pending verify**. Elle est conservée si, dans l'heure, soit un
  administrateur se connecte par LoRa (Wadamesh le fait de lui-même environ 90 s après Install), soit le répéteur entend
  son propre advert relayé par un voisin (il en envoie un 20 s après le démarrage, puis toutes les 15 minutes), soit vous
  tapez `ota confirm` sur le nœud. Sinon, il revient à l'ancienne image. Une coupure de courant pendant cette heure provoque aussi
  un retour arrière : renvoyez de nouveau le fichier .mota.
- **Réglez l'horloge** ensuite sur les cartes sans horloge sauvegardée par pile (les cartes nRF52) : elles
  redémarrent à la date par défaut de MeshCore, et les autres nœuds ignorent leurs adverts tant qu'elle n'est pas réglée. Wadamesh envoie
  `time <seconds>` de lui-même ; sinon, envoyez `clock sync`.
- **Vérifiez :** `ver` affiche la nouvelle version, `ota image` le nouveau hash de body (le prochain delta est fait à partir de celui-ci),
  `ota status` `boot normal`.

Pas de réponse à `ota install` ? Le répéteur redémarre juste après avoir répondu, il a donc généralement installé.
Attendez une minute ou deux et vérifiez avec `ver`.

<a id="fr-6-troubleshooting"></a>

## 6. Dépannage

| ce que vous voyez | ce que cela signifie / que faire |
|---|---|
| L'émetteur indique que le manifeste a été refusé (bad manifest) | le `.mota` est destiné à une autre carte ou à une autre image (comparez `ota image` à la base du fichier), ou la carte ne sait pas appliquer son codec (nRF52 sans le bootloader OTA) |
| `busy` | une autre mise à jour est en attente ; annulez-la d'abord avec `ota abort` |
| Une coupure de courant ou un redémarrage pendant le transfert | rien à faire : l'émetteur reprend à partir des blocs déjà mis en attente |
| `drops` ne cesse de monter | une mauvaise liaison : choisissez une autre route ou un débit plus faible |
| `Err - nothing complete staged` après `ota install` | une installation a déjà eu lieu : vérifiez `ver` et `ota status` |
| `last update rolled back` (ESP32) | la nouvelle image n'a pas été confirmée dans l'heure ; l'ancienne tourne. Réinstallez et assurez-vous qu'un administrateur se connecte |
| `last install failed` (nRF52) | le bootloader l'a refusée avant d'écrire (mauvaise base ou mauvais codec) ; l'ancienne image tourne |
| nRF52 bloqué dans le bootloader, sans application (LED éteinte, lecteur UF2 ou DFU uniquement) | l'écriture a échoué, ou a été interrompue sur un bootloader sans reprise : reflashez par USB (UF2 ou DFU série) ou par DFU Bluetooth |

<a id="fr-7-abort"></a>

## 7. Annuler

Envoyer `ota abort` via la CLI ou ABORT depuis une application de mise à jour abandonne la mise à jour en attente. Une mise à jour complète est déjà en flash et revient après un redémarrage jusqu'à ce qu'elle soit installée ou annulée.

<a id="fr-cli"></a>

## CLI

| Commande | |
|---|---|
| `get pces.ota` / `set pces.ota on\|off` | mises à jour par le mesh activées ou désactivées. Par défaut **désactivé**|
| `ota status` | la mise à jour, l'état de démarrage et l'installeur (étape 4) |
| `ota image` | l'image en cours d'exécution : `<hw_id> <version> target <target_id> body <body hash> len <body length>` ; un delta est fait pour ce hash de body |
| `ota install` | installer la mise à jour complète en attente et redémarrer |
| `ota abort` | abandonner la mise à jour en attente |
| `ota confirm` | ESP32 : conserver une nouvelle image en pending verify |

<a id="fr-building-your-own-complete-firmware-images"></a>

## Compiler vos propres images de firmware complètes

- `pio run -e <env>` pour l'env `*_pces_ota` d'une carte :

  | carte | env |
  |---|---|
  | Seeed SenseCAP Solar | `SenseCap_Solar_repeater_pces_ota` |
  | Heltec MeshTower S1 V2 | `Heltec_tower_v2_repeater_pces_ota` |
  | RAK WisBlock RAK4631 | `RAK_4631_repeater_pces_ota` |
  | RAK WisBlock RAK3401 + RAK13302 1 W | `RAK_3401_repeater_pces_ota` |
  | Heltec T114 (avec / sans écran) | `Heltec_t114_repeater_pces_ota`, `Heltec_t114_without_display_repeater_pces_ota` |
  | B&Q Station G3 | `Station_G3_ESP32_repeater_pces_ota` |
  | Heltec WiFi LoRa 32 V3 | `Heltec_v3_repeater_pces_ota` |
  | Heltec V4 | `heltec_v4_repeater_pces_ota` |

  Le hook `EndF` (`tools/mota/pio_endf.py`) ajoute
  l'identité de l'image ; sur nRF52, il nécessite `intelhex` dans le Python propre à PlatformIO (`<platformio python> -m
  pip install intelhex`, ou `<venv>/bin/pip install intelhex` pour une installation en venv) ; sans lui, la compilation
  s'arrête au `.hex`.
- Seules les images issues du même env sont acceptées (l'id de cible est dérivé du nom de l'env). Un env
  OTA est l'env de répéteur de la carte, plus `-D PCES_OTA -D OTA_FLASH_STORE -D MOTA_HW_ID='"<board>"'`,
  `src/helpers/ota/` et le hook post-compilation `EndF` ; le SenseCAP ajoute
  `-D MOTA_NRF52_APP_BASE_ADDR=0x27000` (son SoftDevice est le S140 7.3.0).
- Bootloaders nRF52 : `make BOARD=<board>` dans le dépôt du bootloader (vk496/Adafruit_nRF52_Bootloader_OTAFIX,
  branche `feature/ota-delta-apply`, avec les patchs de `tools/bootloader/`) : `sensecap_solar_p1`,
  `heltec_t114` (le T114 et le MeshTower), `wiscore_rak4631_board` (le RAK4631 et le RAK3401).
  Installez-le par USB (son `update-*.uf2` sur le lecteur UF2). La version les fournit déjà compilés.
- **Compilez de façon reproductible.** Un delta est fait à partir de l'image exacte qu'exécute un nœud. Des bibliothèques compilent
  `__DATE__ __TIME__` dans l'image (RadioLib, le RNG de Crypto : 11 octets) ; définissez donc `SOURCE_DATE_EPOCH` pour
  chaque compilation : la même source et la même valeur donnent alors la même image, octet pour octet, et un delta
  peut être fait à partir d'une recompilation. Sans cela, conservez chaque `firmware.hex` flashé (ou le `.bin` du `.zip`
  DFU, qui porte `EndF`) et faites le delta suivant à partir de celui-ci.
- **Versions.** L'Action `PCES Release` (`.github/workflows/pces-release.yml`, sur un tag poussé ou via Run
  workflow) compile chaque carte de `tools/release/boards.json` avec le tag comme version et
  `SOURCE_DATE_EPOCH` réglé sur l'heure du dernier commit ayant modifié quoi que ce soit hors de `docs/`, `tools/`,
  `.github/` et `*.md` (un tag annoté peut le fixer avec une ligne `source-date-epoch: <seconds>`). Pour
  chaque carte prenant en charge les mises à jour par le mesh, elle produit un zip avec les images, le bootloader OTA nRF52,
  `install.txt`, `about.txt`, `SHA256SUMS` et `deltas/` (un `.mota` depuis chaque image de version antérieure,
  chacun vérifié en l'appliquant ; un delta trop gros pour être mis en attente est listé comme USB uniquement), plus `images.json` pour la
  version. Le bootloader nRF52 est repris du zip antérieur le plus récent, sinon pris dans
`tools/release/bootloaders/`. Les cartes sont listées par type dans `boards.json` : `nrf52_ota` et `esp32_ota`
prennent en charge les mises à jour par le mesh, `nrf52` et `esp32` non, et reçoivent un `<env>_NO_OTA-<tag>.zip` avec leurs images USB,
Bluetooth ou Wi-Fi. `tools/release/release.py` assemble le tout. La version est laissée en brouillon, à vérifier
  et à publier. Tests : `pytest tools/mota tools/release`.

</details>

<a id="translation-de"></a>

<details>
<summary><b>Deutsch (maschinelle Übersetzung)</b></summary>

<a id="de-lora-ota-updating-repeater-firmware-over-the-mesh"></a>

# LoRa-OTA: Repeater-Firmware über das Mesh aktualisieren 

<a id="de-overview"></a>

## Überblick 
Mit der PCES-Repeater-Firmware kann ein Repeater ein Firmware-Update über LoRa empfangen: Eine Station, die als
sein Admin angemeldet ist, schickt ihm eine `.mota`-Datei Block für Block, der Repeater prüft und speichert jeden Block, und er
installiert erst, wenn der Admin `ota install` eingibt. Die Station sendet diese Blöcke **direct** entlang einer selbst gewählten Route,
**nie per flood**, und **teilt sich die Sendezeit** nach einem Airtime-Budget ein, das du festlegst („Fenster“).

Diese Seite beschreibt die Seite des Betreibers: was du brauchst, wie du ein Update sendest, wie du die Antworten
des Repeaters liest und was zu tun ist, wenn etwas schiefgeht. Das Protokoll selbst, für alle, die einen Sender oder
Empfänger schreiben, steht in [`ota_protocol_spec.md`](ota_protocol_spec.md).


<a id="de-supported-hardware"></a>

## Unterstützte Hardware

| Board | Plattform | Wie es installiert | Platz für eine `.mota` |
|---|---|---|---|
| Seeed SenseCAP Solar | nRF52 | OTA-Bootloader (`sensecap_solar_p1`), kein Rollback | 84 KB |
| Heltec MeshTower S1 V2 | nRF52 | OTA-Bootloader (`heltec_t114`), kein Rollback | 88 KB |
| RAK WisBlock RAK4631 | nRF52 | OTA-Bootloader (`wiscore_rak4631_board`), kein Rollback | 88 KB |
| RAK WisBlock RAK3401 + RAK13302 1 W | nRF52 | der OTA-Bootloader des RAK4631, kein Rollback | 88 KB |
| Heltec T114 (mit / ohne Display) | nRF52 | OTA-Bootloader (`heltec_t114`), kein Rollback | 88 KB |
| B&Q Station G3 | ESP32 | A/B-App-Slots, Rollback | etwa 1,3 MB; 32 KB mit der Standardtabelle (unten) |
| Heltec WiFi LoRa 32 V3 | ESP32 | A/B-App-Slots, Rollback | etwa 2 MB |
| Heltec V4 | ESP32 | A/B-App-Slots, Rollback | etwa 5 MB |

- **Kein Rollback (nRF52):** Der Bootloader schreibt das neue Image über das alte. Schlägt dieses Schreiben fehl,
  braucht der Node USB- oder Bluetooth-DFU vor Ort; aktualisiere also nur Repeater, an die jemand herankommt, mit einem Image,
  das schon auf einem Testgerät gelaufen ist. Mit dem Resume-Bootloader (`ota status` meldet `bl: ok, resumes`) wird
  ein Stromausfall während des Schreibens beim nächsten Einschalten zu Ende geführt.
- **Rollback (ESP32):** Das neue Image kommt in den anderen App-Slot. Es muss innerhalb einer Stunde bestätigt werden
  (Schritt 5), sonst kehrt der Repeater von selbst zum alten Image zurück.
- **Platz für eine `.mota`:** das größte delta, das das Board zwischenspeichern kann. Eine reine Versionsänderung sind 1 oder 2
  Blöcke; eine größere Codeänderung kann einige zehn KB groß sein (auf ESP32 hält LZMA-Kompression sie klein). Ein delta,
  das zu groß zum Zwischenspeichern ist, geht nur über USB.
- **Partitionstabelle der Station G3:** Ab v1.18.0-pces_v1.1.8 hat der G3-Build zwei App-Slots von 2,5 MB statt der 1,25 MB der Standardtabelle. Ein Update über das Mesh ändert die Tabelle nicht: Flashen Sie die `-merged.bin` einmal über USB (bei 0x0, ohne Löschen). Identität und Einstellungen bleiben erhalten, da das Dateisystem nicht verschoben wird. Bis dahin zeigt `ota status` `old table`, und nur deltas bis etwa 32 KB passen.
- Die Details zu jedem Board (Flash-Aufteilung, Bootloader-Pins, was getestet wurde) stehen in Anhang A
  der Spezifikation.

<a id="de-1-bench-prepare-the-repeater"></a>

## 1. Den Repeater auf dem Labortisch vorbereiten

1. Installiere den Bootloader und die Repeater-Software des Boards über USB (sein Release-Zip enthält `install.txt`).
2. Schalte Updates ein: `set pces.ota on` (Standard **aus**: bis dahin beantwortet der Repeater keine
   Update-Anfragen). 
3. Prüfen: `ota status` sollte `ota on, idle; boot normal;` melden und danach `slots: A/B` (ESP32) oder
   `bl: ok, resumes` (nRF52). Alles andere nach `bl:` bedeutet, dass er noch nicht installieren kann (Schritt 4).
4. Bring deinen Repeater ins Feld

<a id="de-2-get-the-right-mota-delta-file"></a>

## 2. Die richtige `.mota`-Delta-Datei besorgen

Ein delta wird für genau eine Kombination aus Hardware und Repeater-Firmware erstellt. Frag den Repeater, welche er ausführt. Zum Beispiel:

```
ota image
> Heltec_t114 1.18.0-pces_v1.1.2 target 517ea76a body c4714b3031e9823d len 425340
```

Für die Erstellung der .mota-Delta-Datei kommt es auf den `body`-Hash an (die Version ist für Menschen). Du hast zwei Möglichkeiten.
Nimm die .mota-Datei(en) aus der .zip-Datei des Boards oder erzeuge deine eigene Datei:

- **Mitgelieferte Deltas:** Das Zip jedes Boards hat einen Ordner `deltas/` mit einer `.mota` von jedem früheren Release-Image zum
  neuen, und `deltas/README.txt` listet sie nach Body-Hash auf. Ein Paar, das ohne `file` aufgeführt ist, ist zu groß zum Zwischenspeichern: nur USB.
- **Ein Delta erzeugen:** Unter Windows `make_delta.exe OLD NEW -o your.mota` aus dem Unterabschnitt Release->Assets. Oder
nutze`tools/mota/make_delta.py ` mit denselben Argumenten. Es prüft das delta, indem es es anwendet, und beendet sich mit Status 2, wenn
es zu groß zum Zwischenspeichern ist.

<a id="de-3-send-the-delta-file"></a>

## 3. Die Delta-Datei senden

1. Stelle einen direkten Pfad zu dem Repeater her, der aktualisiert werden soll; melde dich als Admin an, um einen MeshCore-Pfad zu bekommen, oder nutze PCES Find Best Path
2. Wähle die .mota-Datei aus, die für das Upgrade deines Repeaters nötig ist
3. Wähle, wie viele Datenfenster pro Stunde (also welche Airtime-Belastung) du nutzen möchtest (60/h ist am schnellsten)
4. Klicke auf Start/Send

| **Firmware auf dem Startbildschirm** | **Die Datei ist in Ordnung** | **Repeater und Route wählen** | **Fenster pro Stunde, dann Start** |
|---|---|---|---|
| ![Firmware-Kachel](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-1-home.png) | ![Datei geprüft](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-2-file.png) | ![Repeater und Route](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-3-repeater.png) | ![Budget und Start](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-4-start.png) |
 
- Womit du über ein Relay bei SF7 / 62.5 kHz rechnen kannst: Ein delta mit 13 Blöcken brauchte bei 60 Fenstern pro Stunde etwa
26 Minuten, eines mit 20 Blöcken etwa eine Stunde.
- Jedes DATA-Fenster belegt an jedem Sender auf dem Pfad etwa 4.5 s
Sendezeit.
- Eine Übertragung übersteht einen Neustart des Senders und einen Reboot des Repeaters: Sie macht mit den
bereits zwischengespeicherten Blöcken weiter.

<a id="de-4-monitor-progress"></a>

## 4. Den Fortschritt verfolgen

Nach dem Start durchläuft das OTA-Upgrade die folgenden Schritte:
1. Ein Manifest der benötigten Daten senden. Danach die Hashes dieser Datenblöcke („leaves“)
2. Prüfen, ob schon Datenblöcke dieses Manifests vorhanden sind (eine Fortsetzung)
3. Die Datenblöcke senden und zwischenspeichern

Den Status auf der Repeater-Seite kannst du mit `ota status` prüfen. Einige Beispielausgaben:

```
ota on, idle; boot normal; bl: ok, resumes
ota on, receiving 12/32 blocks, leaves 32, drops 0, 3CA8FC77 1.18.0-pces_v1.1.2 delta; boot normal; bl: ok, resumes
ota on, complete 32/32 blocks, leaves 32, drops 0, 3CA8FC77 1.18.0-pces_v1.1.2 delta; boot normal; bl: ok, resumes
ota on, idle; boot pending verify, 47 min left; slots: A/B
ota on, idle; boot normal, confirmed by own advert relayed; slots: A/B
```
Sie stehen für die verschiedenen Zustände, in denen dein Repeater sein kann: Leerlauf, beim Empfangen von Blöcken, vollständig zwischengespeichert und wartet auf die Installation, installiert, aber
wartet auf die Bestätigung, die das Zurückrollen verhindert, und bestätigt.

| **Blöcke werden gesendet** | **Zwischengespeichert und geprüft** | **Installieren, nachdem du bestätigt hast** | **Installiert, bestätigt** |
|---|---|---|---|
| ![Blöcke werden gesendet](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-5-sending.png) | ![Bereit zur Installation](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-6-staged.png) | ![Installieren-Schaltfläche](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-7-install.png) | ![Installiert](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-8-installed.png) |

<a id="de-interpreting-what-ota-status-is-reporting"></a>

### Was `ota status` meldet

`ota on` / `ota off` ist `set pces.ota`. Danach `idle`, wenn nichts zwischengespeichert ist, sonst
`<state> <have>/<total> blocks, leaves <n>, drops <n>, <id> <version> full|delta`:

| Zustand | Bedeutung |
|---|---|
| `idle` | nichts zwischengespeichert |
| `manifest` | ein Sender hat begonnen; die Beschreibung des Updates (Größe, Ziel, Hashes) kommt an |
| `leaves` | die Prüf-Hashes kommen an (4 Byte pro Block). Nach einem Reboot mitten in der Übertragung landet er wieder hier: Die Hashes lagen im RAM, die empfangenen Blöcke bleiben erhalten |
| `receiving` | Blöcke kommen an |
| `complete` | jeder Block ist da und geprüft: bereit für `ota install` |
| `failed` | das Update wurde abgelehnt oder verworfen; der Sender muss neu beginnen (`ota abort`, dann erneut senden) |

| Empfangsfelder | Bedeutung |
|---|---|
| `12/32 blocks` | empfangene Blöcke (je 1 KB) von der Gesamtzahl |
| `leaves 32` | empfangene Prüf-Hashes; ein Block kann erst geprüft werden, wenn sein Hash da ist |
| `drops 0` | Blöcke, die verworfen wurden, weil sie nicht zu ihrem Hash passten (unterwegs beschädigt; sie werden erneut gesendet). Ein Zähler, der immer weiter steigt, deutet auf eine schlechte Verbindung hin |
| `3CA8FC77` | die ersten 4 Byte der ID des Updates, um Übertragungen auseinanderzuhalten |
| `1.18.0-pces_v1.1.2` | die Version, die das Update installiert (`?`, solange unbekannt) |
| `delta` / `full` | eine Änderung gegenüber dem Image, das gerade läuft, oder ein vollständiges Image |

| Boot-Felder | Bedeutung |
|---|---|
| `normal` | läuft wie gewohnt |
| `normal, confirmed by <how>` | ESP32, erster Boot nach einer Installation: Das neue Image wird behalten. `<how>`: `admin login`, `own advert relayed` (ein anderer Repeater hat sein advert weitergesendet, er sendet und empfängt also) oder `ota confirm` |
| `pending verify, N min left` | ESP32: Das neue Image läuft auf Probe; ohne rechtzeitige Bestätigung kehrt er zum vorherigen Image zurück |
| `last update rolled back` | ESP32: Das letzte neue Image wurde nicht bestätigt; das vorherige läuft wieder |
| `last install failed` | nRF52: Der Bootloader hat das Update vor dem Schreiben abgelehnt; das alte Image läuft weiter |

| Installationsfelder | Bedeutung |
|---|---|
| `slots: A/B` | ESP32: kein spezieller Bootloader nötig; Rollback funktioniert |
| `bl: ok, resumes` | nRF52: der OTA-Bootloader mit Resume: Ein Stromausfall während der Installation wird beim nächsten Einschalten zu Ende geführt |
| `bl: ok` | nRF52: ein OTA-Bootloader ohne Resume (oder eine Firmware, die zu alt ist, um es zu melden): funktioniert, aber ein Stromausfall während der Installation erfordert USB |
| `bl: no OTA bootloader` | nRF52: der Standard-Bootloader; Updates werden abgelehnt, bevor ein Block gesendet wird. Installiere den OTA-Bootloader über USB |
| `bl: too old` | nRF52: ein OTA-Bootloader, der diese Art von Update nicht anwenden kann |
| `bl: built for another app start` | nRF52: Diese Firmware wurde für ein anderes SoftDevice-Layout gebaut, als das Board hat |

<a id="de-5-install"></a>

## 5. Installieren

**!Stell vor allem anderen sicher, dass dein Akku genug Reserve hat!**

`ota on, complete 32/32 blocks, leaves 32, drops 0, 3CA8FC77 1.18.0-pces_v1.1.2 delta; boot normal; bl: ok, resumes`

Wenn `ota status` `complete` meldet, sende `ota install`. Der Repeater prüft jeden Block noch einmal, antwortet `OK - ...` und startet neu.

Oder verfolge und installiere mit Wadamesh:

| **Zwischengespeichert und geprüft** | **Installieren, nachdem du bestätigt hast** | **Installiert, bestätigt** |
|---|---|---|
| ![Bereit zur Installation](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-6-staged.png) | ![Installieren-Schaltfläche](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-7-install.png) | ![Installiert](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-8-installed.png) |


- **nRF52:** Der Bootloader schreibt das neue Image (etwa 45 s für ein Image von 470 KB) und bootet es.
- **ESP32:** Er bootet das neue Image im Zustand **pending verify**. Es wird behalten, wenn sich innerhalb der Stunde entweder ein
  Admin über LoRa anmeldet (Wadamesh macht das von selbst etwa 90 s nach Install), oder der Repeater
  sein eigenes advert von einem Nachbarn weitergesendet hört (er sendet eines 20 s nach dem Boot, danach alle 15 Minuten), oder du
  am Node `ota confirm` eingibst. Andernfalls kehrt er zum alten Image zurück. Ein Stromausfall in dieser Stunde führt ebenfalls
  zum Rollback: Sende die .mota-Datei noch einmal.
- **Stell danach die Uhr** auf Boards ohne batteriegepufferte Uhr (die nRF52-Boards): Sie kommen
  mit dem Standarddatum von MeshCore zurück, und andere Nodes ignorieren ihre adverts, bis sie gestellt ist. Wadamesh sendet
  `time <seconds>` von selbst; sonst sende `clock sync`.
- **Prüfen:** `ver` zeigt die neue Version, `ota image` den neuen Body-Hash (aus ihm wird das nächste delta erstellt),
  `ota status` `boot normal`.

Keine Antwort auf `ota install`? Der Repeater startet gleich nach seiner Antwort neu, er hat also meistens installiert.
Warte ein, zwei Minuten und prüfe mit `ver`.

<a id="de-6-troubleshooting"></a>

## 6. Fehlerbehebung

| du siehst | was es bedeutet / was zu tun ist |
|---|---|
| Der Sender meldet, das Manifest wurde abgelehnt (bad manifest) | die `.mota` ist für ein anderes Board oder ein anderes Image (vergleiche `ota image` mit der Basis der Datei), oder das Board kann ihren Codec nicht anwenden (nRF52 ohne den OTA-Bootloader) |
| `busy` | ein anderes Update ist zwischengespeichert; brich es zuerst mit `ota abort` ab |
| Ein Stromausfall oder Reboot während der Übertragung | nichts zu tun: Der Sender macht mit den bereits zwischengespeicherten Blöcken weiter |
| `drops` steigt immer weiter | eine schlechte Verbindung: Wähle eine andere Route oder eine niedrigere Rate |
| `Err - nothing complete staged` nach `ota install` | eine Installation ist schon gelaufen: Prüfe `ver` und `ota status` |
| `last update rolled back` (ESP32) | das neue Image wurde nicht innerhalb der Stunde bestätigt; das alte läuft. Installiere erneut und sorge dafür, dass sich ein Admin anmeldet |
| `last install failed` (nRF52) | der Bootloader hat es vor dem Schreiben abgelehnt (falsche Basis oder falscher Codec); das alte Image läuft |
| nRF52 hängt im Bootloader, keine App (LED dunkel, nur UF2-Laufwerk oder DFU) | das Schreiben ist fehlgeschlagen oder wurde auf einem Bootloader ohne Resume unterbrochen: Flashe neu über USB (UF2 oder serielles DFU) oder Bluetooth-DFU |

<a id="de-7-abort"></a>

## 7. Abbrechen

Wenn du `ota abort` über die CLI oder ABORT aus einer Upgrade-App sendest, wird das zwischengespeicherte Update verworfen. Ein vollständiges Update liegt bereits im Flash und ist nach einem Reboot wieder da, bis es installiert oder abgebrochen wird.

<a id="de-cli"></a>

## CLI

| Befehl | |
|---|---|
| `get pces.ota` / `set pces.ota on\|off` | Updates über das Mesh ein oder aus. Standard **aus**|
| `ota status` | das Update, der Boot-Zustand und der Installer (Schritt 4) |
| `ota image` | das laufende Image: `<hw_id> <version> target <target_id> body <body hash> len <body length>`; ein delta wird für diesen Body-Hash erstellt |
| `ota install` | das vollständig zwischengespeicherte Update installieren und neu starten |
| `ota abort` | das zwischengespeicherte Update verwerfen |
| `ota confirm` | ESP32: ein neues Image behalten, das auf pending verify steht |

<a id="de-building-your-own-complete-firmware-images"></a>

## Eigene vollständige Firmware-Images bauen

- `pio run -e <env>` für die `*_pces_ota`-env eines Boards:

  | Board | env |
  |---|---|
  | Seeed SenseCAP Solar | `SenseCap_Solar_repeater_pces_ota` |
  | Heltec MeshTower S1 V2 | `Heltec_tower_v2_repeater_pces_ota` |
  | RAK WisBlock RAK4631 | `RAK_4631_repeater_pces_ota` |
  | RAK WisBlock RAK3401 + RAK13302 1 W | `RAK_3401_repeater_pces_ota` |
  | Heltec T114 (mit / ohne Display) | `Heltec_t114_repeater_pces_ota`, `Heltec_t114_without_display_repeater_pces_ota` |
  | B&Q Station G3 | `Station_G3_ESP32_repeater_pces_ota` |
  | Heltec WiFi LoRa 32 V3 | `Heltec_v3_repeater_pces_ota` |
  | Heltec V4 | `heltec_v4_repeater_pces_ota` |

  Der `EndF`-Hook (`tools/mota/pio_endf.py`) hängt
  die Identität des Images an; auf nRF52 braucht er `intelhex` im eigenen Python von PlatformIO (`<platformio python> -m
  pip install intelhex`, oder `<venv>/bin/pip install intelhex` bei einer venv-Installation); ohne es bricht der Build
  beim `.hex` ab.
- Nur Images aus derselben env werden angenommen (die Target-ID wird aus dem env-Namen abgeleitet). Eine OTA-env
  ist die Repeater-env des Boards plus `-D PCES_OTA -D OTA_FLASH_STORE -D MOTA_HW_ID='"<board>"'`,
  `src/helpers/ota/` und der `EndF`-Post-Build-Hook; der SenseCAP fügt
  `-D MOTA_NRF52_APP_BASE_ADDR=0x27000` hinzu (sein SoftDevice ist S140 7.3.0).
- nRF52-Bootloader: `make BOARD=<board>` im Bootloader-Repo (vk496/Adafruit_nRF52_Bootloader_OTAFIX,
  Branch `feature/ota-delta-apply`, mit den Patches in `tools/bootloader/`): `sensecap_solar_p1`,
  `heltec_t114` (der T114 und der MeshTower), `wiscore_rak4631_board` (der RAK4631 und der RAK3401).
  Installiere ihn über USB (seine `update-*.uf2` auf das UF2-Laufwerk). Das Release enthält sie fertig gebaut.
- **Baue reproduzierbar.** Ein delta wird aus genau dem Image erstellt, das ein Node ausführt. Bibliotheken kompilieren
  `__DATE__ __TIME__` in das Image (RadioLib, der RNG von Crypto: 11 Byte), setze also `SOURCE_DATE_EPOCH` für
  jeden Build: Dieselbe Quelle und derselbe Wert ergeben dann dasselbe Image, Byte für Byte, und ein delta
  kann aus einem Neubau erstellt werden. Ohne das behalte jede geflashte `firmware.hex` (oder die `.bin` im DFU-`.zip`,
  die `EndF` enthält) und erstelle das nächste delta daraus.
- **Releases.** Die `PCES Release`-Action (`.github/workflows/pces-release.yml`, bei einem gepushten Tag oder über Run
  workflow) baut jedes Board in `tools/release/boards.json` mit dem Tag als Version und
  `SOURCE_DATE_EPOCH` auf den Zeitpunkt des letzten Commits gesetzt, der etwas außerhalb von `docs/`, `tools/`,
  `.github/` und `*.md` geändert hat (ein annotierter Tag kann ihn mit einer Zeile `source-date-epoch: <seconds>` festlegen). Für
  jedes Board mit Updates über das Mesh erstellt sie ein Zip mit den Images, dem nRF52-OTA-Bootloader,
  `install.txt`, `about.txt`, `SHA256SUMS` und `deltas/` (eine `.mota` von jedem früheren Release-Image,
  jede durch Anwenden geprüft; eine, die zu groß zum Zwischenspeichern ist, wird als nur USB aufgeführt), dazu `images.json` für das
  Release. Der nRF52-Bootloader wird aus dem neuesten früheren Zip übernommen, sonst aus
`tools/release/bootloaders/` genommen. Boards sind in `boards.json` nach Art aufgeführt: `nrf52_ota` und `esp32_ota`
haben Updates über das Mesh, `nrf52` und `esp32` nicht und bekommen ein `<env>_NO_OTA-<tag>.zip` mit ihren USB-,
Bluetooth- oder Wi-Fi-Images. `tools/release/release.py` stellt alles zusammen. Das Release bleibt als Entwurf zum Prüfen
  und Veröffentlichen liegen. Tests: `pytest tools/mota tools/release`.

</details>

<a id="translation-ja"></a>

<details>
<summary><b>日本語（機械翻訳）</b></summary>

<a id="ja-lora-ota-updating-repeater-firmware-over-the-mesh"></a>

# LoRa-OTA: メッシュ経由でリピーターのファームウェアを更新する 

<a id="ja-overview"></a>

## 概要 
PCES リピーターファームウェアを使うと、リピーターは LoRa 経由でファームウェア更新を受け取れます。そのリピーターに
admin としてログインしたステーションが `.mota` ファイルをブロックごとに送り、リピーターはすべてのブロックを検査して保持し、
admin が `ota install` と入力したときにのみインストールします。ステーションはこれらのブロックを自ら選んだルートに沿って **direct** で送り、
**flood は決して行わず**、設定したエアタイム予算（「ウィンドウ」）に合わせて**送信ペースを自ら調整します**。

このページはオペレーター側の説明です。必要なもの、更新の送り方、リピーターの応答の読み方、
問題が起きたときの対処を扱います。送信側や受信側を実装する方向けのプロトコル自体は
[`ota_protocol_spec.md`](ota_protocol_spec.md) にあります。


<a id="ja-supported-hardware"></a>

## 対応ハードウェア

| ボード | プラットフォーム | インストール方式 | `.mota` の格納容量 |
|---|---|---|---|
| Seeed SenseCAP Solar | nRF52 | OTA ブートローダー（`sensecap_solar_p1`）、ロールバックなし | 84 KB |
| Heltec MeshTower S1 V2 | nRF52 | OTA ブートローダー（`heltec_t114`）、ロールバックなし | 88 KB |
| RAK WisBlock RAK4631 | nRF52 | OTA ブートローダー（`wiscore_rak4631_board`）、ロールバックなし | 88 KB |
| RAK WisBlock RAK3401 + RAK13302 1 W | nRF52 | RAK4631 の OTA ブートローダー、ロールバックなし | 88 KB |
| Heltec T114（ディスプレイあり / なし） | nRF52 | OTA ブートローダー（`heltec_t114`）、ロールバックなし | 88 KB |
| B&Q Station G3 | ESP32 | A/B アプリスロット、ロールバックあり | 約 1.3 MB（標準テーブルでは 32 KB、下記参照） |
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
- **Station G3 のパーティションテーブル:** v1.18.0-pces_v1.1.8 以降、G3 ビルドのアプリスロットは標準テーブルの 1.25 MB ではなく 2.5 MB が 2 つです。メッシュ経由の更新ではテーブルは変わりません。`-merged.bin` を USB で一度書き込んでください（0x0 に、消去なしで）。ファイルシステムは移動しないので、ID と設定は残ります。それまでは `ota status` に `old table` と表示され、約 32 KB までの delta しか収まりません。
- 各ボードの詳細（フラッシュレイアウト、ブートローダーのピン、テスト内容）は仕様書の
  付録 A にあります。

<a id="ja-1-bench-prepare-the-repeater"></a>

## 1. ベンチでリピーターを準備する

1. ボードのブートローダーとリピーターソフトウェアを USB でインストールします（リリース zip に `install.txt` があります）。
2. 更新を有効にします: `set pces.ota on`（デフォルトは **off**: それまでリピーターは更新
   リクエストに一切応答しません）。 
3. 確認: `ota status` が `ota on, idle; boot normal;` と表示し、続いて `slots: A/B`（ESP32）または
   `bl: ok, resumes`（nRF52）と表示されるはずです。`bl:` の後にそれ以外が表示される場合は、まだインストールできません（手順 4）。
4. リピーターを現場に設置します

<a id="ja-2-get-the-right-mota-delta-file"></a>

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

<a id="ja-3-send-the-delta-file"></a>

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

<a id="ja-4-monitor-progress"></a>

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

<a id="ja-interpreting-what-ota-status-is-reporting"></a>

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

<a id="ja-5-install"></a>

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

<a id="ja-6-troubleshooting"></a>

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

<a id="ja-7-abort"></a>

## 7. 中止

CLI で `ota abort` を送るか、更新アプリから ABORT を送ると、ステージされた更新が破棄されます。完了した更新はすでにフラッシュ上にあり、インストールまたは中止されるまではリブート後も残ります。

<a id="ja-cli"></a>

## CLI

| コマンド | |
|---|---|
| `get pces.ota` / `set pces.ota on\|off` | メッシュ経由の更新のオン / オフ。デフォルトは **off**|
| `ota status` | 更新、ブート状態、インストーラー（手順 4） |
| `ota image` | 実行中のイメージ: `<hw_id> <version> target <target_id> body <body hash> len <body length>`。delta はその body ハッシュに対して作られます |
| `ota install` | ステージ完了した更新をインストールして再起動します |
| `ota abort` | ステージされた更新を破棄します |
| `ota confirm` | ESP32: pending verify 状態の新しいイメージを保持します |

<a id="ja-building-your-own-complete-firmware-images"></a>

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

</details>

<a id="translation-zh"></a>

<details>
<summary><b>简体中文（机器翻译）</b></summary>

<a id="zh-lora-ota-updating-repeater-firmware-over-the-mesh"></a>

# LoRa-OTA：通过 mesh 网络更新中继固件 

<a id="zh-overview"></a>

## 概述 
使用 PCES 中继固件，中继可以通过 LoRa 接收固件更新：以其管理员身份登录的站点将 `.mota` 文件逐块发送给它，中继校验并保存每一块，
只有在管理员输入 `ota install` 时才会安装。站点沿其选定的路由以 **direct** 方式发送这些块，
**从不 flood**，并按你设定的空口时间预算**自行控制节奏**（"窗口"）。

本页面向操作员：你需要准备什么、如何发送更新、如何解读中继的
应答，以及出现问题时该怎么办。协议本身（供编写发送端或
接收端的人参考）见 [`ota_protocol_spec.md`](ota_protocol_spec.md)。


<a id="zh-supported-hardware"></a>

## 支持的硬件

| 板子 | 平台 | 安装方式 | `.mota` 可用空间 |
|---|---|---|---|
| Seeed SenseCAP Solar | nRF52 | OTA bootloader（`sensecap_solar_p1`），无回滚 | 84 KB |
| Heltec MeshTower S1 V2 | nRF52 | OTA bootloader（`heltec_t114`），无回滚 | 88 KB |
| RAK WisBlock RAK4631 | nRF52 | OTA bootloader（`wiscore_rak4631_board`），无回滚 | 88 KB |
| RAK WisBlock RAK3401 + RAK13302 1 W | nRF52 | RAK4631 的 OTA bootloader，无回滚 | 88 KB |
| Heltec T114（带 / 不带显示屏） | nRF52 | OTA bootloader（`heltec_t114`），无回滚 | 88 KB |
| B&Q Station G3 | ESP32 | A/B 应用分区，可回滚 | 约 1.3 MB；使用原厂分区表时为 32 KB（见下文） |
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
- **Station G3 分区表：**从 v1.18.0-pces_v1.1.8 起，G3 固件有两个 2.5 MB 的应用分区，取代原厂分区表的 1.25 MB。通过网状网络更新不会改变分区表：请通过 USB 刷写一次 `-merged.bin`（写入 0x0，不擦除）。文件系统位置不变，因此身份和设置会保留。在此之前，`ota status` 会显示 `old table`，只能容纳约 32 KB 以内的 delta。
- 各板子的详细信息（闪存布局、bootloader 引脚、已测试内容）见规范的
  附录 A。

<a id="zh-1-bench-prepare-the-repeater"></a>

## 1. 在台架上准备中继

1. 通过 USB 安装板子的 bootloader 和中继软件（其发布 zip 中有 `install.txt`）。
2. 开启更新：`set pces.ota on`（默认**关闭**：在此之前中继不应答任何更新
   请求）。 
3. 检查：`ota status` 应显示 `ota on, idle; boot normal;`，随后是 `slots: A/B`（ESP32）或
   `bl: ok, resumes`（nRF52）。`bl:` 后面如果是其他内容，说明它目前还无法安装（第 4 步）。
4. 将中继部署到现场

<a id="zh-2-get-the-right-mota-delta-file"></a>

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

<a id="zh-3-send-the-delta-file"></a>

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

<a id="zh-4-monitor-progress"></a>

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

<a id="zh-interpreting-what-ota-status-is-reporting"></a>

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

<a id="zh-5-install"></a>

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

<a id="zh-6-troubleshooting"></a>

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

<a id="zh-7-abort"></a>

## 7. 中止

通过 CLI 发送 `ota abort`，或在升级应用中执行 ABORT，会丢弃暂存的更新。完整的更新已经存放在闪存中，重启后仍会存在，直到被安装或中止。

<a id="zh-cli"></a>

## CLI

| 命令 | |
|---|---|
| `get pces.ota` / `set pces.ota on\|off` | 开启或关闭通过 mesh 网络的更新。默认**关闭**|
| `ota status` | 更新、启动状态和安装器（第 4 步） |
| `ota image` | 正在运行的镜像：`<hw_id> <version> target <target_id> body <body hash> len <body length>`；delta 针对该 body 哈希制作 |
| `ota install` | 安装已完整暂存的更新并重启 |
| `ota abort` | 丢弃暂存的更新 |
| `ota confirm` | ESP32：保留处于 pending verify 状态的新镜像 |

<a id="zh-building-your-own-complete-firmware-images"></a>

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

</details>
