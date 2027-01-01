# Packet guard: repeaters that stop relaying floods damaged on the air

Status: built 2026-12-31 in PCES-Firmware (`src/helpers/PacketGuard.{h,cpp}`, the seen-table
`examples/simple_repeater/PcesMeshTables.h`, hooks in `examples/simple_repeater/MyMesh.cpp`, host test
`test/pces/test_packetguard.cpp`), not yet on a device or in a release. Both checks were replayed on a
week of recorded traffic (below). Off by default. Nothing in it depends on PCES, so it could go to
MeshCore upstream unchanged.

For operators: [`packet-guard_using.md`](packet-guard_using.md).

## The problem

MeshCore issue [#4040](https://github.com/meshcore-dev/MeshCore/issues/4040): a packet whose last one or two
payload bytes have one or two flipped bits can still pass the LoRa payload CRC, because the receiver XORs
those two bytes into the CRC. Bench tests on SX1262 (Austin, TX, in the issue) reproduce it with a short burst
or a colliding LoRa signal near the end of the frame, at CR 4/5 and CR 4/8.

The damaged copy has a new packet hash (the hash covers the whole payload), so the stock seen-table doesn't
know it. Every repeater that already relayed the original relays the damaged copy too, as a new flood.
Recipients reject it (its MAC or signature fails), so no wrong data is delivered; the cost is airtime.

What one station (tank, Manchester NH, 910.525 MHz, 62.5 kHz, SF7) recorded in the week to 2026-12-31:

- **Volume:** 3,943 of 47,962 distinct floods (8.2 %) were damaged copies of an earlier flood: same type and
  length, identical except the last one or two payload bytes, within 10 minutes. Without the busiest single
  source (a flood REQ every few minutes, 16 % of whose requests came back damaged) 7.7 %.
- **Where the bits flip:** the last byte only 2,992, the second-to-last only 461, both 490. The masks are one
  bit or two adjacent bits per nibble, often repeated in both nibbles (`80`, `08`, `30`, `C0`, `60`, `06`,
  `88`...): the LoRa interleaver's pattern for one or two bad symbols.
- **What they were:** group text 1,644, requests 1,218, direct messages 407, path returns 331, responses 166,
  anonymous requests 159, group data 17.
- **How they travel:** heard a median 6.5 s after the original, with a shortest path of 16.6 hops on
  average against 7.6 for the original, and a repeated hop (a loop) in 74 % of them against 8 %.
- **They fail the MAC:** of the 1,644 group texts, the station decrypted 350 originals on channels it
  knows (Public, hashtag channels) and 2 of their damaged copies.
- **No single culprit:** counting the first hop past the point where a damaged copy's path leaves its
  original's, no repeater accounts for more than about 5 %.

## Check 1: the tail guard (`phycrcfix.tail`)

A second seen-table, kept beside the stock one (`PcesMeshTables`, a `SimpleMeshTables`). Its key is the first 8
bytes of SHA-256 over

```
payload type (1 byte) | payload length (1 byte) | payload[0 .. length - 2)
```

that is, everything but the last two payload bytes: the two the CRC can miss.

- `markSeen` stores the key next to the stock hash (also for this repeater's own floods).
- `wasSeen`: when the stock check misses, a flood whose key is stored is a damaged copy of one already seen
  (or the original, when the damaged copy came first). Mode `count` counts it; mode `on` also reports it as seen,
  so it is neither relayed nor handled here, as for any duplicate.
- **Keyed packets:** floods only (a damaged direct packet costs one route, not a flood), of the encrypted types
  REQ, RESPONSE, TXT_MSG, GRP_TXT, GRP_DATA, ANON_REQ and PATH, with 16 payload bytes or more. Two different
  packets of these types agree in all but two bytes only if their ciphertext collides. Not keyed: ACK (4 bytes),
  adverts (signed; the firmware already drops one whose signature fails), TRACE (its path is hashed too),
  multipart, control and raw packets.
- The table has 160 entries, as many as the stock one (`MAX_PACKET_HASHES`), so a key lasts as long as a stock hash.
  1,280 bytes of RAM.
- Counts: matches, dropped, and the last hops that brought the most damaged copies (8 kept), in
  `get phycrcfix.tail`. In RAM only.

**The one cost.** When the damaged copy reaches a repeater before the intact one, the repeater relays the damaged
copy and then drops the intact one, where stock firmware relays both. Damage happens on one link, after the
original has gone ahead, so this is rare: at tank the intact copy came first in 350 of the 352 pairs it could tell
apart. The channel check (below) removes the case for the channels it knows.

## Check 2: the channel check (`phycrcfix.chan`)

For group texts on channels whose key the repeater knows: Public (its key is well known), and up to 7 hashtag
channels set with `phycrcfix.chan.tags` (key: the first 16 bytes of SHA-256 of `#name`). A channel's hash byte is the
first byte of SHA-256 of its key.

A group text is `channel hash (1) | MAC (2) | AES-128-ECB ciphertext`; the MAC is the first 2 bytes of
HMAC-SHA256 over the ciphertext, keyed with the 16-byte secret zero-padded to 32. The plaintext is
`timestamp (4, LE) | flags (1) | "sender: text"`, zero-padded to whole blocks.

For a flood group text of two blocks or more whose hash byte is one of the known channels':

1. **MAC right** for one of them: good, relayed as usual.
2. **MAC wrong** for all of them: the blocks before the last are decrypted with each one's key. ECB decrypts each
   block on its own, so damage in the last block leaves the others readable. If they read as a message (below) the
   packet is **damaged**: mode `count` counts it, mode `on` doesn't relay it. Its tail key is forgotten, so the intact
   copy, when it comes, isn't dropped as its twin.
3. **Otherwise** it belongs to another channel that shares the hash byte (one channel in 256 does): **other**,
   relayed as usual.

"Reads as a message" (`ChannelGuard::readable`):

- the timestamp is between 2020-09 and 2049, and, when this repeater's clock is set (2026 or later; after a reboot
  without a clock source it shows MeshCore's default date in 2024), within a year of it;
- the flags byte's text type (upper 6 bits) is 0, plain text;
- the text starts with a non-zero byte, has no control characters (below 0x20, and 0x7F; UTF-8 bytes pass), and
  after a zero only zeros follow.

Noise passes this about once in 100,000 two-block packets (host test: 2 of 200,000 with the clock set). A
packet of another channel is therefore almost never taken for a damaged one, and an intact packet never is:
its MAC is right.

The check runs in `allowPacketForward`, before the standby, bridge guard and airtime reserve, so a damaged copy
doesn't use the reserve's budget. Cost: one HMAC-SHA256 per known channel with the hash byte, and one AES
decryption of all but the last block when the MAC fails.

Counts: checked, damaged, dropped, other, and the last hops of the damaged ones, in `get phycrcfix.chan`. In RAM only.

## Replay on recorded traffic

The channel check's rule, run in Python on the 20,908 distinct flood group texts tank heard in the week, with Public
and the hashtag channels #test, #nhmesh, #ma-mesh, #mesh, #ping and #bot:

| Verdict | Floods |
|---|---|
| good (MAC right) | 6,234 |
| damaged | 378 |
| other channel, same hash | 94 |
| channel not known, or one block | 14,108 |

Of the 378 damaged: 305 are tail twins of a flood heard before. 13 differ from an intact copy also heard: 6 in the
last two bytes, 7 by 1 to 5 bytes inside the body (damage the tail guard can't see). The other 60 had no intact
copy in the station's log, and decrypt to the channel's real traffic with a damaged last block. Two tail twins
had the right MAC: the station heard the damaged copy first. None of the 6,234 good floods was called damaged.

## Settings

| Command | |
|---|---|
| `get phycrcfix.tail` | `> on matched=N dropped=N from: F7C3 12, 2F2B 5` |
| `set phycrcfix.tail off\|count\|on` | default off |
| `phycrcfix.tail.clear` | forget the keys and counts |
| `get phycrcfix.chan` | `> on checked=N damaged=N dropped=N other=N from: ...` |
| `set phycrcfix.chan off\|count\|on` | default off |
| `get phycrcfix.chan.tags` | `> Public,test,nhmesh` |
| `set phycrcfix.chan.tags <names>\|none` | up to 7 hashtag channels, comma-separated, letters, digits and '-' |
| `phycrcfix.chan.clear` | forget the counts |

In v1.1.9 the commands were named `pces.tail` and `pces.chan…`; a repeater still accepts those names. The three `get` commands are open to a guest login. The modes are saved in `/pces_ls` (bytes 58 and 59: 0 off,
1 count, 2 on; a shorter file reads as off), the hashtag list in `/pces_ch`.

Advert marker: bit `0x0040` of the PCES feature (`0xC5xx`) is set while either check is `on`.

## Not done

- **A hop-by-hop integrity check** (a CRC-32 every relay verifies, as the issue suggests) would stop the damage
  everywhere, also in the body. It changes the packet format for every node, so it is for MeshCore, not PCES.
- **Per-neighbor counts in link stats** (request 0x1C), like the echo counts: `get phycrcfix.tail` and `get phycrcfix.chan`
  already list the last hops that bring the most damaged copies.
- The tail keys aren't saved across a reboot (the stock hashes are, on ESP32).
