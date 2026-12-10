# PCES firmware updates over the mesh (firmware spec, draft v0)

A repeater running this firmware can receive a new firmware image over LoRa from one station that is
logged in as its admin, keep it staged, and install it when that admin says so. The station decides
the route (direct, both ways), the order and the pace. Nothing is flooded. Nothing is sent unless the
station asks, and nothing installs without a separate command.

Status: built for the Heltec V4 (env `heltec_v4_repeater_pces_ota`), the SenseCAP Solar (env
`SenseCap_Solar_repeater_pces_ota`) and the MeshTower S1 V2 (env `Heltec_tower_v2_repeater_pces_ota`;
both nRF52, see Install on nRF52), host-tested. Run on air on the SenseCAP Solar (2026-12-04/05) and
the MeshTower S1 V2 (2026-12-05/06): updates over one relay, installed and booted, a power cut
mid-transfer resumed and installed. The V4 is in the release (env `heltec_v4_repeater_pces_ota`, the
same ESP32 update code as the Station G3 and Heltec V3, which have run on air) but has not been run on air. Request type `0x1E` is provisional
until MeshCore allocates one.

## What is reused

Storage and verification come from MeshCore PR #2864 (vk496, `feature/ota-lora`), ported unchanged
into `src/helpers/ota/`: the `.mota` container (manifest, merkle `leaves[]`, payload, trailer), the
`EndF` self-identity trailer (`tools/mota/pio_endf.py`), the merkle tree, the ESP32 flash store
(the container staged in the inactive A/B slot, writes coalesced per 4 KB sector), the signer
allowlist, the detools decoder and the apply step with its checks (`image_hash`, `hw_id`,
`base_hash`, signature). A `.mota` built with #2864's tools works here.

Not ported: #2864's LoRa transport (`PAYLOAD_TYPE_OTA` floods, discovery beacons, `OTA_HAVE`
gossip, re-seeding, folder and serial sources) and its CLI. `OtaSelf.cpp` lost `ota_serve_self`
(serving its own image to others); nothing else was changed.

## The request

`PAYLOAD_TYPE_REQ` from a logged-in client (`CMD_SEND_BINARY_REQ` on a companion). It is handled in
`onPeerDataRecv` before the stock `handleRequest`, because only there is the packet's route known.
It is answered only when **all** of these hold, and otherwise not at all:

- `pces.ota` is on;
- the client is an admin;
- the request came **direct**, and the client has a stored route back (`out_path`): a stock request
  arriving as a flood is answered with a flooded PATH, and one with no route back with a flood reply;
  both are what this transport never does;
- its timestamp is newer than the client's last (replay). It is advanced here, also for requests
  that get no answer.

The answer goes direct along `out_path`, as `PAYLOAD_TYPE_RESPONSE` with the request timestamp as tag.

```
[0x1E][op][mid 4] + op data          little-endian; mid = the manifest's merkle_root
```

The decrypted request carries the cipher's zero padding, so no length is taken from the packet:
every length comes from the request's own fields or the image geometry.

| op | data | answer (after `[tag 4][version = 1][status][state]`) |
|---|---|---|
| `0x00 INFO` | (mid ignored) | running image, boot state, staged session (below) |
| `0x01 MANIFEST` | frag u8, frag_total u8 (= 2), bytes (128, then 69) | after every fragment; after the last, the manifest has been checked and the container staged |
| `0x02 LEAVES` | first u16, n u8 (1..32; bit 7: answer wanted), n × leaf 4 | leaves received u16. The range completing the set always answers: the leaves have been checked against the root |
| `0x03 DATA` | block u16, frag u8 (bit 7: answer wanted), bytes (128; the last fragment of the last block shorter) | only with bit 7: block u16, fragments held u8 (`0xFF` = written), written u8, blocks present u16 |
| `0x04 STATUS` | from u16 | present u16, count u16, from u16, bits u16, drops u16, bitmap of up to 1024 blocks from `from` |
| `0x05 ABORT` | | the session is dropped |

INFO answer (45 bytes): `[valid u8][target_id u32][fw_version u32][body_hash 8][body_len u32]`
from the running image's `EndF`; `[boot u8][minutes left u8]` (0 normal, 1 pending verify, 2 the
last update was rolled back); then the session: `[mid 4][present u16][count u16][leaves u16]
[drops u16][flags u8][codec u8][fw_version u32][manifest fragments u8]`.

Status: 0 ok, 1 bad state, 2 bad manifest, 3 does not fit, 4 bad leaves, 5 I/O error, 6 busy,
7 bad request. State: 0 idle, 1 manifest, 2 leaves, 3 receiving, 4 complete, 5 failed.

DATA and LEAVES without the answer bit get no answer even on an error: the fragment that asks
reports it. Sizes: DATA is 1 + 1 + 4 + 2 + 1 + 128 = 137 bytes of the 143 a companion frame carries;
a STATUS answer is 4 + 3 + 10 + 128 = 145 of the 167 a response carries.

## Order and checks

1. **MANIFEST**, two fragments (the manifest is a fixed 197 bytes). Refused (status 2) unless:
   `merkle_root` = mid; the target id and `hw_id` are this image's (from its `EndF`; skipped when
   either side is unknown); the codec is one this platform applies (ESP32: full, detools sequential,
   detools in-place, and from PCES v1.1.3 detools sequential with LZMA); a delta's `base_hash` is the running image's body hash; blocks of 128 to 1024
   bytes. Then the store places the container (status 3 if it doesn't fit) and the header, manifest
   and trailer are written; every leaf slot is erased (= no block present).
2. **LEAVES**: all `leaves[]` (4 bytes per block; 37 requests for a 1157-block V4 image), kept in
   RAM. When the last arrives, they must give the root (else status 4 and they are all sent again),
   and any block already staged must carry the same leaf (else state failed: ABORT).
3. **DATA**: blocks in any order, each in 8 fragments of 128 bytes. One block is reassembled at a
   time: a fragment of another block drops the partial one. A complete block must match its leaf;
   then the payload is written and its leaf after it, so a staged leaf always means its block is
   there. A mismatch drops the block (counted in drops) and it is sent again. #2864's per-block proof
   round trip isn't needed: the leaves were checked against the signed root once.
4. Progress is persisted after every block (`checkpoint`: the open payload sector and the meta
   region). At LoRa block rates that is a few sector erases an hour.
5. When every block is present the store is finalized: state complete.

## After a reboot

At start the store is searched for a staged container (`reopen`). One whose manifest still fits
this image is adopted in state leaves with its present blocks counted: the verified leaves were in
RAM, so the station sends LEAVES again (INFO shows leaves 0), then the missing blocks. A complete
container is checked against its root from the staged leaves and adopted as complete.

A MANIFEST for the staged firmware is accepted and changes nothing; one for another firmware answers
busy until ABORT. ABORT spoils the container's header so a reboot doesn't adopt it again, except a
complete container, which is already committed to flash: it comes back after a reboot.

ESP32: an install leaves its container in the slot, and `reopen` scans the slot from the top down.
Before v1.1.6 an earlier update's header above the new container's start was found first after a
reboot and refused (another base), so the transfer started again from block 0 (G3, 2026-12-08: power
cut after 6 of 15 blocks). Staging a container now erases old headers above its own.

## Install (ESP32)

Not a request: the CLI command `ota install`, typed at the node or sent by the admin over the
console. It runs #2864's apply on the complete container (signature and allowlist when signed,
`image_hash`, delta decode into the inactive slot), arms the slot, answers, and reboots once the
answer has gone out (at most 15 s later). An unsigned image installs; a signed one only if its
signer is in the allowlist, which is empty: the `ota key` commands are not ported yet.

## Rollback (ESP32)

The bootloader in the Arduino core 2.0.17 build has rollback, but the core confirms every new image
in `initArduino()` before `setup()`. This firmware defines `verifyRollbackLater()` to return true,
so a new image boots **pending verify** and:

- confirms itself when it hears **its own advert relayed** by a neighbour (v1.1.8 and later): 20 s
  after boot it floods an advert (the usual boot advert is zero-hop, which no one relays), then
  again every 15 minutes until confirmed, and keeps the first 8 bytes of each one's signature. A
  received flood advert with its own key, that signature and at least one hop in its path proves
  the new image transmits on the right channel and receives. Hearing any packet would prove only
  the receiver: a broken transmit side (PA enable, RF switch, power setting) would then be kept,
  and a repeater that can't answer can't be updated again without a site visit;
- is confirmed by the first **admin login received over LoRa** (it proves the radio receives and
  decodes and the operator can reach it; Commsol logs in by itself after Install), or by
  `ota confirm` at the node;
- is rolled back (`esp_ota_mark_app_invalid_rollback_and_reboot`) if not confirmed within an hour (60 minutes, `OTA_VERIFY_MINUTES`; 30 before v1.1.3);
- runs with the loop watchdog on (`enableLoopWDT`, 5 s) until confirmed, so a hung loop resets, and
  any reset before confirmation boots the previous image.

A power cut in that hour rolls back a good image (the safe direction): `ota install` again.
`ota status` and INFO say "pending verify, N min left" or "last update rolled back"; once
confirmed, `ota status` says how until the next reboot ("normal, confirmed by own advert relayed",
"by admin login" or "by ota confirm"). This applies
to every new image, also one installed with `start ota` over WiFi. An image flashed over USB (otadata
erased) is not affected.

## ESP32 boards: Station G3 (first update over the mesh 2026-12-08)

Env `Station_G3_ESP32_repeater_pces_ota` (`variants/station_g3_esp32`, hardware id `Station_G3_ESP32`).
It keeps the board's stock partition table, so updating a G3 that runs MeshCore keeps its identity
and settings (SPIFFS): two app slots of 0x140000 (1,310,720 bytes), SPIFFS at 0x290000.

- The image is about 1,251,000 bytes with EndF (95.4 % of a slot with the display pages and the
  LZMA decoder). A delta `.mota` is staged sector-aligned at the top of the spare slot and decoded
  into its bottom (`OtaStoreFlashEsp32::layout`), so the room for a `.mota` is the slot less the new
  image, rounded up to a 4 KB sector: **about 56 KB**. `make_delta` checks the same rule and exits 2
  above it.
- The delta is detools **sequential**, made from the two `firmware.bin` files (the release zips'
  `-update.bin`): no apply workspace, the old image is read from the running slot. On ESP32 a code
  change moves addresses all through the image, so the patch is large before compression: for the
  display pages (v1.1.2 to v1.1.3) 175 KB with crle, 66 KB with heatshrink, **37 KB with LZMA**.
- **Codec 3, LZMA** (from PCES v1.1.3, ESP32): the patch is made with compression "none" and the
  whole of it compressed as one LZMA "alone" stream (dictionary 16 KB, lc 3, lp 0, pb 2), with the
  patch's length in front as a u32 (little-endian). The firmware decompresses it as detools reads
  it (`OtaLzmaReader.h`, LZMA SDK `LzmaDec`, `src/helpers/ota/lzma`), reading the staged payload in
  256-byte chunks: about 16 KB of tables plus the dictionary, allocated before the slot is erased, so
  a `.mota` asking for more (dictionary over 64 KB, lc + lp over 3) is refused with nothing touched.
  The image carries the text `pces-ota-codecs=0,1,2,3`; `make_delta` uses LZMA only when the image
  the delta is made from has it (a node running an earlier build lists codecs 0 to 2, refuses an LZMA
  manifest before any block, and gets crle), and `--crle` forces crle.
  Checked on the host: the firmware's reader and `detools.c` rebuilt v1.1.3 from v1.1.2 and the
  36,856-byte payload byte for byte; under AddressSanitizer, flipped bits, cut payloads, bad
  properties, a 1 MB dictionary and a wrong length were all refused without a fault.
- Between two builds differing only in version the delta is one block (331 to 1,044 bytes).
- A full image (codec 0) fits too (payload at the slot's bottom, header at its top) but is ~1,210
  blocks: not practical over LoRa.
- Rollback as above: the new image boots pending verify and needs an admin login over LoRa within
  an hour. That holds for a Wi-Fi `start ota` update of this build too.
- The spare slot holds only the image a rollback returns to. A new image's first boot (pending
  verify) drops any `.mota` still staged there (`OtaStoreFlashEsp32::discard_staged`: the header
  sectors only, the image untouched). After a rollback, the rolled-back update's `.mota` is dropped
  when its image is the one in the slot (`staged_image_in_slot`); a transfer started since stays.
  Before this, a `.mota` left from an earlier update showed in `ota status` as staged and a plain
  `ota install` tried it (the base and image hash checks kept it from installing anything wrong).
  One cost: a full-image `.mota` (codec 0) received completely after a rollback and not installed
  before a reboot looks spent too (its payload is the image in the slot) and is dropped.
  On air 2026-12-09 (G3, over one relay): bench v1.1.8 -> v1.1.1 (31 blocks) booted pending with the
  v1.1.8 `.mota` in the spare slot; it was dropped (`ota status` idle, `ota install` "nothing complete
  staged"), and v1.1.1 confirmed itself. Then v1.1.1 -> v1.1.2 (1 block), installed and reset within
  20 s: back on v1.1.1, "last update rolled back", the v1.1.2 `.mota` dropped, `ota install` refused.
- On air 2026-12-08: a G3 on v1.18.0-pces_v1.1.1 was sent the 1-block delta to v1.1.2 over one
  relay, installed it, booted pending verify (`ota image` showed the expected body hash) and was
  confirmed by an admin login. Console commands over the session from before the reboot don't
  confirm it: MeshCore keeps its clients across a reboot, so only a new login request counts.
  Power cut mid-transfer (2026-12-08): the first, on v1.1.3, restarted at block 0 (fixed in v1.1.6,
  see "After a reboot"); on v1.1.6, v1.1.6 -> v1.1.7 (11 blocks, LZMA) was cut after 3 blocks,
  resumed with 3 kept, completed and installed. Rollback (2026-12-08): v1.1.7 not confirmed within
  the hour went back to v1.1.6 by itself, `ota status` "last update rolled back". `make_delta` no
  longer warns for the G3.

## ESP32 boards: Heltec WiFi LoRa 32 V3 (first update over the mesh 2026-12-09)

Env `Heltec_v3_repeater_pces_ota` (`variants/heltec_v3`, hardware id `Heltec_v3`), the same firmware
and store as the G3. The V3 has 8 MB of flash, and its stock partition table (`default_8MB.csv`, as
MeshCore's own V3 builds) has two app slots of 3,264 KB (0x330000), SPIFFS at 0x670000: a V3 running
MeshCore keeps its identity and settings. The image is about 1,218,000 bytes (36 % of a slot), so the
room to stage a `.mota` is about 2 MB: any delta fits, and a full image (codec 0) would too, though at
~1,190 blocks it is still not practical over LoRa. Two builds differing only in version: 1 block
(580 bytes, LZMA).

- The V3 runs its CPU at 80 MHz (`ESP32_CPU_FREQ`). The install decodes and hashes a whole image, and
  at 80 MHz took about 24 s: the answer to `ota install` came after Commsol had stopped waiting (15 s)
  and arrived later as a DM. From PCES v1.1.5 (dd221e31) `installStaged` raises the CPU to 240 MHz for
  the install and restores the board's speed after; the serial log prints
  `OTA install: <ms> ms at 240 MHz (board 80 MHz)`. Measured: 8,034 and 8,081 ms.
- On air 2026-12-09 (bench builds, over one relay, all checked with `ver`, `ota status`, `ota image`):
  v1.1.1 (USB) -> v1.1.2, confirmed by its own advert relayed. Power cut at block 5 of 16
  (v1.1.2 -> v1.1.3): resumed with the blocks kept, completed, installed. Rollback (v1.1.3 -> v1.1.4,
  `reboot` before the verify advert): back on v1.1.3, "last update rolled back" (v1.1.3 predates the
  spare-slot fix, so the v1.1.4 `.mota` stayed staged). Power cut right after `ota install`
  (v1.1.4 -> v1.1.5): old image kept, 25/25 blocks still staged, installed again from Commsol.
  Pending boots of v1.1.5 and v1.1.6 dropped their `.mota` (idle). v1.1.5 -> v1.1.6 from Commsol: the
  answer arrived in time. Rollback with the fix (v1.1.6 -> v1.1.7, `reboot` before the verify advert):
  back on v1.1.6, "last update rolled back", the v1.1.7 `.mota` dropped, `ota install` refused.
  In the release (`boards.json`, esp32_ota) from then; `make_delta` no longer warns for it.

## Install on nRF52

One app slot, so the firmware cannot write the new image itself. #2864's nRF52 path is used as it is:
the received `.mota` is staged in the free flash below the file system (`OtaStoreFlashNrf52`,
bottom-aligned so it ends at 0xD4000), `ota install` checks it (`ota_apply_mota_nrf52`: merkle root,
signature when signed, base hash against the running image's `EndF`), writes `APRV` into its approval
field, answers, and resets with `GPREGRET = 0x6A`. The bootloader (vk496/Adafruit_nRF52_Bootloader_OTAFIX,
branch `feature/ota-delta-apply`) finds the highest `.mota` below 0xD4000, checks trailer, approval,
codec and base hash once more, clears the approval, applies the delta in place over the app and checks
`image_hash` before it marks the app valid.

- **The OTA bootloader is required.** It carries a `MOTABLDR` marker (apply ABI, codec mask) that the
  firmware looks for at start-up. Without it, or when the SoftDevice's app start differs from the one
  the firmware was built for, the node accepts no codec at all: every manifest is refused before a
  block is sent. Stock Seeed / Adafruit bootloaders have no marker.
- **In-place deltas only** (codec 2, `detools` in-place, memory 0x98000, segment 4096). A full image
  cannot be applied, and would not fit beside the running one anyway. The apply needs the new image
  in [app start, app start + 0x98000) and the staged `.mota` above that and below 0xD4000: on the
  SenseCAP (app at 0x27000) that leaves 84 KB for the `.mota`.
- **No rollback.** Any check failing before the write (no approved `.mota`, wrong base, wrong codec)
  clears the approval and boots the old image; `ota status` and INFO then say "last install failed"
  (boot state 3, from the code the bootloader leaves in `GPREGRET2`). A failure during the write
  (detools error, wrong size, `image_hash` mismatch) leaves a broken app: the node then needs USB
  (UF2 / serial DFU) or Bluetooth DFU on site. A reset or power cut during the write did too, until
  the bootloader learned to resume it (below). `ota confirm` does nothing here.
- The SenseCAP is on S140 7.3.0, so its app starts at 0x27000, not #2864's 0x26000 (RAK4631, S140
  6.1.1): its env sets `-D MOTA_NRF52_APP_BASE_ADDR=0x27000`. The bootloader takes the app start from
  the SoftDevice at run time and needs no change for it.
- The MeshTower S1 V2 is on S140 6.1.1 (app at 0x26000, the default). It ships with Heltec's T114
  bootloader (Board-ID HT-n5262); the OTA bootloader's board `heltec_t114` builds for it unchanged.
  That board drives P0.21 high at every boot (the Tower's battery-divider enable) and P0.15 low in BLE
  DFU mode only (the Tower's PA enable). The Tower's external watchdog is fed right before the reboot
  into the bootloader (`ota_before_reboot()`), so the apply starts with its whole interval.

- The RAK WisBlock RAK4631 (RAK4630 module; env `RAK_4631_repeater_pces_ota`, hardware id `RAK_4631`,
  run on a device 2026-12-09) is on S140 6.1.1: app at 0x26000, as #2864's own
  target. The OTA bootloader is the same branch built for board `wiscore_rak4631_board` (33.9 KB;
  UF2 drive `RAK4631`, Board-ID `WisBlock-RAK4631-Board`, Bluetooth DFU name `4631_DFU`); no board
  hooks needed (no external watchdog, no amplifier enable). The image is about 470,900 bytes, so the
  room to stage a `.mota` is about 88 KB. Host-checked with real builds through the bootloader's
  `test/apply_sim`: v1.1.1 -> v1.1.2 (version only, 2 blocks) and v1.1.2 -> a build with
  `MESH_DEBUG` and packet logging (55.6 KB, 54 blocks) both applied and matched the new image.
  On the device (2026-12-09): the first install over the mesh was cut mid-write and left it in the
  bootloader (no app), which led to the resume below; with the `-resume1` bootloader, v1.1.2 -> v1.1.3
  over one relay, power cut at about 20 s into the install, finished at the next power-on (`bl: ok,
  resumes`). The tests run on the SenseCAP Solar and MeshTower (power cut mid-transfer, resume of the
  transfer, refused installs) cover the same firmware code and were not repeated. In the release
  (`boards.json`, kind `nrf52_ota`) since 2026-12-09.

- The Heltec T114 has two builds, with display (env `Heltec_t114_repeater_pces_ota`, hardware id
  `Heltec_t114`) and without (env `Heltec_t114_without_display_repeater_pces_ota`, hardware id
  `Heltec_t114_no_display`): separate targets, so a delta for one is never taken by the other. Run on
  a device 2026-12-10 (with display). S140 6.1.1, app at 0x26000. The OTA bootloader is board
  `heltec_t114`, the same file as the MeshTower's (Heltec's own T114 board definition; on the T114,
  P0.21 is the GPS power enable, high while in the bootloader, and P0.15 the display backlight, low in
  Bluetooth DFU mode). No board hooks: no external watchdog, no amplifier enable. Images: 425,340 bytes
  with display, 389,308 without, both under the RAK4631's. Host-checked with real builds: v1.1.1 ->
  v1.1.2 (2 blocks each) through `test/apply_sim` and `test/resume_sim` (every single cut, whole and
  half done, and double cuts), both passing. On the device (2026-12-10, with display, bootloader
  `-resume1`): v1.1.1 -> v1.1.2 over one relay, installed (`ota image` body c4714b3031e9823d, len
  425,340); then v1.1.2 -> v1.1.3 with a power cut during the install, finished at the next power-on.
  The build without display differs only in the display code and was not run separately; the tests
  run on the SenseCAP Solar and MeshTower (power cut mid-transfer, resume of the transfer, refused
  installs) cover the same firmware code. Both in the release (`boards.json`, kind `nrf52_ota`) since
  2026-12-10.

- The RAK3401 (with the RAK13302 1 W module; env `RAK_3401_repeater_pces_ota`, hardware id `RAK_3401`)
  uses the RAK4631's OTA bootloader, board `wiscore_rak4631_board`: the same SoftDevice (S140 6.1.1,
  app at 0x26000), USB ids and LED pins (P1.03, P1.04), and P0.08, the bootloader's DFU button, is
  Serial2 RX on both. Image 439,988 bytes. Host-checked with real builds: v1.1.1 -> v1.1.2 (2 blocks)
  through `test/apply_sim` and `test/resume_sim`, both passing. In the release since 2026-12-10, not
  yet run on a device.

### Resume after a reset during the install (nRF52)

The write takes about 45 s for a 470 KB image (each 4 KB segment of the old image is erased and
written once to move it up, then once more as the new image is written from the bottom). On
2026-12-09 a RAK4631 bench unit lost it after 403 of 690 flash operations: the new image was in place
up to 0x39000 (page 0x39000 erased), the old one moved up to 0x4B000, and the app no longer started
(no USB port, LED dark). `CURRENT.UF2` read from its UF2 drive matched, to the byte, the state the
bootloader's own apply reaches in the host simulator after operation 403. detools kept its progress
(the "step") in RAM only, and the approval had been cleared before the write, so nothing carried on.

The OTA bootloader with `tools/bootloader/0001-ota-resume.patch` (version `...-g21c8a9c-resume1`)
resumes the write:

- Every step detools completes is logged in flash, in the page just below the staged `.mota` (above
  the workspace, which ends at the app start + the patch's memory size 0x98000). The page cache is
  flushed before a step is logged, so a logged step is fully written. Records are two words (value,
  complement); one cut while being written fails the check and is skipped. The header ties the log
  to the `.mota` (address, image hash, payload size).
- At every boot, whatever woke the board, an unfinished log for the staged and approved `.mota`
  carries the write on: steps up to the last logged one are skipped, the one under way is done again
  from its start (detools' in-place format allows it). The result is checked against the image hash
  and committed as before; `GPREGRET2` is 0xB9 then (0xB8 without a resume).
- The approval stays on the `.mota` until the write ends (DONE or ABORT in the log), then it is
  cleared. A failure (detools error, wrong size, hash mismatch) logs ABORT: never retried.
- Entering DFU (double reset, UF2 / serial / Bluetooth DFU) marks an unfinished write aborted, so an
  image flashed there is never overwritten by carrying the old write on.
- The log needs a free page between the workspace and the `.mota`: a `.mota` that leaves none (the
  largest that still fits, within 4 KB of the limit) is written as before, without resume.
- The bootloader's marker has a flags byte (0x01: resumes); the firmware's `ota status` then says
  `bl: ok, resumes`. Older bootloaders leave it 0 (`bl: ok`).
- Host test `resume_sim` (in the bootloader's `test/`, run by `make check`): a power cut at every
  flash operation, whole and half done (a page write cut after half its words, an erase after half
  the page), then a boot; double cuts; DFU after a cut. With real RAK4631 builds, v1.1.1 -> v1.1.2
  (925 operations, the log's included) and v1.1.2 -> a debug build (937): every install completed, or,
  cut before the app region was touched, left the old image and the approved `.mota` as they were.
- On a device 2026-12-09 (RAK4631 bench unit, resume bootloader): v1.1.2 -> v1.1.3 over the mesh,
  power cut about 20 s into the write; at power-on the bootloader carried it on, and the unit came
  up on v1.1.3 (`ota image` body 37c87f044cf92084, `bl: ok, resumes`). The release carries the resume
  bootloaders from then on (`tools/release/bootloaders/`, `boards.json` bootloader_version).

Host checks (2026-12-04), two real SenseCAP builds each time, base v1.18.0-pces1: (1) to v1.18.1 (version
string only): `.mota` 1.8 KB, 13 blocks; (2) to a build with `MESH_DEBUG` and packet logging: patch
47 KB, `.mota` 49 KB, 378 blocks. Each went through Commsol's planner into the real `PcesOta` (loss 0.2,
garbled blocks, a reboot) and staged byte for byte; the bootloader's own `ota_delta.c` (its
`test/apply_sim`, app start 0x27000) applied each and the result matched the new image. The bootloader
builds for `sensecap_solar_p1` (33.7 KB of its 39 KB region). `OtaStoreFlashNrf52`'s flash writes
and the bootloader on a device are not tested.

## CLI

| command | |
|---|---|
| `get pces.ota`, `set pces.ota on\|off` | answers 0x1E and sets advert feature-1 bit `0x0010`. Default **off**. Saved as the third byte of `/pces_ls` (an older file has none: off) |
| `ota status` | state, blocks, leaves, drops, mid, version, full or delta; boot state; nRF52: `bl: ok`, or why it can't install (`no OTA bootloader`, `too old`, `built for another app start`) |
| `ota image` | the running image from its `EndF`: `<hw_id> <version> target <target_id> body <body hash> len <body length>` (without the 56-byte `EndF`; `make_delta.py` and `images.json` give the same). A delta's `base_hash` must be that body hash |
| `ota abort` | drop the staged firmware |
| `ota install` | install the complete staged firmware and reboot |
| `ota confirm` | keep a new image pending verify (ESP32) |

## Versions, releases and deltas

A release tag is `vX.Y.Z-pces_vA.B.C`: X.Y.Z is the MeshCore version it is built on and changes only
when MeshCore does; A.B.C is the version of the PCES additions. `FIRMWARE_VERSION` is set to the tag
at build (`ver` shows it). `pio_endf.py` packs it into the `EndF` and every `.mota` in a PCES layout,
`X 4 bits | Y 6 | Z 6 | A 4 | B 6 | C 6` (`motalib.pack_version`; INFO, `ota status` and `ota image`
show it as `1.18.0-pces_v1.1.0`). MeshCore's own layout, `MAJOR<<24 | MINOR<<16 | PATCH<<8 | pre`,
has 0 in its top 4 bits; a PCES version never does (X >= 1), so both read unambiguously. The first
release, v1.18.0-pces1, predates this and its images carry plain 1.18.0 (PCES v1.0.0). Tools that know
only MeshCore's layout (#2864's, `motatool`) show a PCES version wrongly. The version is for people;
what a delta is matched against is the body hash.

The `PCES Release` Action (`.github/workflows/pces-release.yml`, on a pushed tag) builds every board in
`tools/release/boards.json` with `SOURCE_DATE_EPOCH` and that version, downloads the earlier releases'
zips of the boards with updates over the mesh, and runs `tools/release/release.py`. Boards without them
(kind `nrf52` or `esp32` in boards.json) get a zip named `<env>_NO_OTA-<tag>.zip` with their USB,
Bluetooth or Wi-Fi images and texts. For each board with them (kind `nrf52_ota` or `esp32_ota`): one zip with the images, for nRF52 the
OTA bootloader (carried over from the newest earlier zip, else from `tools/release/bootloaders/`; ESP32 has none), `install.txt`, `about.txt`, `SHA256SUMS`
and `deltas/`, a `.mota` from each earlier release image to the new one. Every delta is checked by
applying it (nRF52: detools in-place, as the bootloader does; ESP32: sequential, LZMA when the
earlier image decodes it) before it is written; one too big to stage
(`FS_START - (app base + 0x98000)`: 84 KB on the SenseCAP, 88 KB on the MeshTower) is listed as USB
only. `images.json` lists, per board, the new image (version, body hash) and every delta by the body
hash it starts from. The release is left as a draft to check and publish.

`tools/mota/make_delta.py OLD NEW -o x.mota` (each a `.hex` or a release zip) makes and checks a delta
between any two OTA builds of a board in its table; exit 2 when it is too big to stage. On Windows,
`make_delta.exe` (attached to each release by the `make_delta for Windows` workflow) does the same
without Python: `pip install detools` there needs Microsoft's C++ Build Tools. Tests:
`pytest tools/mota tools/release`. How a station sends it: [`ota-sender.md`](ota-sender.md).

## Build

The `EndF` hook (`tools/mota/pio_endf.py`) needs `intelhex` in PlatformIO's own Python on nRF52
builds: `<platformio python> -m pip install intelhex` (for a venv install of PlatformIO,
`<venv>/bin/pip install intelhex`). Without it the build stops at the `.hex`.

`pio run -e heltec_v4_repeater_pces_ota`: the V4 repeater with `-D PCES_OTA -D OTA_FLASH_STORE
-D MOTA_HW_ID='"Heltec_V4"'`, `src/helpers/ota/`, and the `EndF` post-build hook. The target id in a
`.mota` is sha2-256:4 of the env name, so only images built from this env are accepted by it.
The first install is over USB; later ones can come over the mesh.

`pio run -e SenseCap_Solar_repeater_pces_ota`: the SenseCAP Solar repeater with the same flags plus
`-D MOTA_HW_ID='"SenseCap_Solar"' -D MOTA_NRF52_APP_BASE_ADDR=0x27000`. Before its first update over
the mesh the node needs the OTA bootloader (`make BOARD=sensecap_solar_p1` in the bootloader repo),
installed over USB.

`pio run -e Heltec_tower_v2_repeater_pces_ota`: the MeshTower S1 V2 repeater with the same flags and
`-D MOTA_HW_ID='"Heltec_tower_v2"'` (app at 0x26000). Bootloader: `make BOARD=heltec_t114`, installed
over USB (its `update-*.uf2`).

**Build reproducibly.** A delta is made from the exact image a node runs (its `EndF` body hash).
Libraries compile `__DATE__ __TIME__` into the image (RadioLib, Crypto's RNG: 11 bytes), so set
`SOURCE_DATE_EPOCH` for every build: the same source and the same value then give the same image,
byte for byte, and a delta can be made from a rebuild. The release Action takes the time of the last
commit that changed anything outside `docs/`, `tools/`, `.github/` and `*.md` (so a docs commit
doesn't change the images); an annotated tag can pin it with a line `source-date-epoch: <seconds>`
in its message, to rebuild a release with the images it already had. Without it, keep each flashed
`firmware.hex` (or the `.bin` in the DFU `.zip`, which carries `EndF`) and make the next delta from it.

**Hashes in software on nRF52.** MeshCore builds nRF52 with `USE_CC310_HW_CRYPTO`, and `Utils::sha256`
then runs on the CryptoCell, whose DMA reads RAM only. The OTA code hashes memory-mapped flash (the
running image for its `EndF`, the staged `.mota` at install), so `Multihash.h` uses the software
SHA-256 there. Found on the SenseCAP Solar (2026-12-04): `ota install` answered "cannot read running
firmware (no EndF)" for an image whose `EndF` was intact, as a read-back of its flash showed.

First update over the mesh (SenseCAP Solar NH-AUBURN, 2026-12-04): v1.18.0-pces1 to v1.18.1-pces1, an
in-place delta of 1814 bytes in 13 blocks, one relay (F7C3), 60 windows an hour, about 26 minutes from
start to install; the bootloader wrote it and the node booted it (`ver`, `ota status`: boot normal).

Code: `src/helpers/ota/PcesOta.{h,cpp}` (the receiver, plain C++), `examples/simple_repeater/
MyMeshPcesOta.cpp` (request gate, CLI, rollback). Host test: `test/pces/test_pcesota.cpp` (a `.mota`
pushed through the receiver as a station sends it, with padding, lost fragments, a corrupted block,
bad leaves, a reboot mid-transfer and ABORT; the staged container must equal the `.mota` byte for
byte). `test/pces/test_pcesota_esp32store.cpp` runs the real ESP32 flash store over a simulated
slot (NOR rules): a power cut after every block, with and without an earlier update's container
left in the slot, delta and full. #2864's own tests for the ported core (format, merkle tree, EndF, allowlist, detools, nRF52
flash plan) are in `test/test_ota/` and run with `pio test -e native`; its transport tests were left
out with the transport. `test/mocks/SHA256.h` is #2864's real SHA-256 (the old mock wasn't one).
