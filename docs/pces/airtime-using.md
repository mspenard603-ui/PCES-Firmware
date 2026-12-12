# Managing a busy channel: `pces.reserve` and `pces.fair`, step by step

This guide walks through the two PCES settings that decide which floods a repeater stops repeating
when its channel gets busy. It starts from what a repeater does with a flood, and builds up one idea at
a time, with numbers. The full specifications are [region_reserve.md](region_reserve.md) and
[fairness.md](fairness.md); you don't need them to follow this.

Both settings are off by default. Turning them on sends nothing on air: they only change which floods
this repeater passes on.

## 1. What a repeater does with a flood

A *flood* is a packet meant to spread across the mesh: an advert, a channel message, a message to a
node whose route isn't known yet. Each repeater that hears a new flood repeats it once, so it spreads
hop by hop.

Every repeat costs **airtime**: the time the repeater's radio is transmitting. A short flood at the
common US settings (SF7, 62.5 kHz) takes about a quarter of a second. Only one radio in range can
transmit at a time without the packets colliding, so airtime is the channel's limited resource.

MeshCore always allows a repeater to *not* repeat a flood. Other repeaters may still pass it on, so
dropping a flood here doesn't stop it everywhere; it stops this repeater spending airtime on it.

## 2. How busy is the channel? Read the load

Before changing anything, look. Send this to your repeater (over USB, or remotely as admin):

```
get pces.reserve.stats
```

A typical answer:

```
> reserve=0% scoped=812 unscoped=95 drop_tx=0 drop_ch=0 saved=0ms tx=4200/30000ms ch=15600/60000ms
```

For now, only the last two figures matter. Both cover the **last minute**:

- `tx=4200/30000ms`: this repeater transmitted for 4.2 s in the last minute. Its allowance is 30 s
  (with MeshCore's default airtime factor `af 1`, a repeater may transmit up to half the time). So its
  own TX is at **14 %** of its allowance.
- `ch=15600/60000ms`: its own TX plus the packets it received and decoded came to 15.6 s of the last
  60 s. So the channel, as this repeater hears it, was busy **26 %** of the time.

The **load** is the larger of the two: here **26 %**. Both settings below work from this load.

How busy is busy? LoRa nodes don't wait for each other in an orderly way, so packets start to collide
long before the channel is full. Around 20 to 30 % busy, a noticeable share of packets is already being
lost. Under 10 %, there is nothing to manage: leave both settings off.

(The `ch` figure counts only packets this repeater could decode. Collisions and packets too weak to
decode don't count, so the real channel is a little busier than `ch` says.)

## 3. Region codes: scoped and unscoped floods

MeshCore floods can carry a **region code**, such as `#nh`, set by the sender's app. A flood with one is
*scoped*; a flood without one is *unscoped*. Nodes that haven't set a region, and older firmware, send
unscoped floods.

A repeater can tell the two apart. That is all `pces.reserve` needs.

## 4. `pces.reserve`: keep room for scoped floods

**The idea:** when the channel gets busy, stop repeating unscoped floods first, so scoped traffic keeps
getting through.

**The setting** is the share of airtime to *keep free*, in percent. Unscoped floods are dropped once
less than that is free:

```
set pces.reserve 80
```

means "keep 80 % free for scoped floods": unscoped floods are repeated while the load is under
**20 %**, and dropped above it. Scoped floods are never dropped by this setting.

| `pces.reserve` | unscoped floods stop at a load of |
|---|---|
| 0 | never (off) |
| 70 | 30 % |
| 80 | 20 % |
| 90 | 10 % |
| 100 | 0 %: no unscoped flood is ever repeated |

**Worked example.** The load from step 2 is 26 %.

- With `pces.reserve 70` (line at 30 %): 26 % is under the line. Every flood is repeated.
- With `pces.reserve 80` (line at 20 %): 26 % is over the line. Unscoped floods are dropped; scoped
  floods are repeated. As the channel quietens below 20 %, unscoped floods are repeated again.

**Check it** after a while with `get pces.reserve.stats`: `drop_tx` and `drop_ch` count the unscoped
floods it dropped (by which of the two figures), and `saved` the airtime that saved.

**When it helps:** your area uses region codes, and unscoped traffic from outside or from unconfigured
nodes is crowding the channel. If nobody near you sets a region, everything is unscoped and this setting
would just drop floods: leave it off.

## 5. `pces.fair`: one chatty node shouldn't crowd out the rest

**The idea:** some floods come from a node that sends far too many: a node advertising every few
minutes, an app stuck retrying, a bot. When the channel is busy, hold that node back to a fair amount,
and leave everyone else alone.

### What a "source" is

The repeater can't read most packets (they're encrypted), so it groups floods by what each packet shows:
the sender's key for adverts, otherwise a short sender or channel hash plus the first repeater the flood
passed through. Each group is a **source**. You'll see them in `get pces.fair.top` as, for example,
`K:1F2E3D4C` (an advert key) or `S:7C>F7` (sender 7C, first relayed by F7).

### The setting

`pces.fair` is the load at which fairness **starts**, in percent:

```
set pces.fair 25
```

means "below 25 % load, repeat everything; above it, hold back sources that send too much".

Note the two settings count in opposite directions: `pces.reserve` names the share to keep *free*,
`pces.fair` names the *load* where it starts. `pces.reserve 75` and `pces.fair 25` start at about the
same load.

### How much is "too much"

Each source's limit is **twice what the other sources average** over the last minute. A source under its
limit is always repeated. A source over it has its further floods dropped until it is back under.

Step by step, with every flood taking 250 ms. In the last minute the repeater was asked to repeat
floods from five sources:

| source | floods in the last minute |
|---|---|
| A (a node stuck re-advertising) | 40 |
| B | 6 |
| C | 4 |
| D | 2 |
| E | 8 |

Take A. The *other* four sent 6, 4, 2 and 8: an average of 5. Twice that is **10**. So A gets 10
of its 40 floods repeated, and 30 are dropped.

Take E. The others sent 40, 6, 4 and 2: an average of 13. Twice that is 26. E sent 8, well under: all
repeated. B, C and D are under theirs too.

| source | the other four | their average | × 2 = limit | result |
|---|---|---|---|---|
| A | 6, 4, 2, 8 | 5 | **10** | 10 of 40 repeated |
| B | 40, 4, 2, 8 | 13.5 | 27 | all 6 repeated |
| C | 40, 6, 2, 8 | 14 | 28 | all 4 repeated |
| D | 40, 6, 4, 8 | 14.5 | 29 | all 2 repeated |
| E | 40, 6, 4, 2 | 13 | 26 | all 8 repeated |

Two things to notice:

- **Only A is held back.** A's flooding raises the others' averages, so ordinary nodes are nowhere near
  their limits.
- **A can't raise its own limit by sending more**, because its own floods aren't in its average.

### Two safety rules

- **A minimum.** Every source may always use 1.5 s of airtime a minute, about 6 short floods. If the
  others were nearly silent (1 flood each), twice their average would be just 2 floods; A still gets 6.
- **Alone, no limit.** A source with no others to compare with is never held back.

The limits are counted in airtime rather than floods, because a long packet costs several times a short
one. And the minute slides: A's floods pass again as its older ones age out of the last 60 seconds.

### Watch before you set it

Sources are counted even with fairness off, so you can see who is busy first:

```
get pces.fair.top
> S:AA>F7 10000/10000/2500 K:1F2E3D4C 2000/2000/6250 C:11>44 1500/1500/6375
```

Each source shows **demand / forwarded / limit** in milliseconds of the last minute. Here `S:AA>F7`
asked for 10 s of airtime, which is four times its limit of 2.5 s. With fairness off (or the load under
the line) it was all forwarded; with fairness on above the line, its forwarded figure would stop near
2.5 s. The other two are under their limits.

```
get pces.fair.stats
> fair=25% load=31% sources=14 pass=812 drop=37 saved=9250ms
```

`load` is the load now (the same figure as step 2), `sources` the number of sources heard in the last
minute, and `drop` / `saved` what fairness held back since the restart.

## 6. Both together

The two settings don't override each other. Every flood goes through both, in this order, and has to
pass both to be repeated:

```
flood heard
   │
   ▼
pces.reserve:  is it unscoped, and is the load over the reserve's line?  ── yes ──► dropped
   │ no
   ▼
pces.fair:     is the load over the fairness line, and its source over its limit?  ── yes ──► dropped
   │ no
   ▼
repeated
```

A flood the reserve drops still counts against its source in fairness, so a flooding node can't use
the reserve to keep its fairness record clean.

**Worked example.** `pces.reserve 80` (unscoped stop at 20 %) and `pces.fair 25`. Three moments:

| load | an unscoped flood from a quiet node | a scoped flood from a quiet node | a scoped flood from source A (over its limit) |
|---|---|---|---|
| 15 % | repeated | repeated | repeated (both lines are above 15 %) |
| 22 % | **dropped** by the reserve | repeated | repeated (fairness starts at 25 %) |
| 31 % | **dropped** by the reserve | repeated | **dropped** by fairness |

## 7. Recipes

- **Quiet channel (load mostly under 10 %):** leave both at 0.
- **One misbehaving node, no region codes in use:** `set pces.fair 25`. Leave `pces.reserve` at 0.
- **Region codes in use, outside traffic crowding in:** `set pces.reserve 75`. Add `set pces.fair 25` if
  `get pces.fair.top` shows a single source far above the rest.
- **Not sure:** watch `get pces.reserve.stats` and `get pces.fair.top` over a busy evening first.

To undo either, set it back to 0:

```
set pces.reserve 0
set pces.fair 0
```

Settings take effect at once and are kept across restarts. The counters (`scoped`, `drop`, `saved`...)
start from zero after each restart.

## 8. What this can't do

- **Stop a flood mesh-wide.** Dropping a flood here only saves this repeater's airtime; other repeaters
  decide for themselves.
- **Stop a deliberate attacker.** The short hashes in most packets can't be checked, so a sender can
  change them. Fairness handles broken and chatty nodes.
- **See the whole channel.** The load counts what this repeater decodes. A noisy site, or collisions,
  make the real channel busier than the figures say.
- **Measured settings.** These are new: the numbers in this guide are arithmetic, not results from a
  busy mesh yet. Reports of what works are welcome.
