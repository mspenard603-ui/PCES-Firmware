# PCES firmware updates over the mesh: protocol specification (draft v1)

A repeater running a PCES `*_pces_ota` build can receive a new firmware image over LoRa from one
station that is logged in as its admin, keep it staged, and install it when that admin says so. The
station decides the route (direct, both ways), the order and the pace. Nothing is flooded. Nothing is
sent unless the station asks, and nothing installs without a separate command.

This document specifies both ends: the repeater (the receiver) and the station (the sender), so that
any node can be a sender: a companion firmware, a phone app, a script on a station. How to update a
repeater with it, step by step, is in [`ota-using.md`](ota-using.md).

The sender's half is written from the first sender (Commsol, run on air 2026-12-04..06 against a
SenseCAP Solar and a MeshTower S1 V2 over one relay) and keeps its numbers where they were measured.
Request type `0x1E` is provisional until MeshCore allocates one.

All integers are little-endian.

## 1. What is reused

Storage and verification come from MeshCore PR #2864 (vk496, `feature/ota-lora`), ported unchanged
into `src/helpers/ota/`: the `.mota` container (manifest, merkle `leaves[]`, payload, trailer), the
`EndF` self-identity trailer (`tools/mota/pio_endf.py`), the merkle tree, the ESP32 flash store
(the container staged in the inactive A/B slot, writes coalesced per 4 KB sector), the signer
allowlist, the detools decoder and the apply step with its checks (`image_hash`, `hw_id`,
`base_hash`, signature). A `.mota` built with #2864's tools works here.

Not ported: #2864's LoRa transport (`PAYLOAD_TYPE_OTA` floods, discovery beacons, `OTA_HAVE`
gossip, re-seeding, folder and serial sources) and its CLI. `OtaSelf.cpp` lost `ota_serve_self`
(serving its own image to others); nothing else was changed.

## 2. Image identity

Every OTA build appends an `EndF` trailer (56 bytes) to its image (`tools/mota/pio_endf.py`). It
carries:

- **target id:** sha2-256:4 of the PlatformIO env name, so a `.mota` is only accepted by images built
  from the same env;
- **hw_id:** the board (`MOTA_HW_ID`, e.g. `Heltec_V4`, `SenseCap_Solar`);
- **version:** packed as in section 13;
- **body hash** (sha2-256:8) and **body length** of the image without the `EndF`.

A delta is made for one exact image: its `base_hash` must equal the body hash of the image the
repeater runs. The CLI command `ota image` and the INFO answer (section 5) give these values.

## 3. The `.mota` file

```
"mOTA" | total u32 | manifest 197 | leaves (4 per block) | payload | "vk496"
manifest = format_ver u8 (2) | flags u8 (bit 0 full, bit 1 signed) | hash_algo u8 (0x12) | target_id u32
         | fw_version u32 | image_size u32 | payload_size u32 | block_size_log2 u8 | merkle_root 4
         | image_hash 32 | codec u8 | hw_id 32 | base_hash 8 | signer_pubkey 32 | signature 64 | approval 4
```

Codecs: 0 full image, 1 detools sequential, 2 detools in-place, 3 detools sequential with LZMA
(ESP32, PCES v1.1.3 and later). `merkle_root` is the session id, `mid`, in every request.

**A sender reads and checks the file before anything goes on air**, and refuses to send it unless:
`total` is the file length and the sizes add up; `hash_algo` is sha2-256; blocks are 128..1024 bytes
and at most 65535; every leaf is sha2-256:4 of its block and the leaves give `merkle_root` (pairs
hashed level by level, an odd last node promoted unchanged); no leaf is `FFFFFFFF` (the repeater
reads that as "not present": rebuild the image); `approval` is `FFFFFFFF`; `flags` bit 0 agrees with
the codec; a full image's payload hashes to `image_hash`; a signature, if present, verifies (Ed25519
over the first 129 bytes).

**Codec 3** (LZMA): the payload is the patch's length as a u32, then an LZMA "alone" stream (13-byte
header; dictionary 16 KB, lc 3, lp 0, pb 2) of a detools sequential patch made with compression
"none". A sender doesn't decode the payload: it sends the blocks as they are, as for any codec. An
image that can apply it carries the text `pces-ota-codecs=0,1,2,3`; `make_delta` uses codec 3 only
when the image the delta is made from has it, so a delta made from the image the repeater runs
(INFO's body hash = the manifest's `base_hash`) always suits it. A repeater that can't apply a file's
codec answers MANIFEST with bad manifest. The receiver decompresses as detools reads (`OtaLzmaReader.h`,
LZMA SDK `LzmaDec`, `src/helpers/ota/lzma`), reading the staged payload in 256-byte chunks: about
16 KB of tables plus the dictionary, allocated before the slot is erased, so a `.mota` asking for more
(dictionary over 64 KB, lc + lp over 3) is refused with nothing touched.

## 4. Route and login

### The route

Every `0x1E` request goes **direct**, and every answer comes back direct. The repeater ignores a
`0x1E` request that arrives as a flood, and answers only along the route it has stored for the
sender (`out_path`). A sender never floods a request: if its radio stack would send one as a flood
(no route stored), it sends nothing and stops the session.

- **P**, sender to repeater: a list of relay hashes, chosen by the sender. Prefer links measured
  both ways (PCES best path both ways, op 3 of the PCES service); else a direct route the sender
  has already used successfully with this repeater.
- **reverse(P)**, repeater to sender: the repeater must have it as its `out_path` for the sender. It
  learns it from a PATH packet (`PAYLOAD_TYPE_PATH`, `createPathReturn` with reverse(P) as the path,
  sent direct along P), stored by stock `onPeerPathRecv` for a client in its ACL.
- Before every window, check the route the radio stack will use is still P; if anything replaced
  it, set it back or send nothing.

### Log in as admin

The repeater answers `0x1E` only to an admin client.

1. If the repeater already knows the sender (it has logged in before; the ACL survives a reboot),
   seed reverse(P) first (PATH packet along P), then log in direct along P (`PAYLOAD_TYPE_ANON_REQ`
   with the admin password): the answer comes back direct.
2. A first login: log in direct along P. The repeater has no route back yet, so its answer floods
   once (stock firmware). Then seed reverse(P) at once. Don't log in by flood: a flooded login resets
   the stored route back, and its answer and PATH flood too.
3. The answer must say admin; a guest login gets no OTA answers.

Commsol waits about 5 s after the login before the PATH (its daemon sends one of its own first).
On ESP32 an admin login also confirms a new image that is pending verify (section 10).

## 5. Request `0x1E`

A `PAYLOAD_TYPE_REQ` from a logged-in client (`CMD_SEND_BINARY_REQ` on a companion), encrypted with
the shared secret as any request:

```
[timestamp u32][0x1E][op u8][mid 4][op data]
```

The repeater handles it in `onPeerDataRecv` before the stock `handleRequest`, because only there is
the packet's route known. It is answered only when **all** of these hold, and otherwise not at all:

- `pces.ota` is on;
- the client is an admin;
- the request came **direct**, and the client has a stored route back (`out_path`): a stock request
  arriving as a flood is answered with a flooded PATH, and one with no route back with a flood reply;
  both are what this transport never does;
- its timestamp is newer than the client's last (replay). It is advanced here, also for requests
  that get no answer.

The answer goes direct along `out_path`, as `PAYLOAD_TYPE_RESPONSE`: `[tag 4]` (the request's
timestamp), then `[version = 1][status][state]` and the op's data.

The decrypted request carries the cipher's zero padding, so the receiver takes no length from the
packet: every length comes from the request's own fields or the image geometry.

| op | data | answer (after `[tag 4][version = 1][status][state]`) |
|---|---|---|
| `0x00 INFO` | (mid ignored; a sender sends zeros) | running image, boot state, staged session (below) |
| `0x01 MANIFEST` | frag u8, frag_total u8 (= 2), bytes (128, then 69) | after every fragment; after the last, the manifest has been checked and the container staged (state leaves) |
| `0x02 LEAVES` | first u16, n u8 (1..32; bit 7: answer wanted), n × leaf 4 | leaves received u16. The range completing the set always answers: the leaves have been checked against the root |
| `0x03 DATA` | block u16, frag u8 (bit 7: answer wanted), bytes (128; the last fragment of the last block shorter) | only with bit 7: block u16, fragments held u8 (bit mask; `0xFF` = written), written u8, blocks present u16 |
| `0x04 STATUS` | from u16 | present u16, count u16, from u16, bits u16, drops u16, bitmap of up to 1024 blocks from `from` |
| `0x05 ABORT` | | the session is dropped |

INFO answer (45 bytes): `[valid u8][target_id u32][fw_version u32][body_hash 8][body_len u32]`
from the running image's `EndF`; `[boot u8][minutes left u8]` (0 normal, 1 pending verify, 2 the
last update was rolled back, 3 the last install failed); then the session: `[mid 4][present u16]
[count u16][leaves u16][drops u16][flags u8][codec u8][fw_version u32][manifest fragments u8]`.

Status: 0 ok, 1 bad state, 2 bad manifest, 3 does not fit, 4 bad leaves, 5 I/O error, 6 busy,
7 bad request. State: 0 idle, 1 manifest, 2 leaves, 3 receiving, 4 complete, 5 failed.

DATA and LEAVES without the answer bit get no answer even on an error: the fragment that asks
reports it. Sizes: DATA is 1 + 1 + 4 + 2 + 1 + 128 = 137 bytes of the 143 a companion frame carries;
a STATUS answer is 4 + 3 + 10 + 128 = 145 of the 167 a response carries.

## 6. The receiver: order and checks

1. **MANIFEST**, two fragments (the manifest is a fixed 197 bytes). Refused (status 2) unless:
   `merkle_root` = mid; the target id and `hw_id` are this image's (from its `EndF`; skipped when
   either side is unknown); the codec is one this platform applies (ESP32: full, detools sequential,
   detools in-place, and from PCES v1.1.3 detools sequential with LZMA; nRF52: detools in-place only,
   and only with the OTA bootloader, section 11); a delta's `base_hash` is the running image's body
   hash; blocks of 128 to 1024 bytes. Then the store places the container (status 3 if it doesn't
   fit) and the header, manifest and trailer are written; every leaf slot is erased (= no block present).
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

## 7. The receiver: after a reboot

At start the store is searched for a staged container (`reopen`). One whose manifest still fits
this image is adopted in state leaves with its present blocks counted: the verified leaves were in
RAM, so the station sends LEAVES again (INFO shows leaves 0), then the missing blocks. A complete
container is checked against its root from the staged leaves and adopted as complete.

A MANIFEST for the staged firmware is accepted and changes nothing; one for another firmware answers
busy until ABORT. ABORT spoils the container's header so a reboot doesn't adopt it again, except a
complete container, which is already committed to flash: it comes back after a reboot.

ESP32: an install leaves its container in the slot, and `reopen` scans the slot from the top down;
staging a container erases old headers above its own (section A.1). The spare slot holds only the
image a rollback returns to: a new image's first boot (pending verify) drops any `.mota` still staged
there (`OtaStoreFlashEsp32::discard_staged`: the header sectors only, the image untouched). After a
rollback, the rolled-back update's `.mota` is dropped when its image is the one in the slot
(`staged_image_in_slot`); a transfer started since stays. One cost: a full-image `.mota` (codec 0)
received completely after a rollback and not installed before a reboot looks spent too (its payload
is the image in the slot) and is dropped.

## 8. The sender: the session

A session is a sequence of **windows**: a few requests sent back to back (spaced, section 9), the
last of which asks for an answer. One window at a time; the next is planned from the answer. The
repeater is the truth: whenever in doubt, ask INFO.

1. **INFO.** Stop if: the image is unreadable (`valid` 0) and the file is a delta; the target id
   differs (both known); a delta's `base_hash` is not the running body hash. Then by state:
   idle or manifest: MANIFEST next. Another `mid` staged: stop (the operator aborts it first).
   Failed: stop (abort, start again). Leaves (the repeater rebooted): LEAVES from 0. Complete: done.
   Receiving: STATUS.
2. **MANIFEST.** Both fragments in one window, each answered. Busy: INFO. Bad manifest: stop (wrong
   board, target or base, or a codec it can't apply: its answer carries no reason). A lost answer:
   the window again. State leaves after the last: LEAVES next.
3. **LEAVES.** A window of up to 8 requests of 32 leaves from the first not yet confirmed, the last
   one answered. Its `leaves` count confirms how far they arrived; short of the window: send the
   window again. State receiving (or complete): every leaf checked against the root, STATUS next.
   Bad leaves with state leaves: all of them again from 0; with state failed: stop.
4. **STATUS.** One request per 1024 blocks, each answered: the set of present blocks. A lost answer:
   ask again.
5. **DATA.** One block per window: its fragments not yet held, starting at fragment
   `block mod fragments` and wrapping (the repeater takes fragments in any order; rotating spreads
   any loss tied to the first transmission after a quiet spell), the last sent with bit 7. The
   answer gives the fragments held (resend only the missing ones next window) or written (the block
   is stored and checked against its leaf; go to the next missing block). If its `blocks present`
   differs from the sender's count: STATUS. State complete: done.
   **No answer to a DATA window:** don't send the whole block again. Send one fragment (the block's
   last) with bit 7: its answer says what the lost window delivered.
6. **Complete.** Every block staged and checked. The session ends; installing is a separate step
   (section 10).

Stop rules: three windows in a row without any answer: wait 30 minutes, then log in again over a
freshly chosen P (section 4) and continue with INFO. No answer at all for 24 hours: stop. Any
request that went out as a flood: stop at once.

A session survives the sender restarting and the repeater rebooting: keep the file and the session
id; INFO tells where it stands (a reboot loses the leaves in RAM: LEAVES again, then only the
missing blocks).

## 9. The sender: pacing

The repeater's neighbours share the channel. A sender transmits only as the session needs and slowly.

- **Spacing in a window:** a stock relay can't receive while it transmits, and forwards a direct
  packet after up to 5 × airtime × `direct.txdelay` (0.3). Space requests
  `min(relays + 1, 3) × (airtime + 5 × airtime × 0.3) × 2`. The factor 2 halved the fragments lost
  over one relay (15 % to 8 %, 2026-12-04/05) without lengthening the transfer.
- **Answer timeout:** `(relays + 1) × hop(request) + 0.3 s + (relays + 1) × hop(answer) + 3 s`, with
  hop(x) = airtime(x) × (1 + 5 × 0.3), counted from the moment the request leaves the radio. Take
  airtime(answer) for the **largest answer** (a full STATUS: 141 bytes before encryption), whatever was
  asked, as Commsol does. Over one relay at SF7 / 62.5 kHz that is 7.4 s; with each op's own answer size
  INFO would get 6.0 s, and an INFO answered after 4.3 s on air (2026-12-07, a first wadamesh run) used
  most of that margin: the radio time is at most 2.2 s, the rest is queueing and listen-before-talk at
  either end.
- **A late answer still counts.** Keep listening after a timeout. An answer that arrives later matches
  its request by the tag (the request's timestamp), and what it says is true when it arrives: use it
  (INFO, STATUS and a DATA answer's fragment mask describe the repeater's state, and the next window is
  planned from the newest one), rather than taking the timeout as a loss.
- **Airtime:** the LoRa time on air of the encrypted packet: the request plus its 4-byte timestamp
  rounded up to 16-byte blocks, plus about 16 bytes of header, hashes and MAC, plus the path
  (relays × hash width), at the radio's SF, bandwidth, coding rate and preamble.
- **Budget:** a fixed number of windows per hour, default **6** (Commsol: 1 to 60, divisors of 60).
  At SF7 / 62.5 kHz / preamble 32 a DATA window is about 4.5 s on air at each transmitter on the path.
- Hold other transmissions of the sender's own (polls, traces, adverts) from shortly before a window
  until its answer is in, so they don't collide with it.

Measured over one relay: a 13-block delta at 60 windows an hour took about 26 minutes; a 20-block
delta 55 to 62 minutes (2026-12-04/05).

## 10. Install

Not a request: the CLI command `ota install`, typed at the node or sent by the admin as a remote CLI
message. Installing is the operator's decision, never automatic: a sender shows the version being
installed and asks the operator to confirm it first.

### The repeater

`ota install` checks the staged container again (every block against its leaf), answers, and
reboots once the answer has gone out (at most 15 s later). An unsigned image installs; a signed one
only if its signer is in the allowlist, which is empty: the `ota key` commands are not ported yet.

- **ESP32:** #2864's apply runs on the complete container (signature and allowlist when signed,
  `image_hash`, delta decode into the inactive slot) and arms the slot. The install raises the CPU to
  240 MHz and restores the board's speed after (section A.2). The new image then boots **pending
  verify** (below).
- **nRF52:** one app slot, so the firmware cannot write the new image itself. `ota install` checks the
  `.mota` (`ota_apply_mota_nrf52`: merkle root, signature when signed, base hash against the running
  image's `EndF`), writes `APRV` into its approval field, and resets with `GPREGRET = 0x6A`. The OTA
  bootloader writes the image (section 11).

### Rollback (ESP32)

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
  decodes and the operator can reach it), or by `ota confirm` at the node. Console commands over a
  session from before the reboot don't confirm it: MeshCore keeps its clients across a reboot, so
  only a new login request counts;
- is rolled back (`esp_ota_mark_app_invalid_rollback_and_reboot`) if not confirmed within an hour
  (60 minutes, `OTA_VERIFY_MINUTES`; 30 before v1.1.3);
- runs with the loop watchdog on (`enableLoopWDT`, 5 s) until confirmed, so a hung loop resets, and
  any reset before confirmation boots the previous image.

A power cut in that hour rolls back a good image (the safe direction). The rolled-back update's `.mota`
is dropped at that boot (section 7), so the update is sent again; `ota install` alone answers "nothing
complete staged".
`ota status` and INFO say "pending verify, N min left" or "last update rolled back"; once confirmed,
`ota status` says how until the next reboot ("normal, confirmed by own advert relayed", "by admin
login" or "by ota confirm"). This applies to every new image, also one installed with `start ota`
over WiFi. An image flashed over USB (otadata erased) is not affected.

### The sender after `ota install`

- `OK - ...`: the repeater restarts into the installer.
- No answer: the repeater restarts right after it answers, so a lost answer usually means it
  installed. Wait a minute or two and send `ota install` again.
- `Err - nothing complete staged`: an earlier install ran. Send `ver` and compare with the session's
  version; `ota status` then says `boot normal` (or `last install failed`: the bootloader refused it
  before writing, and the old image still runs).
- **Confirm (ESP32).** Don't leave the login to the operator: about 90 s after the `OK`, log in
  as admin again over the session's route (a new login request, as in section 4, with reverse(P)
  sent after it). No answer (it may still be booting): try again every minute a few times, then every
  5 minutes, all within the hour; Commsol tries 13 times in all. Tell the operator when it worked, or
  that nothing logged in within the hour. The repeater may already have confirmed itself (own advert
  relayed): that is fine. For nRF52 the login does no harm.
- **Set the clock.** The install reboots the repeater, and a board without a battery-backed clock
  (the nRF52 boards so far) comes back at MeshCore's default date, 15/5/2024. Its adverts are then
  dated older than ones other nodes already heard from it, and they ignore them. Once it is back
  (right after the confirming login above), send the CLI command `time <seconds>` with the
  sender's own Unix time. `OK - clock set: ...` it is; `clock cannot go backwards` means it was
  already set later, which is as good. No answer: try again a minute later, a few times, then tell the
  operator to send `clock sync`.
- After the install, `ota image` shows the new body hash: the next delta is made from that image.

## 11. The nRF52 OTA bootloader

#2864's nRF52 path is used as it is: the received `.mota` is staged in the free flash below the file
system (`OtaStoreFlashNrf52`, bottom-aligned so it ends at 0xD4000). The bootloader
(vk496/Adafruit_nRF52_Bootloader_OTAFIX, branch `feature/ota-delta-apply`, with the patches in
`tools/bootloader/`) finds the highest `.mota` below 0xD4000, checks trailer, approval, codec and
base hash once more, applies the delta in place over the app and checks `image_hash` before it marks
the app valid.

- **The OTA bootloader is required.** It carries a `MOTABLDR` marker (apply ABI, codec mask, flags)
  that the firmware looks for at start-up. Without it, or when the SoftDevice's app start differs from
  the one the firmware was built for, the node accepts no codec at all: every manifest is refused
  before a block is sent. Stock Seeed / Adafruit bootloaders have no marker.
- **In-place deltas only** (codec 2, `detools` in-place, memory 0x98000, segment 4096). A full image
  cannot be applied, and would not fit beside the running one anyway. The apply needs the new image
  in [app start, app start + 0x98000) and the staged `.mota` above that and below 0xD4000: room for
  the `.mota` = 0xD4000 − (app start + 0x98000), 84 KB with the app at 0x27000 (SenseCAP, S140 7.3.0)
  and 88 KB at 0x26000 (S140 6.1.1). The bootloader takes the app start from the SoftDevice at run
  time.
- **No rollback.** Any check failing before the write (no approved `.mota`, wrong base, wrong codec)
  clears the approval and boots the old image; `ota status` and INFO then say "last install failed"
  (boot state 3, from the code the bootloader leaves in `GPREGRET2`). A failure during the write
  (detools error, wrong size, `image_hash` mismatch) leaves a broken app: the node then needs USB
  (UF2 / serial DFU) or Bluetooth DFU on site. `ota confirm` does nothing here.
- Board hooks: `ota_before_reboot()` runs right before the reboot into the bootloader (the MeshTower
  feeds its external watchdog there, so the apply starts with its whole interval).

### Resume after a reset during the install

The write takes about 45 s for a 470 KB image (each 4 KB segment of the old image is erased and
written once to move it up, then once more as the new image is written from the bottom). detools
keeps its progress (the "step") in RAM only, so without help a reset or power cut during the write
leaves no app (section A.4). The bootloader with `tools/bootloader/0001-ota-resume.patch` (version
`...-g21c8a9c-resume1`) resumes it:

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
- The marker's flags byte has 0x01 (resumes); the firmware's `ota status` then says
  `bl: ok, resumes`. Older bootloaders leave it 0 (`bl: ok`).
- `tools/bootloader/0002-resume-sim-double-cut.patch` fixes the host test only (an uncut second boot
  was counted as a resume).

## 12. Abort

`ABORT` (one answered request over P) drops the staged firmware; `ota abort` at the repeater's CLI
does the same. A complete container is already in flash and comes back after a reboot until
installed or aborted.

## 13. Versions

A release tag is `vX.Y.Z-pces_vA.B.C`: X.Y.Z is the MeshCore version it is built on and changes only
when MeshCore does; A.B.C is the version of the PCES additions. `FIRMWARE_VERSION` is set to the tag
at build (`ver` shows it). `pio_endf.py` packs it into the `EndF` and every `.mota` in a PCES layout,
`X 4 bits | Y 6 | Z 6 | A 4 | B 6 | C 6` (`motalib.pack_version`; INFO, `ota status` and `ota image`
show it as `1.18.0-pces_v1.1.0`). MeshCore's own layout, `MAJOR<<24 | MINOR<<16 | PATCH<<8 | pre`,
has 0 in its top 4 bits; a PCES version never does (X >= 1), so both read unambiguously. The first
release, v1.18.0-pces1, predates this and its images carry plain 1.18.0 (PCES v1.0.0). Tools that know
only MeshCore's layout (#2864's, `motatool`) show a PCES version wrongly. The version is for people;
what a delta is matched against is the body hash.

## 14. A sender must never

- Flood a `0x1E` request, a login for it, or its PATH.
- Send to a repeater the operator didn't choose, or without its admin password.
- Install without the operator's confirmation.
- Send faster than the budget, or retry a lost window at once: a lost window is answered by the
  next window's probe, at the next slot.
- Send a `.mota` that fails the checks in section 3, or a delta whose base isn't the running image.

## 15. Testing

- **A sender:** `test/pces/test_pcesota.cpp` runs the receiver (`PcesOta`) on the host (its first
  lines give the `g++` command): feed it the sender's requests (with the cipher's zero padding, lost
  and reordered fragments, a reboot in the middle) and check the staged container equals the `.mota`
  byte for byte. `tools/mota/make_delta.py` makes test files from any two builds of the same board.
  On air, start with a bench repeater over one relay, then a power cut during a transfer: the session
  must resume where it stopped.
- **The receiver:** `test/pces/test_pcesota.cpp` (a `.mota` pushed through the receiver as a station
  sends it, with padding, lost fragments, a corrupted block, bad leaves, a reboot mid-transfer and
  ABORT). `test/pces/test_pcesota_esp32store.cpp` runs the real ESP32 flash store over a simulated
  slot (NOR rules): a power cut after every block, with and without an earlier update's container
  left in the slot, delta and full. #2864's own tests for the ported core (format, merkle tree, EndF,
  allowlist, detools, nRF52 flash plan) are in `test/test_ota/` and run with `pio test -e native`; its
  transport tests were left out with the transport. `test/mocks/SHA256.h` is #2864's real SHA-256
  (the old mock wasn't one).
- **The bootloader:** in its `test/` (`make check`): `apply_sim` (the bootloader's own `ota_delta.c`
  applies a `.mota` to an image) and `resume_sim` (a power cut at every flash operation, whole and
  half done: a page write cut after half its words, an erase after half the page; then a boot;
  double cuts; DFU after a cut).
- **Tools:** `pytest tools/mota tools/release`.

Code: `src/helpers/ota/PcesOta.{h,cpp}` (the receiver, plain C++), `examples/simple_repeater/
MyMeshPcesOta.cpp` (request gate, CLI, rollback).

## Appendix A. Implementation and test record

### A.1 ESP32: Station G3 (first update over the mesh 2026-12-08)

Env `Station_G3_ESP32_repeater_pces_ota` (`variants/station_g3_esp32`, hardware id `Station_G3_ESP32`).
Up to v1.18.0-pces_v1.1.7 it kept the board's stock partition table (`default.csv`): two app slots of
0x140000 (1,310,720 bytes), SPIFFS at 0x290000. The image grew to 1,273,696 bytes (v1.1.7, 97 % of a
slot), leaving 36,864 bytes to stage a delta, and every delta of v1.1.6 and v1.1.7 was larger (62 to
80 KB). From v1.1.8 the build has its own table (`variants/station_g3_esp32/pces_ota_partitions.csv`):
app0 0x10000 and app1 0x400000, 0x280000 (2,621,440 bytes) each; nvs, otadata, SPIFFS (0x290000) and
coredump stay where `default.csv` has them. app0 grows into the old app1, and app1 moves above the old
table's end. The `-merged.bin` ends at about 0x147000, so flashing it at 0x0 without erase keeps the
identity and settings. An update over the mesh writes only an app slot, so a G3 keeps the table it
was flashed with: the build carries `PCES_OTA_SLOT=0x280000` as text (`-D PCES_OTA_SLOT`), `ota
status` shows `slots: A/B <KB>` and `old table (USB -merged.bin: 2560 KB)` when the spare slot is
smaller, and `make_delta` sizes a delta by the slot the *old* image was built for (the marker, else
the stock table). Room on the new table: about 1.3 MB beside a 1.27 MB image. Measured: v1.1.7 to a
v1.1.8 test build is 30,457 bytes (LZMA), which still fits the old table (32,768).

- (Stock table, up to v1.1.7.) The image is about 1,251,000 bytes with EndF (95.4 % of a slot with the display pages and the
  LZMA decoder). A delta `.mota` is staged sector-aligned at the top of the spare slot and decoded
  into its bottom (`OtaStoreFlashEsp32::layout`), so the room for a `.mota` is the slot less the new
  image, rounded up to a 4 KB sector: **about 56 KB**. `make_delta` checks the same rule and exits 2
  above it.
- The delta is detools **sequential**, made from the two `firmware.bin` files (the release zips'
  `-update.bin`): no apply workspace, the old image is read from the running slot. On ESP32 a code
  change moves addresses all through the image, so the patch is large before compression: for the
  display pages (v1.1.2 to v1.1.3) 175 KB with crle, 66 KB with heatshrink, **37 KB with LZMA**.
  Checked on the host: the firmware's reader and `detools.c` rebuilt v1.1.3 from v1.1.2 and the
  36,856-byte payload byte for byte; under AddressSanitizer, flipped bits, cut payloads, bad
  properties, a 1 MB dictionary and a wrong length were all refused without a fault. `--crle` forces
  crle.
- Between two builds differing only in version the delta is one block (331 to 1,044 bytes).
- A full image (codec 0) fits too (payload at the slot's bottom, header at its top) but is ~1,210
  blocks: not practical over LoRa.
- Before v1.1.6 an earlier update's header above the new container's start was found first after a
  reboot and refused (another base), so the transfer started again from block 0 (G3, 2026-12-08: power
  cut after 6 of 15 blocks). Staging a container now erases old headers above its own.
- Before the spare-slot fix (section 7), a `.mota` left from an earlier update showed in `ota status`
  as staged and a plain `ota install` tried it (the base and image hash checks kept it from installing
  anything wrong). On air 2026-12-09 (G3, over one relay): bench v1.1.8 -> v1.1.1 (31 blocks) booted
  pending with the v1.1.8 `.mota` in the spare slot; it was dropped (`ota status` idle, `ota install`
  "nothing complete staged"), and v1.1.1 confirmed itself. Then v1.1.1 -> v1.1.2 (1 block), installed
  and reset within 20 s: back on v1.1.1, "last update rolled back", the v1.1.2 `.mota` dropped, `ota
  install` refused.
- On air 2026-12-08: a G3 on v1.18.0-pces_v1.1.1 was sent the 1-block delta to v1.1.2 over one
  relay, installed it, booted pending verify (`ota image` showed the expected body hash) and was
  confirmed by an admin login. Power cut mid-transfer (2026-12-08): the first, on v1.1.3, restarted at
  block 0 (fixed in v1.1.6); on v1.1.6, v1.1.6 -> v1.1.7 (11 blocks, LZMA) was cut after 3 blocks,
  resumed with 3 kept, completed and installed. Rollback (2026-12-08): v1.1.7 not confirmed within
  the hour went back to v1.1.6 by itself, `ota status` "last update rolled back".

### A.2 ESP32: Heltec WiFi LoRa 32 V3 (first update over the mesh 2026-12-09)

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

### A.3 ESP32: Heltec V4

Env `heltec_v4_repeater_pces_ota` (hardware id `Heltec_V4`): the same ESP32 update code as the G3 and
V3. Its 16 MB flash (`default_16MB.csv`, the table the earlier V4 builds use) has two app slots of
6.4 MB (0x640000); the image is about 1,217,000 bytes, so about 5 MB is free to stage a `.mota`. On the
device (2026-12-18): v1.1.0 -> v1.1.1 over one relay, 43 blocks of 1 KB. The V4 rebooted after block 11; the
session resumed (leaves sent again, 12 of 43 kept) and finished. `ota install` decoded 1,219,960 bytes and
rebooted into slot B, `boot pending verify`, then `confirmed by admin login`; `ver` checked (`ota image` body
c5137d2c91075d2d, len 1,219,904). The cause of the reboot is not known. No rollback or power cut tested on it.

### A.4 nRF52 boards

- **SenseCAP Solar** (env `SenseCap_Solar_repeater_pces_ota`, hardware id `SenseCap_Solar`): S140
  7.3.0, so its app starts at 0x27000, not #2864's 0x26000; its env sets
  `-D MOTA_NRF52_APP_BASE_ADDR=0x27000`. Bootloader board `sensecap_solar_p1` (33.7 KB of its 39 KB
  region). Host checks (2026-12-04), two real SenseCAP builds each time, base v1.18.0-pces1: (1) to
  v1.18.1 (version string only): `.mota` 1.8 KB, 13 blocks; (2) to a build with `MESH_DEBUG` and packet
  logging: patch 47 KB, `.mota` 49 KB, 378 blocks. Each went through Commsol's planner into the real
  `PcesOta` (loss 0.2, garbled blocks, a reboot) and staged byte for byte; the bootloader's own
  `ota_delta.c` (its `test/apply_sim`, app start 0x27000) applied each and the result matched the new
  image. First update over the mesh (NH-AUBURN, 2026-12-04): v1.18.0-pces1 to v1.18.1-pces1, an
  in-place delta of 1814 bytes in 13 blocks, one relay (F7C3), 60 windows an hour, about 26 minutes
  from start to install; the bootloader wrote it and the node booted it (`ver`, `ota status`: boot
  normal). Run on air 2026-12-04/05: several updates over one relay, power cut mid-transfer.
- **Hashes in software on nRF52.** MeshCore builds nRF52 with `USE_CC310_HW_CRYPTO`, and
  `Utils::sha256` then runs on the CryptoCell, whose DMA reads RAM only. The OTA code hashes
  memory-mapped flash (the running image for its `EndF`, the staged `.mota` at install), so
  `Multihash.h` uses the software SHA-256 there. Found on the SenseCAP Solar (2026-12-04): `ota install`
  answered "cannot read running firmware (no EndF)" for an image whose `EndF` was intact, as a
  read-back of its flash showed.
- **MeshTower S1 V2** (env `Heltec_tower_v2_repeater_pces_ota`, hardware id `Heltec_tower_v2`): S140
  6.1.1 (app at 0x26000, the default). It ships with Heltec's T114 bootloader (Board-ID HT-n5262); the
  OTA bootloader's board `heltec_t114` builds for it unchanged. That board drives P0.21 high at every
  boot (the Tower's battery-divider enable) and P0.15 low in BLE DFU mode only (the Tower's PA enable).
  The Tower's external watchdog is fed right before the reboot into the bootloader
  (`ota_before_reboot()`). Run on air 2026-12-05/06: three updates over one relay, power cut
  mid-transfer.
- **RAK WisBlock RAK4631** (RAK4630 module; env `RAK_4631_repeater_pces_ota`, hardware id `RAK_4631`):
  S140 6.1.1, app at 0x26000, as #2864's own target. Bootloader board `wiscore_rak4631_board` (33.9 KB;
  UF2 drive `RAK4631`, Board-ID `WisBlock-RAK4631-Board`, Bluetooth DFU name `4631_DFU`); no board hooks
  needed (no external watchdog, no amplifier enable). The image is about 470,900 bytes, so the room to
  stage a `.mota` is about 88 KB. Host-checked with real builds through the bootloader's
  `test/apply_sim`: v1.1.1 -> v1.1.2 (version only, 2 blocks) and v1.1.2 -> a build with `MESH_DEBUG`
  and packet logging (55.6 KB, 54 blocks) both applied and matched the new image. On the device
  (2026-12-09) the first install over the mesh was cut mid-write: the new image was in place up to
  0x39000 (page 0x39000 erased), the old one moved up to 0x4B000, after 403 of 690 flash operations,
  and the app no longer started (no USB port, LED dark). `CURRENT.UF2` read from its UF2 drive matched,
  to the byte, the state the bootloader's own apply reaches in the host simulator after operation 403.
  This led to the resume (section 11). With the `-resume1` bootloader: v1.1.2 -> v1.1.3 over one relay,
  power cut about 20 s into the install, finished at the next power-on (`ota image` body
  37c87f044cf92084, `bl: ok, resumes`). `resume_sim` with real RAK4631 builds: v1.1.1 -> v1.1.2 (925
  operations, the log's included) and v1.1.2 -> a debug build (937): every install completed, or, cut
  before the app region was touched, left the old image and the approved `.mota` as they were. The tests
  run on the SenseCAP Solar and MeshTower (power cut mid-transfer, resume of the transfer, refused
  installs) cover the same firmware code and were not repeated.
- **Heltec T114** has two builds, with display (env `Heltec_t114_repeater_pces_ota`, hardware id
  `Heltec_t114`) and without (env `Heltec_t114_without_display_repeater_pces_ota`, hardware id
  `Heltec_t114_no_display`): separate targets, so a delta for one is never taken by the other. S140
  6.1.1, app at 0x26000. The OTA bootloader is board `heltec_t114`, the same file as the MeshTower's
  (Heltec's own T114 board definition; on the T114, P0.21 is the GPS power enable, high while in the
  bootloader, and P0.15 the display backlight, low in Bluetooth DFU mode). No board hooks. Images:
  425,340 bytes with display, 389,308 without. Host-checked with real builds: v1.1.1 -> v1.1.2 (2 blocks
  each) through `test/apply_sim` and `test/resume_sim` (every single cut, whole and half done, and
  double cuts), both passing. On the device (2026-12-10, with display, bootloader `-resume1`): v1.1.1 ->
  v1.1.2 over one relay, installed (`ota image` body c4714b3031e9823d, len 425,340); then v1.1.2 ->
  v1.1.3 with a power cut during the install, finished at the next power-on. The build without display
  differs only in the display code and was not run separately.
- **RAK3401** (with the RAK13302 1 W module; env `RAK_3401_repeater_pces_ota`, hardware id `RAK_3401`)
  uses the RAK4631's OTA bootloader, board `wiscore_rak4631_board`: the same SoftDevice (S140 6.1.1,
  app at 0x26000), USB ids and LED pins (P1.03, P1.04), and P0.08, the bootloader's DFU button, is
  Serial2 RX on both. Image 439,988 bytes. Host-checked with real builds: v1.1.1 -> v1.1.2 (2 blocks)
  through `test/apply_sim` and `test/resume_sim`, both passing. On the device (2026-12-16, bootloader `-resume1`):
  v1.1.0 -> v1.1.1 over one relay, 38 blocks of 1 KB in about 2 h 05 min, installed, `ver` checked
  (`ota image` body 5366692ccc9f382b, len 444,052). No power cut tested on it.
