# Sending a firmware update over the mesh (sender spec, draft v1)

How a station sends a `.mota` to a PCES repeater: what to send, in what order, how fast, and what
never to send. [`ota.md`](ota.md) specifies the repeater's side (request `0x1E`, its operations and
answers, the checks it makes); this document specifies the other end so that any node can be a
sender: a companion firmware, a phone app, a script on a station. It is written from the first
sender (Commsol, run on air 2026-12-04..06 against a SenseCAP Solar and a MeshTower S1 V2 over one
relay) and keeps its numbers where they were measured.

A sender needs: the `.mota` file, the repeater's public key and admin password, and a route to it.
Nothing else: no server, no Internet.

## 1. Pick the `.mota`

A delta is made for one exact image: its `base_hash` must equal the body hash of the image the
repeater runs.

- Ask the repeater (any admin CLI): `ota image` answers
  `<board> <version> target <target_id> body <body hash> len <body length>`. The same values come in the
  INFO answer (section 4), so a sender can check them itself before sending anything else.
- Each release zip holds `deltas/` with a `.mota` from every earlier release image of that board to
  the new one, and `deltas/README.txt` lists them by body hash. The release's `images.json` lists the
  same for programs: `boards[].deltas[]` with `from_body_hash`, `file`, `size`, `blocks`, `sha256`.
  A pair listed without a `file` is too big to stage on that board: USB only.
- Any other pair (a local build): `tools/mota/make_delta.py OLD.hex NEW.hex -o x.mota` (on Windows,
  `make_delta.exe` from the release page, same arguments). Exit status 2 means too big to stage.

Before anything goes on air, read and check the file (all integers little-endian):

```
"mOTA" | total u32 | manifest 197 | leaves (4 per block) | payload | "vk496"
manifest = format_ver u8 (2) | flags u8 (bit 0 full, bit 1 signed) | hash_algo u8 (0x12) | target_id u32
         | fw_version u32 | image_size u32 | payload_size u32 | block_size_log2 u8 | merkle_root 4
         | image_hash 32 | codec u8 | hw_id 32 | base_hash 8 | signer_pubkey 32 | signature 64 | approval 4
```

Refuse to send it unless: `total` is the file length and the sizes add up; `hash_algo` is sha2-256;
blocks are 128..1024 bytes and at most 65535; every leaf is sha2-256:4 of its block and the leaves
give `merkle_root` (pairs hashed level by level, an odd last node promoted unchanged); no leaf is
`FFFFFFFF` (the repeater reads that as "not present": rebuild the image); `approval` is `FFFFFFFF`;
`flags` bit 0 agrees with the codec (0 full, 1 detools sequential, 2 detools in-place, 3 detools
sequential with LZMA); a full image's payload hashes to `image_hash`; a signature, if present,
verifies (Ed25519 over the first 129 bytes). `merkle_root` is the session id, `mid`, in every request.

Codec 3 (ESP32, PCES v1.1.3 and later): the payload is a u32 LE patch size, then an LZMA-alone stream
(13-byte header) of a detools sequential patch. A sender doesn't decode the payload: it sends the
blocks as they are, as for any codec. `make_delta` uses codec 3 only when the image the delta is made
from can decode it (that image carries the text `pces-ota-codecs=0,1,2,3`), so a delta made from the
image the repeater runs (INFO's body hash = the manifest's `base_hash`) always suits it. A repeater
that can't apply a file's codec answers MANIFEST with bad manifest (step 2 below).

## 2. The route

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

## 3. Log in as admin

The repeater answers `0x1E` only to an admin client.

1. If the repeater already knows the sender (it has logged in before; the ACL survives a reboot),
   seed reverse(P) first (PATH packet along P), then log in direct along P (`PAYLOAD_TYPE_ANON_REQ`
   with the admin password): the answer comes back direct.
2. A first login: log in direct along P. The repeater has no route back yet, so its answer floods
   once (stock firmware). Then seed reverse(P) at once. Don't log in by flood: a flooded login resets
   the stored route back, and its answer and PATH flood too.
3. The answer must say admin; a guest login gets no OTA answers.

Commsol waits about 5 s after the login before the PATH (its daemon sends one of its own first).
On ESP32 an admin login also confirms a new image that is pending verify (section 7).

## 4. The requests

Inside a `PAYLOAD_TYPE_REQ` to the repeater, encrypted with the shared secret as any request:

```
[timestamp u32][0x1E][op u8][mid 4][op data]
```

The timestamp must be newer than the last one the repeater saw from this sender (replay check; it
advances even for requests it doesn't answer). The answer is a `PAYLOAD_TYPE_RESPONSE` whose first
4 bytes are that timestamp (the tag), then `[version = 1][status][state]` and the op's data. The
formats of every op and answer are in [`ota.md`](ota.md), "The request"; the parts a sender uses:

| op | sent | answer used |
|---|---|---|
| `INFO 0x00` | mid zeros | running image (`valid`, target, fw_version, body hash), boot state, staged session (mid, present, count, leaves, state) |
| `MANIFEST 0x01` | `frag, 2`, then 128 / 69 bytes of the manifest | status, state (leaves after the last) |
| `LEAVES 0x02` | `first u16`, `n u8` (bit 7 = answer wanted), n × 4 bytes | leaves received u16, state |
| `DATA 0x03` | `block u16`, `frag u8` (bit 7 = answer wanted), 128 bytes (the last fragment of the last block shorter) | block, fragments held (bit mask), written, blocks present |
| `STATUS 0x04` | `from u16` | present, count, drops, bitmap of up to 1024 blocks from `from` |
| `ABORT 0x05` | | status |

Status: 0 ok, 1 bad state, 2 bad manifest, 3 does not fit, 4 bad leaves, 5 I/O error, 6 busy,
7 bad request. State: 0 idle, 1 manifest, 2 leaves, 3 receiving, 4 complete, 5 failed.

## 5. The session

A session is a sequence of **windows**: a few requests sent back to back (spaced, section 6), the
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
6. **Complete.** Every block staged and checked. The session ends; installing is a separate step.

Stop rules: three windows in a row without any answer: wait 30 minutes, then log in again over a
freshly chosen P (section 3) and continue with INFO. No answer at all for 24 hours: stop. Any
request that went out as a flood: stop at once.

A session survives the sender restarting and the repeater rebooting: keep the file and the session
id; INFO tells where it stands (a reboot loses the leaves in RAM: LEAVES again, then only the
missing blocks).

## 6. Pacing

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

## 7. Install

Installing is the operator's decision, never automatic. After a complete session the sender sends
the CLI command `ota install` (a CLI message to the repeater, as any remote admin command). Show the
version being installed and ask the operator to confirm it first.

- `OK - ...`: the repeater checks every staged block again, answers, and restarts into the
  installer. nRF52: the OTA bootloader writes the image over the old one (no rollback) and boots it.
  ESP32: it boots the new image pending verify; an admin login over LoRa within an hour keeps it,
  otherwise it rolls back (see "Confirm" below: the sender does that login itself).
- No answer: the repeater restarts right after it answers, so a lost answer usually means it
  installed. Wait a minute or two and send `ota install` again.
- `Err - nothing complete staged`: an earlier install ran. Send `ver` and compare with the session's
  version; `ota status` then says `boot normal` (or `last install failed`: the bootloader refused it
  before writing, and the old image still runs).
- **Confirm (ESP32).** Don't leave the login to the operator: about 90 s after the `OK`, log in
  as admin again over the session's route (a new login request, as in section 3, with reverse(P)
  sent after it). The repeater still has the sender as a client from before the reboot, so CLI
  commands work without a login, but only a login request confirms. No answer (it may still be
  booting): try again every minute a few times, then every 5 minutes, all within the hour; Commsol
  tries 13 times in all. Tell the operator when it worked, or that nothing logged in within the hour.
  From PCES v1.1.8 the repeater also confirms itself when it hears its own flood advert relayed by
  a neighbour (it sends one 20 s after the boot, then every 15 minutes while pending), so the login
  may find it already confirmed: that is fine. `ota status` then says `boot normal, confirmed by
  ...` (`own advert relayed`, `admin login` or `ota confirm`). For nRF52 the login does no harm.
- **Set the clock.** The install reboots the repeater, and a board without a battery-backed clock
  (the nRF52 boards so far) comes back at MeshCore's default date, 15/5/2024. Its adverts are then
  dated older than ones other nodes already heard from it, and they ignore them. Once it is back
  (right after the confirming login above), send the CLI command `time <seconds>` with the
  sender's own Unix time. `OK - clock set: ...` it is; `clock cannot go backwards` means it was
  already set later, which is as good. No answer: try again a minute later, a few times, then tell the
  operator to send `clock sync`.
- After the install, `ota image` shows the new body hash: the next delta is made from that image.

## 8. Abort

`ABORT` (one answered request over P) drops the staged firmware; `ota abort` at the repeater's CLI
does the same. A complete container is already in flash and comes back after a reboot until
installed or aborted.

## 9. Never

- Flood a `0x1E` request, a login for it, or its PATH.
- Send to a repeater the operator didn't choose, or without its admin password.
- Install without the operator's confirmation.
- Send faster than the budget, or retry a lost window at once: a lost window is answered by the
  next window's probe, at the next slot.
- Send a `.mota` that fails the checks in section 1, or a delta whose base isn't the running image.

## 10. Testing a sender

`test/pces/test_pcesota.cpp` runs the receiver (`PcesOta`) on the host (its first lines give the
`g++` command): feed it the sender's requests (with the cipher's zero padding, lost and reordered fragments, a reboot in the
middle) and check the staged container equals the `.mota` byte for byte. `tools/mota/make_delta.py`
makes test files from any two builds of the same board. On air, start with a bench repeater over one
relay, then a power cut during a transfer: the session must resume where it stopped.
