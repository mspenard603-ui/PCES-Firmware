# PCES protocol specification

Every packet PCES defines or uses, byte by byte. What PCES is and how it computes paths:
[PCES_about.md](PCES_about.md).

Status 2026-12-25. Master copy: the Commsol repository. A copy is kept in the PCES-Firmware
repository and synced by hand.

## 1. Conventions

- **Byte order:** little-endian throughout.
- **SNR:** dB × 4 as a signed byte (int8), so the range is −31.75 to +31.75 dB in 0.25 dB steps.
  `−128` (`0x80`) means "none".
- **Node names:** a public key prefix of 1 to 8 bytes. In a route, each hop is a path hash of the
  mesh's hash width (1 to 4 bytes).
- **Path-length byte** (MeshCore's encoding, used in reply paths): bits 0–5 are the hop count, bits
  6–7 are the hash width − 1. A zero-hop path with 2-byte hashes is therefore `0x40`, not `0x00`.
- **Request types** marked *provisional* are PCES's own choice, used until MeshCore allocates one.
- **Versions:** each format starts with a version byte. A receiver answers or ignores a version it
  doesn't know; it never guesses.

## 2. Overview

| Packet | MeshCore carrier | Sent by → to | Access | Section |
|---|---|---|---|---|
| Advert marker | `ADVERT`, feature 1 field | any PCES node, flooded or zero-hop | public | 3 |
| PCES request `0xC5` | `REQ` / `RESPONSE` (binary request) | client → PCES server | logged-in client (a blank login will do) | 4 |
| Link-data exchange (`0xC5` ops 4, 5) | `REQ` / `RESPONSE` (binary request) | PCES server → PCES server | logged-in client (a blank login will do) | 4.6 |
| Way back (PATH) | stock `PATH` packet | client → far end | the far end's own rules | 5 |
| Link stats `0x1C` *provisional* | `ANON_REQ` / `RESPONSE` | anyone → PCES firmware repeater | none, direct only | 6 |
| Channel load `0x1D` *provisional* | `ANON_REQ` / `RESPONSE` | anyone → PCES firmware repeater | none, direct only | 7 |
| Firmware update `0x1E` *provisional, draft* | `REQ` / `RESPONSE` | PCES station → one repeater | admin login | 8 |

## 3. Advert marker

A PCES node puts a 16-bit code in the **feature 1** field of its ordinary adverts.

**Where it sits.** In the advert's app-data, the flags byte has `0x20` (`ADV_HAS_FEATURE1`) set, and
the 2-byte value follows the location (when there is one) and comes before the name. Flag `0x40`
would announce feature 2 the same way; PCES doesn't use it.

```
app-data: [flags u8: bits 0-3 node type][lat i32, lon i32 if flags & 0x10]
          [feature1 u16 if flags & 0x20][feature2 u16 if flags & 0x40][name, the rest, if flags & 0x80]
```

App-data is 32 bytes at most, so the field takes 2 bytes from the name. MeshCore reserves the
field and gives it no meaning: firmware parses and skips it (`AdvertDataParser`), and repeaters
forward an advert on its signature and hop rules only.

**The code.** The high byte is `0xC5`, the PCES family. The low byte holds capability bits:

| Bit | Meaning | Answers |
|---|---|---|
| `(f & 0xFF00) == 0xC500` | a PCES node | |
| `0x0001` | a Commsol room server with slash commands | `/help` and the other commands |
| `0x0002` | a PCES server | request `0xC5` (section 4) |
| `0x0004` | PCES firmware: link stats on | request `0x1C` (section 6) |
| `0x0008` | PCES firmware: channel load on | request `0x1D` (section 7) |
| `0x0010` | PCES firmware: firmware update on | request `0x1E` (section 8) |
| `0x0020` | a PCES server offering the link-data exchange | request `0xC5`, ops `0x04`–`0x05` (section 4.6) |
| `0x0040` | PCES firmware: packet guard dropping damaged floods (`phycrcfix.tail` or `phycrcfix.chan` on) | the guard's `get` commands, guest CLI |
| `0x0080` | PCES firmware: flood pruning on and its list in force (`prune`, v1.1.10, a test) | `get prune`, `get prune.from`, guest CLI |

| Value | Typical sender |
|---|---|
| `0xC502` | a PCES station's repeater identity |
| `0xC522` | a PCES station's repeater identity with the exchange on |
| `0xC503` | a room hosted by a PCES station, with slash commands |
| `0xC504` / `0xC508` / `0xC50C` | a PCES firmware repeater: link stats, load, or both |

A node sets a bit only while it can answer the matching request. A client treats the marker as a
hint about where to ask, never as proof: any node can put `0xC5xx` in its own adverts. A node
without the marker may still answer, and one that can't simply never replies, so time out as for
any request.

## 4. PCES request `0xC5` (PCES server)

### 4.1 Transport and access

- **Carrier:** a MeshCore binary request. From a companion app: `CMD_SEND_BINARY_REQ` (50) with the
  server's public key, request type `0xC5`, then the request data below. The answer arrives as
  `PUSH_CODE_BINARY_RESPONSE` (`0x8C`).
- **Server:** the PCES station's repeater identity, or a room server it hosts.
- **Access:** only clients in the server's access list are answered, so **log in first**. The
  station's repeater identity accepts a **blank-password login** as a PCES-only guest, so no password
  needs to be shared. Such a guest gets PCES answers and nothing else, and gives way when the client
  list is full. Rooms follow their own login rules.
- **Rate:** at most 5 requests a minute per client. A request over the limit gets **no answer**.
  Nothing is answered while the station can't transmit, and a request is held at most 60 s.

### 4.2 Request data

```
[0xC5][version = 1][op] + op data
```

| op | Name | op data |
|---|---|---|
| `0x00` | INFO | none |
| `0x01` | PATH | `[width u8][lenA u8][A: lenA bytes][lenB u8][B: lenB bytes]` |
| `0x02` | LINK | `[lenA u8][A][lenB u8][B]` |
| `0x03` | PATH BOTH WAYS | as PATH |
| `0x04` | EXCHANGE INFO | `[exchange version u8]` (section 4.6) |
| `0x05` | SAMPLES SINCE | `[exchange version u8][since seq u32][max records u8]` (section 4.6) |

- `A`, `B`: public key prefixes, 0 to 8 bytes. **Length 0 means the answering station.**
- `width` (PATH ops only): 1 to 4 bytes per hop in the answer. Use the mesh's path hash width, so
  the answer is a route as-is.
- Padding may follow (MeshCore encrypts in 16-byte blocks); the format is self-delimiting.

### 4.3 Response

After the 4-byte tag MeshCore puts in front of every response:

```
[version = 1][op][status u8] + data, only when status is 0
```

| Status | Meaning |
|---|---|
| 0 | ok |
| 1 | no path (LINK: the link isn't measured) |
| 2 / 3 | A / B unknown: no measured link involves it, or it is the station while not relaying |
| 4 / 5 | A / B ambiguous: more nodes match the prefix than can be tried |
| 6 | bad request (malformed) |
| 7 | rate limited (reserved; today an over-limit request gets no answer) |
| 8 | no link data yet |
| 9 | unsupported version or op (also: the exchange is off on this server) |
| 10 | exchange: not an approved peer (retired 2026-12-15; read it from older servers, never send it) |
| 11 | exchange: unsupported exchange version |
| 12 | exchange: busy, the export budget is spent |

**INFO (op 0):**

```
[window h u16][links u16][newest measurement age min u16][decode limit int8 x4][SF u8]      8 bytes
```

`window`: how many hours of data the server searches (168). `age`: `0xFFFF` when there is none.

**PATH (op 1) and PATH BOTH WAYS (op 3):**

```
[metric u8][weakest-leg SNR int8 x4][flags u8][count u8][count × width bytes]      4 + count × width
```

- `metric`: the path's metric, 0 to 100, which is its weakest leg's. `weakest-leg SNR`: that leg's
  average SNR.
- The hops: the relays in order from A to B, with A and B included when they are relays.
- `flags`:

  | Bit | Meaning |
  |---|---|
  | 0 (`0x01`) | the path starts at the answering station (it is not in the hop list) |
  | 1 (`0x02`) | the path ends at the answering station (it is not in the hop list) |
  | 2 (`0x04`) | a leg is **stale**; sent only when no path over fresh links exists |
  | 3–7 | reserved, 0 |

- PATH BOTH WAYS uses only links measured in both directions, and scores each leg by its weaker
  direction. A server from before op 3 answers status 9.

**LINK (op 2):**

```
[A->B metric u8][B->A metric u8][A->B SNR int8 x4][B->A SNR int8 x4]
[A->B samples u16][B->A samples u16][age min u16]                                    10 bytes
```

`A->B` is how well B hears A. A direction never measured has metric 255, SNR −128 and 0 samples.
`age`: minutes since the newer direction was last measured.

### 4.4 Rules for the ends

- **Short prefixes:** for the PATH ops, every node matching A and every node matching B is tried
  (up to 8 each), and the Best Path wins. More matches than 8 give status 4 / 5. LINK names one
  pair, so for LINK more than one match is "ambiguous".
- **1-byte fallback:** a node with no measured links may still be measured under its 1-byte hash,
  placed on another node with that byte. A PATH op then falls back to that byte, and the answer
  carries the hash the client gave. This doesn't apply to a node the station knows (heard
  advertising, or a contact) but has no links for: that end is "unknown".
- **The station's own identities** are no hop while it isn't relaying (repeater mode monitor or
  no_tx). A request naming one as an end is answered "unknown" (2 / 3); ask from the next first hop
  instead.
- **Hash width:** a path is offered only if every hop is known to at least `width` bytes.

### 4.5 Worked example

Best Path from repeater `3A7D…` to the answering station, 2-byte hops:

```
request data   C5 01 01 02 02 3A 7D 00
               type C5, version 1, PATH, width 2, A = 3A 7D (2 bytes), B = the station (0 bytes)
response       <tag 4 bytes> 01 01 00 50 1D 02 02 3A 7D B4 1E
               version 1, PATH, ok; metric 0x50 = 80; weakest SNR 0x1D = 29 / 4 = +7.25 dB;
               flags 0x02 (ends at the answering station); 2 hops: 3A7D, B41E
```

A packet from `3A7D`'s side reaches the station as `3A7D → B41E →` the station.

### 4.6 Link-data exchange (ops 4 and 5)

PCES servers copy each other's link **measurements** (not scores), and each scores what it copies
by its own rules. B is the server answering, A the one copying. Design and reasons:
`docs/pces-exchange.md` in the Commsol repository.

**Access.** As for every `0xC5` request (4.1): A logs in to B's repeater identity, a blank password
will do, and asks. The export is **public**: any PCES client may copy B's records. Approval is
A's side only: A copies from, and counts the records of, the servers its admin approved, and
needn't be approved by them. A server offers the exchange while marker bit `0x0020` is set
(section 3). With the exchange off, ops 4 and 5 are answered status 9, as by a server without it.

**Exchange version.** Every exchange request carries its own version byte after the op, and every
answer repeats it (version 1 below). A server that doesn't speak the version asked for answers
status 11 with one data byte, the highest version it speaks; ask again in that version, or stop.

```
request    [0xC5][version = 1][op][exchange version = 1] + op data
response   [version = 1][op][status][exchange version = 1] + data
```

Status 6 (bad request) and 9 (exchange off or unknown) answers are 3 bytes, without the exchange
version byte. Answers are padded to the 16-byte cipher block: read them as self-delimiting.

| Status | Data after the 4-byte head |
|---|---|
| 0 | the op's data, below |
| 11 | `[highest exchange version spoken u8]` |
| 12 | `[seconds u16]` until B answers again; ask then (not a failure) |

**EXCHANGE INFO (op 4) answer:**

```
[epoch u16][newest seq u32][oldest seq u32][window h u16][records held u32][flags u8]      17 bytes
```

- `epoch`: changes whenever B's sequence numbers start again (new database, reset). A seeing a new
  epoch drops everything it copied from B and starts again from the beginning.
- `newest seq`, `oldest seq`: the records B can still send. `window`: hours kept (168).
- `flags` bit 0: B is **not relaying** (mode monitor or no_tx). B's own links still come, but A
  uses B only as a path's end, never as a hop through it.

**SAMPLES SINCE (op 5):** request `since` = the last `next seq` received, `0` for the beginning;
`max records` 1 to 7. Answer:

```
[epoch u16][base time u32][next seq u32][flags u8][count u8] + count × record (20 bytes)  12 + 20 × count
```

- `base time`: Unix seconds; each reading's time is given in minutes before it.
- `next seq`: the `since` for the next request.
- `flags`: bit 0 more records follow (ask again); bit 1 a **gap**: records after `since` were gone
  before A got them (never set for `since` = 0); bit 2 B is not relaying.
- 7 records is the most a MeshCore response carries: 4 (tag) + 4 + 12 + 7 × 20 = 160 bytes.

**Records.** Nodes are 4-byte public key prefixes. B names itself by its repeater key. `from` is the
node that sent, `to` the node that heard it. Records are told apart by their first byte, the kind.

Reading record, kinds 0 to 3:

```
[kind u8][k u8][tag u32][from 4][to 4][SNR int8 x4][age min u16][odds u8][route u16]       20 bytes
```

| Kind | Reading | `tag` | `route` |
|---|---|---|---|
| 0 | a hop of another node's TRACE that B overheard | the TRACE's tag | hash |
| 1 | B receiving a copy of another node's TRACE (`to` = B) | the TRACE's tag | hash |
| 2 | B's averaged receptions of a neighbor; sent again when the value changes | 0 | 0 |
| 3 | one row of a neighbor table B fetched | 0 | 0 |

- `k`: readings the record stands for (1 to 255).
- `odds`: B's confidence, 0 to 255 for 0 to 1, that short hop hashes were placed on the nodes named;
  255 when there was nothing to place.
- `route`: the first 2 bytes (little-endian) of SHA-256 over the trace route's hop hashes, upper-case
  hex joined by single spaces. A applies its once-per-hour-per-route cap with it.

Day record, kind 4: B's **own** traces, one direction, one closed UTC day, merged:

```
[kind = 4][day u16][from 4][to 4][k u16][mean SNR int8 x4][spread u8 x4][first u16][last u16][odds u8]   20 bytes
```

- `day`: UTC days since 1970-01-01. Sent once the day has ended.
- `k`: readings merged. `spread`: their standard deviation in dB × 4 (255 = 63.75 dB or more).
- `first`, `last`: minute of the day (0 to 1439) of the oldest and the newest reading.
- `odds`: the lowest of the merged readings'.

**What B sends:** only its own measurements: never records copied from a peer, never data from an
Internet observer. Only readings B counts itself (not from before it cleared a node's data or purged
a link). The last 7 days, each record once, numbered in the order it entered.

**Rules for A:**

- **Duplicates:** a reading with a TRACE tag counts once per tag + direction, whoever sent it (A
  itself, or several peers). A keeps the tag of every TRACE it sends: B overhears A's own traces and
  sends them back as kind 0 / 1, and A skips them. A day record replaces an earlier one for the same
  peer, direction and day. On a direction and day a peer's day record covers, A leaves out its own
  overheard copies of that direction (they are the peer's traces, already in its record).
- **Weight:** A counts a peer's readings under their own source, times a trust factor its admin
  sets per peer, and never lets them alone mark a link as established by others' traffic.
- **Air:** requests go **direct** on a stored route, never flooded. A round (login, INFO, SAMPLES
  SINCE until no more) every few hours per peer, a few requests an hour in all (Commsol: 6). On no
  answer, back off (Commsol: 10 min, doubling to 6 h).
- **B's budget:** B answers at most so many record-carrying requests an hour from all clients
  together (Commsol: 30) and answers status 12 beyond it.

**Worked example.** A asks for records from the beginning; B holds one record:

```
request    C5 01 05 01 00 00 00 00 07
           type C5, version 1, SAMPLES SINCE, exchange version 1, since 0, max 7 records
response   <tag 4 bytes> 01 05 00 01 E5 FE 60 AC 23 6B 01 00 00 00 00 01
           01 01 4D 3C 2B 1A F7 C3 E1 10 C7 F6 83 C6 2F 05 00 E6 0A 88
           version 1, SAMPLES SINCE, ok, exchange version 1; epoch 0xFEE5; base time 0x6B23AC60;
           next seq 1; flags 0 (no more); 1 record:
           kind 1 (B received a TRACE copy), k 1, tag 0x1A2B3C4D, from F7C3E110, to C7F683C6 (B),
           SNR 0x2F = 47 / 4 = +11.75 dB, age 5 min, odds 0xE6 = 230 (0.90), route hash 0x880A
```

Busy: `01 05 0C 01 F2 02` (status 12, ask again in 0x02F2 = 754 s). Exchange off: `01 04 09`.

## 5. Way back (stock PATH packet)

Not a new packet: a client that installs a PATH BOTH WAYS route can teach the far end its reverse.
It sends one stock MeshCore `PATH` packet (`createPathReturn`, the packet firmware sends to teach a
return path) carrying the reversed route, **direct** along the route just installed. Stock firmware
stores it as its route to the sender (`onPeerPathRecv`). A repeater or room stores it only for a
client in its access list (log in first); a companion stores it only for one of its contacts.

Only a PATH BOTH WAYS answer may be reversed this way; a PATH answer is scored in one direction.

## 6. Link stats `0x1C` (PCES firmware) *provisional*

A PCES firmware repeater measures how well it hears each neighboring repeater, from packets it
receives anyway, and answers an anonymous request with the table.

### 6.1 Request

`ANON_REQ`, plaintext after MeshCore's 4-byte timestamp:

```
[0x1C][reply_path_len u8][reply_path…][version = 1][offset u8][count u8][prefix_len u8]
```

- The type must stay below `0x20`: firmware reads anything from `0x20` up as a login password.
- `reply_path_len` / `reply_path`: as in the stock anonymous requests (the path-length byte of
  section 1). The answer goes back on it, direct.
- `offset`, `count`: the entries wanted, sorted by weight W (aged to now), highest first.
- `prefix_len`: key bytes per entry, 1 to 4.
- Answered only when it arrives **direct**, link stats are on, and the stock `anon_limiter` allows
  it (4 per 3 minutes, shared with the other anonymous requests). A flood request gets no answer.

### 6.2 Answer

`RESPONSE`, direct on the reply path:

```
[tag u32][clock u32][version = 1][flags u8][noise floor int8 dBm][half-life h u8]
[uptime h u16][entries total u8][offset u8][count u8]                                17 bytes
+ count × [key prefix_len bytes][kind u8][W×4 u16][mean×4 int8][sd×4 u8][rssi int8 dBm]
          [age min u16][n u16]                                                       prefix_len + 10 bytes
+ count × [echoes u16], only with flags bit 2                                        2 bytes
```

- `tag`: the request's timestamp. `clock`: the repeater's RTC time.
- `flags`: bit 0, link stats on (always 1 in an answer); bit 1, the table has been full; bit 2,
  each entry's echo count follows the entries, in the same order.
- `echoes`: of the entry's `n`, the flood copies whose path names this repeater just before the
  neighbor: the neighbor relayed this repeater's own copy back to it. Saturating. With 1-byte
  hashes, another node with this repeater's hash is counted as it. A requester that doesn't know
  bit 2 reads the entries as before and ignores the bytes after them.
- `kind`: bits 0–1, hash width − 1 (unresolved key); bit 2, resolved to a key prefix; bit 3, from
  adverts only so far.
- `W`: sample weight aged to the moment of the answer (half-life 48 h), × 4, saturating at 65535.
  `mean`, `sd`: SNR in dB × 4. `rssi`: −128 when there is none. `n`: samples ever, saturating.
- At most 160 bytes, so that it fits one companion frame at the requester (176 bytes: a 2-byte push
  header, then the answer padded to 16-byte cipher blocks): 10 entries with 4-byte prefixes, 11 with
  2-byte ones; with echo counts, 8 and 10. A full table (32 entries) takes 3 or 4 requests. Page on by
  the entries received.

## 7. Channel load `0x1D` (PCES firmware) *provisional*

A PCES firmware repeater keeps a history of how busy it and its channel are, and answers an
anonymous request with it.

### 7.1 Request

```
[0x1D][reply_path_len u8][reply_path…][version = 1 or 2]
```

Same rules as link stats: direct only, load on, under the `anon_limiter`. Version 2 asks for the
packet pool tail as well (7.3).

### 7.2 Answer (version 1): 128 bytes

```
[tag u32][clock u32][version u8][flags u8][noise floor int8 dBm][busy threshold dB u8]
[airtime factor ×10 u8][uptime h u16][queue now u8][pool free u8][peak ago h u8]      18 bytes
+ 5 × window: 1 min, 15 min, 1 h, 24 h, busiest hour                                5 × 22 bytes
window = [covered min u16][tx ‰ u16][rx ‰ u16][busy ‰ u16][held ‰ u16]
         [rx pkts u16][tx pkts u16][flood rx u16][flood dups u16][rx errors u16]
         [queue avg ×10 u8][queue max u8]
```

- `version`: the version asked for.
- `flags`:

  | Bit | Meaning |
  |---|---|
  | 0 | load on (always 1 in an answer) |
  | 1 | busy sampling active (noise floor calibrated, power saving off) |
  | 2 | listen-before-talk on: it waits while the channel is busy |
  | 3 | power saving on: busy is not sampled |

- `busy`: share of RSSI readings above noise floor + threshold while receiving, a lower bound on
  channel occupancy. `0xFFFF`: no sample taken.
- `held`: share of time a packet was ready while the airtime budget held it back.
- A window covers only complete minutes or hours, `covered min` of them. An empty window is all
  zero with busy `0xFFFF`. Counts saturate at 65535; rate = count / covered.
- `peak ago h`: the busiest complete hour of the last 24, this many hours before the last complete
  one (`0xFF`: none yet). `pool free`: free packet buffers; 0 means received packets are dropped.

### 7.3 Version 2 tail: 16 more bytes, 144 in all (in development)

```
[pool size u8][most in use, last hour u8][most in use, last 24 h u8][reserved u8 = 0]
[no free buffer: 1 min u16][15 min u16][1 h u16][24 h u16][busiest hour u16]
[queue full, 24 h u16]
```

A repeater without version 2 ignores a version 2 request (no answer): ask version 1 again.

## 8. Firmware update `0x1E` *provisional, draft: nothing built*

Updates pushed by one PCES station to one repeater it administers, direct over a PCES both-ways
path, never flooded. Admin login only.

```
[0x1E][op u8][mid 4] + op data          mid: the update manifest's id (its hash-tree root, 4 bytes)
```

| op | Name | Data |
|---|---|---|
| `0x00` | INFO | none (mid ignored) |
| `0x01` | BEGIN | `[total size u32][payload size u32][block size log2 u8]` |
| `0x02` | MANIFEST | `[frag u8][frag total u8][bytes ≤ 128]` |
| `0x03` | LEAVES | `[first u16][n u8 ≤ 32][n × leaf 4 bytes]` |
| `0x04` | DATA | `[block u16][frag u8, bit 7 = answer wanted][bytes ≤ 128]` |
| `0x05` | STATUS | `[from block u16]` |
| `0x06` | ABORT | none |

Answers: `[tag u32][version = 1][status u8][state u8]` + op data.

- Status: 0 ok, 1 bad state, 2 bad manifest, 3 does not fit, 4 bad leaves, 5 I/O error, 6 busy.
- States: idle, manifest, leaves, receiving, complete, failed.
- Advert marker bit `0x0010`.

This section changes until the design is built.

## 8a. Prune list `0x1F` (PCES firmware asks a PCES server) *provisional*

A PCES firmware repeater with flood pruning on (`prune count` or `on`, v1.1.10) asks a PCES server
which of its neighbors' floods it needn't relay. This is the one request that goes from a repeater
to a server.

- **Which server:** the first advert the repeater hears, with a valid signature, whose marker has bit
  `0x0002`. Its full public key is pinned and kept; `prune.server.clear` forgets it.
- **Route:** the server's advert path as heard runs from the server to the repeater. Reversed, it is
  the route for the request. Direct only, never flooded.

Request: `ANON_REQ` to the server's repeater identity. Plaintext after MeshCore's 4-byte timestamp (a
random tag here):

```
[0x1F][reply path length byte][reply path][version = 1][op = 0x06]
```

The reply path is the advert's path as heard, with its length byte (hash size - 1 in the top 2 bits,
hops in the low 6), as the firmware's own anonymous requests carry it.

Answer: a `RESPONSE`, direct along the reply path:

```
[tag u32][version = 1][op = 0x06][status u8][hash size u8][count u8][count x hash size bytes][signature 64]
```

- **Status 0:** the list, the neighbors whose floods the repeater needn't relay (count may be 0).
  Any other status (section 4.3: 8 no link data, 9 unsupported) means no list.
- **Signature:** the server identity's Ed25519 signature over the requester's 32-byte public key
  followed by the answer from its tag up to the signature. It holds for this repeater and this
  request only. The repeater takes an answer only when it checks with the pinned key, and only for
  the request it is waiting for (120 s).
- **Rates:** the first request 2 minutes after the repeater has a route, then every 12 hours; a missed
  answer is asked again after 1 hour, doubling up to 12.

## 9. Requester rules (all PCES requests)

- Ask only nodes whose marker has the matching bit (section 3), or that answered before.
- Send firmware requests (`0x1C`, `0x1D`, `0x1E`) **direct** over a known route, never flooded:
  they are not answered by flood, and floods cost every repeater airtime.
- Keep rates low:
  - link stats: a full table at most once a day per repeater, pages a minute apart;
  - load: at most once an hour per repeater;
  - Commsol: at most 6 firmware requests an hour in all;
  - PCES server: at most 5 a minute per client;
  - exchange: a few requests an hour in all (Commsol: 6), direct only (section 4.6);
  - prune list (`0x1F`): every 12 hours per repeater, direct only (section 8a).
- Time out like any MeshCore request: a node that doesn't know a request type never replies.

## 10. Version history

| Date | Change |
|---|---|
| 2026-11-15 | `0xC5` v1: INFO, PATH, LINK; advert marker `0xC5xx` with bits `0x01`, `0x02` |
| 2026-11-18 | link stats `0x1C` v1; marker bit `0x04` |
| 2026-11-21 | channel load `0x1D` v1; marker bit `0x08` |
| 2026-11-27 | `0xC5` op 3, PATH BOTH WAYS |
| 2026-11-29 | firmware update `0x1E` drafted; marker bit `0x10` reserved |
| 2026-11-30 | PATH flags bit 2, stale leg; fresh links searched first |
| 2026-12-15 | `0xC5` ops 4 and 5, link-data exchange (exchange version 1); marker bit `0x20`; statuses 10–12 |
| 2026-12-15 | exchange export public: status 10 retired; status 12 busy with a wait time |
| 2026-12-16 | exchange: A skips a peer's copies of its own traces (by TRACE tag) |
| 2026-12-25 | link stats `0x1C`: echo counts after the entries (flags bit 2), still version 1 |
| 2027-01-01 | marker bit `0x80` flood pruning; prune list `0x1F` (section 8a) |
