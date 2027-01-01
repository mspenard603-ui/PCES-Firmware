# Packet Guard - Not Relaying Packets Damaged on the Air

## Overview

Now and then a packet arrives with a bit or two flipped in its last one or two bytes, and the radio's CRC
doesn't notice (MeshCore issue [#4040](https://github.com/meshcore-dev/MeshCore/issues/4040)). To every
repeater the damaged copy looks like a new packet, so the whole mesh floods it a second time. Nobody can
read it: it is pure wasted airtime. On one New Hampshire station's log, 8 % of the floods in a week were
such copies.

The packet guard has two checks. Each one is `off`, `count` (counts, drops nothing) or `on` (counts and drops):

1. **Tail guard** (`phycrcfix.tail`): a flood that matches one already seen in everything but its last two bytes
   is not relayed. Works for messages, channel chat, requests, path returns: anything encrypted.
2. **Channel check** (`phycrcfix.chan`): a channel message on Public, or on a hashtag channel you list, whose
   checksum fails but whose text still reads, is not relayed. It also catches damage inside the message,
   and it makes sure the tail guard never drops the good copy of such a message.

Both send nothing on air and never touch direct packets. Both are **off by default**.

The full specification, with the data behind it: [`packet-guard_protocol_spec.md`](packet-guard_protocol_spec.md).

On v1.1.9 the commands were `pces.tail` and `pces.chan`; those names still work on later versions.

## 1. Start By Counting

```
set phycrcfix.tail count
OK
set phycrcfix.chan count
OK
```

Leave it a day, then look:

```
get phycrcfix.tail
> count matched=412 dropped=0 from: F7C3 120, 2F2B 41, 33 17
get phycrcfix.chan
> count checked=1830 damaged=63 dropped=0 other=9 from: F7C3 20, 2F2B 9
```

| Field | Meaning |
|---|---|
| `matched` | floods that matched an earlier one in all but their last two bytes |
| `checked` | channel messages on a channel this repeater knows |
| `damaged` | of those, checksum wrong but text readable: damaged on the air |
| `other` | checksum wrong and text unreadable: another channel that happens to share the channel's 1-byte hash (left alone) |
| `dropped` | not relayed (only in mode `on`) |
| `from:` | the neighbors (by hash) the damaged copies came from, most first |

A neighbor far ahead of the others in `from:` is worth a look: it may be passing on damage from a weak link,
or its own radio may be the source (long wires to the radio module, a noisy supply, a modified antenna connector).

## 2. Turn It On

```
set phycrcfix.tail on
OK
set phycrcfix.chan on
OK
```

The settings are saved and survive a reboot. `set phycrcfix.tail off` and `set phycrcfix.chan off` turn them off again.
While either is `on`, the repeater's adverts carry bit `0x0040` in the PCES marker.

## 3. Choose the Channels

Public is always checked. Add the hashtag channels busy on your mesh, up to 7:

```
set phycrcfix.chan.tags test,nhmesh,ma-mesh
OK - Public + 3
get phycrcfix.chan.tags
> Public,test,nhmesh,ma-mesh
```

Names are letters, digits and `-`, with or without the `#`. `set phycrcfix.chan.tags none` goes back to Public only.
Only channels whose key everyone can work out from the name (hashtag channels) can be listed: a private channel's
key never leaves its members, and the repeater doesn't need it.

## 4. What It Can Cost

**Tail guard:** when the damaged copy reaches this repeater *before* the good one, the repeater relays the damaged
copy and then drops the good one. Stock firmware would relay both. Damage happens on one link, after the good copy
has gone on ahead, so this is rare: on the station above the good copy came first in 350 of 352 cases it could check.
For channel messages on the channels you list, the channel check removes even that: a damaged copy is dropped there,
and the good one passes.

**Channel check:** none for a good message, whose checksum is right. A message of another channel that shares the
1-byte hash would have to decrypt into readable text with the wrong key to be dropped: about one in 100,000.

## 5. CLI Commands

| Command | |
|---|---|
| `get phycrcfix.tail` | mode and counts |
| `set phycrcfix.tail off\|count\|on` | the tail guard (default off) |
| `phycrcfix.tail.clear` | forget the remembered packets and the counts |
| `get phycrcfix.chan` | mode and counts |
| `set phycrcfix.chan off\|count\|on` | the channel check (default off) |
| `get phycrcfix.chan.tags` | the channels checked |
| `set phycrcfix.chan.tags <names>\|none` | the hashtag channels to check besides Public |
| `phycrcfix.chan.clear` | forget the counts |

A guest login may run the three `get` commands; the others need admin. The counts are kept in memory only: a
reboot starts them again.
