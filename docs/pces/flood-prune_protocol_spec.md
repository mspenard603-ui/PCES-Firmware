# Flood pruning: repeaters that skip floods a neighbor already delivered

Status: built 2027-01-01 in PCES-Firmware (`src/helpers/FloodPrune.{h,cpp}` and `PruneServer.{h,cpp}`,
hooks in `examples/simple_repeater/MyMesh.cpp`, host tests `test/pces/test_floodprune.cpp` and
`test_pruneserver.cpp`) for v1.1.10, as a test; purge on hear added for v1.1.11. Not yet on a device. Off by default. The list is worked out
by a PCES server (Commsol: Repeaters > PCES > Flood pruning), which the repeater asks by itself; an admin
can also set it by hand.

## The idea

A repeater's relay of a flood serves the nodes that hear it. When the node it heard the flood from, the
flood's last hop, already reaches every one of those nodes well, the relay adds airtime and reaches nobody
new. The test depends only on two neighbor sets: whom this repeater reaches, and whom that neighbor
reaches. So it can be worked out ahead of time, per neighbor, and handed to the repeater as a list. At relay
time the repeater reads the last hash in the flood's path and looks it up. Nothing is asked of the server
while packets arrive, so a slow server costs nothing.

Replayed on a week of floods heard at one New Hampshire station (472 floods, a link graph from measured
links, flood paths, adverts and neighbor tables), this static per-neighbor test saved 13.7 % of relay
transmissions at 99.9 % delivery to the nodes in the graph. Testing every copy heard live, not just the first
transmitter, saved 13.9 %: the static list loses almost nothing against the per-packet test.

## The list (the server's part)

For a repeater R, over the graph's link odds (the chance a packet one node sends is decoded at another):

1. **R's audience:** every node R reaches at 5 % odds or better.
2. **A neighbor X covers R** when R hears X (5 % or better) and X reaches every node of R's audience other
   than itself at 80 % or better.
3. **Known well enough:** a repeater known to reach fewer than 3 nodes gets no list. At the edge of what
   the server hears, "everyone it serves is covered" would be true only because nobody around it is known
   (one station's graph, 2027-01-01: 75 of 598 repeaters would have had a list, most with 0 to 2 known nodes;
   with the minimum, 4).
4. **Listed:** the covering neighbors, by the first 2 bytes of their key. A hash shared with another node R
   hears that doesn't cover is left out: R can't tell them apart. At most 16.

A true end-of-branch repeater, whose neighbors down the valley hear only it, gets no entry for its upstream
neighbor: the test fails on those neighbors. The entries go to repeaters whose coverage lies inside a
neighbor's.

## Getting the list

While `prune` is `count` or `on`, the repeater gets its list from a PCES server by itself (no admin
password needed on the server's side, no login):

- **Its server:** the first advert it hears, with a valid signature, carrying the PCES server marker
  (feature 1 `0xC5xx` with bit `0x0002`). The server's full public key is pinned and saved (`/pces_ps`);
  later adverts from other servers are ignored. `prune.server.clear` forgets it. The risk of taking the
  first one heard: a node advertising the marker before the real server is heard would be pinned, and its
  signed lists taken. `get prune.server` shows which key is pinned.
- **Route:** the pinned server's advert path as heard runs from the server to here. Reversed, it is the
  route for the request. A shorter path replaces a longer one at once, a longer one after 6 hours.
- **Request:** anonymous request `0x1F`, direct only, never flooded, carrying the advert path as the route
  for the answer (PCES_protocol_spec.md section 8a). The first 2 minutes after a route is known, then every
  12 hours; a missed answer (none within 120 s) is asked again after 1 hour, doubling up to 12.
  `prune.server.ask` asks now.
- **Answer:** the list, signed with the server's Ed25519 key over this repeater's public key, the request's
  tag and the list. Taken only when the signature checks with the pinned key and the tag is the pending
  request's. Each answer replaces the list and restarts its lapse; status other than OK empties it.
- **The server's part (Commsol):** openhop holds the request for Commsol (room-requests patch), Commsol
  answers with the list above, and openhop signs the answer with the station's repeater key.

## The repeater's part

`allowPacketForward`, after the packet guard and the standby, before loop detection:

- Floods only. Direct packets name their relays and are never pruned.
- A flood with an empty path came straight from its sender (often a companion) and is never pruned: this
  repeater may be the only one that sender reaches.
- The last hop is the last `hash_size` bytes of the path. An entry matches when the path's hash size is at
  least the entry's length (2 or 3 bytes) and the last hop starts with it. Floods with 1-byte path hashes
  never match.
- `count`: matches are counted, per entry and in all, and the flood is relayed. `on`: also not relayed.
- The first copy decides whether the relay is queued: later copies are dropped as seen.

### Purge on hear (v1.1.11)

A relay, once queued, waits a random delay (0 to 5 x airtime x `txdelay`). Stock MeshCore sends it even
when another repeater's copy of the same flood is heard meanwhile: the copy is found seen and dropped, the
queued relay is left alone. Two repeaters that hear a flood both relay it, whichever goes first.

With the list in force, a copy heard whose last hop matches an entry, while this repeater's own relay of
the same flood is still queued, drops that relay as well (`on`; `count` counts it). The entry means that
neighbor's transmission reaches everyone this repeater serves, so it makes no difference whether its copy
came first or while the relay waited.

- Checked in `onRecvPacket`, before the copy is found seen. With the stock rx delay off (`rx_delay_base` 0,
  the default) that is the moment it arrives.
- A queued packet is this repeater's relay when it is a flood whose path ends with this repeater's hash.
  Floods it originates (empty path) are never dropped.
- Same flood: same payload type, length and bytes. A damaged copy doesn't match.
- Only a listed neighbor's copy, and only one actually heard. A listed neighbor that misses a flood, is held
  by its airtime reserve or is down sends nothing, and the relay goes out as usual. So purging adds no risk
  beyond the list's own (below): it drops only what the list's claim says is covered, and only once that
  neighbor has sent it.

Why: a co-located pair (a repeater beside a better-placed one that covers it) relays every flood both hear
twice, and the sender's side hears both as echoes. The covering neighbor is on the list for its own floods;
purging extends that to every flood it relays. Who goes first is random, so it applies about half the time
between two equal repeaters; a larger `txdelay` on the covered repeater tilts that.

### Lapse

The list stops pruning `prune.expire` hours after it was set (default 48, at most 720, 0 never). Setting the
list again restarts it; changing the lapse doesn't. With a lapse, the repeater needs its clock: a list can't be
set without it, and after a reboot that put the clock back to MeshCore's default date (before 2026-01-01) it
doesn't prune until the clock is set. A list set with no lapse and no clock has no known age, so giving it a
lapse later leaves it lapsed.

### Commands

| Command | |
|---|---|
| `get prune` | `> on matched=N dropped=N queued=N purged=N hops=2 lapses in 31h from: 8806 12, A18A 3` (matched/dropped: first copies from a listed hop; queued/purged: listed hops' copies heard while the relay was queued; `from:` counts both); with the mode on but not pruning, `(inactive: no list / list lapsed / clock not set)` |
| `set prune off\|count\|on` | default off |
| `get prune.from` | `> 8806,A18A` or `> none` |
| `set prune.from <hashes>\|none` | up to 16 hashes of 4 or 6 hex digits, comma-separated; `OK - 2 hops, lapses in 48h` |
| `get prune.expire` / `set prune.expire <hours>` | 0 to 720 |
| `prune.clear` | forget the counts |
| `get prune.server` | `> 23D9E1A4 route=2 asked=3 answered=3 bad=0 last=4h ago (2 hops) next in 480m` |
| `prune.server.clear` / `prune.server.ask` | forget the pinned server / ask it now |

A guest login may run the four `get` commands. Saved in `/pces_pr`: mode, lapse (16-bit), set time (32-bit),
the count, then per hop its length and 3 bytes. The counts are kept in RAM only. Advert marker bit `0x0080`
while the mode is `on` and the list in force.

## What it can't see

The audience in step 1 holds only nodes somebody has observed receiving from R: repeaters that relay what
they hear, and companions whose own floods went through R. A node that hears R but never transmits through
it (a companion that only listens, or whose own messages go out through another repeater it reaches but
doesn't hear well) is in nobody's data. If R is its only way in, a list cuts it off, and nothing shows the
loss. The field measurements of low-power meshes (Ganesan et al. 2002, Zhao and Govindan 2003) find such
asymmetric links common.

Fixes to evaluate for the next release:

1. A local check: the server also sends which of R's neighbors it counted, and R ignores an entry while it
   hears a neighbor not on that list.
2. Receiver reports, as in OLSR's multipoint relays (RFC 3626), where each node picks who relays for it:
   companions report the repeaters they hear (the last hop and SNR of the floods they receive), so the
   server can add them to R's audience.
3. Keeping a blind-flooding floor: always relaying the first hop or two (gossip routing, Haas, Halpern and Li
   2002).

Until then: pilot on a repeater whose nearby listeners can be asked, in `count` first.
