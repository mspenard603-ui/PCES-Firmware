# Path Computation Element Service (PCES)

PCES computes paths on request from a database of measured link metrics, after the IETF's Path
Computation Element architecture (RFC 4655). Commsol is a server-side implementation of PCES,
developed by Michael Spenard. "The PCES station" below means the MeshCore station that hosts it.

MeshCore routes from the sender, and its links carry no metric. Repeaters hold no routing tables. PCES
adds a metric (0–100) for each link, per direction, computed from the SNR measured at the receiving
end. Clients ask it for a **Best Path** and use the answer as a contact's route.

Optionally, and the reason for the PCES firmware, repeaters can also report the links they hear
and their channel load. With those, a Best Path can avoid overloaded repeaters.

This provides three important aspects to a mesh as a public good: 
1. It provides mesh ops with numeric scores on how well various repeaters are doing
2. Reduces flood packets
3. Improves transmission and Ack success rates for clients

Packet formats and bit codes: [PCES_protocol_spec.md](PCES_protocol_spec.md).

## Data collection

1. **Overheard traces:** each hop of a TRACE appends the SNR it received it at. The PCES station
   listens for them.
2. **Initiated traces:** traces the PCES station sends itself. A link counts at most once an hour per
   traced route, so frequent traces can't inflate it.
3. **Beacon traces:** traces reported by observers through the aggregation service Beacon (optional).
4. **Direct neighbors:** every packet the station hears straight from a repeater measures that link.
5. **Neighbor tables:** fetched from repeaters (optional).
6. **PCES firmware repeaters:** each measures its own links and channel load and answers a small
   request for them.

## Metric, per direction

1. **Age weighting:** `w = 0.5^(age / 48 h)`. The weighted mean `avg` and standard deviation `σ`
   follow recent readings; `w_n = Σw` is the weighted count.
2. **Margin:** `margin = avg − σ − limit`, with the decode limit `limit = −2.5 × (SF − 4)` (SF7:
   −7.5 dB) at the station's own spreading factor.
3. **Quality:** `q = min(1, max(0, margin / 15 dB))`.
4. **Confidence:** `c = w_n / (w_n + 3)`. Three fresh measurements give half marks.
5. **metric = round(100 × q × c)**

A link scores as its **weaker direction**. A direction with no measurement for the **stale age**
(48 h by default; a server setting of 1, 2, 3 or 7 days) is **stale**.

## Best Path

1. The Best Path is the one whose **weakest leg scores highest**.
2. Among equals, the fewest hops wins. A path has at most 8 hops.
3. The PCES station is only ever an end, never a relay: whether it repeats depends on its mode.
4. **Fresh links first:** non-stale links are searched first. A path with a stale leg is given only
   when no other exists, and the response says so.

Two kinds:

- **One way:** each leg scored in the direction travelled; a direction measured only the other way
  stands in. The better route out, but its reverse is unchecked.
- **Both ways:** only links measured in both directions, each leg scored by its weaker direction.
  Its reverse is safe to send to the far end as its route back (to "seed" it).

## Finding PCES

PCES nodes mark their adverts with a code in the advert's feature 1 field, `0xC5xx`. The low byte
says what they offer (PCES server, link stats, channel load). Stock firmware ignores the field. The
marker is a hint about where to ask, not a credential.

## Failure and trust

PCES only gives advice. Repeaters forward by stock rules and never consult it, and it can change
a route only on a client that asks it.

**If a PCES server is lost**, clients fall back to stock MeshCore. A route it gave earlier is
just the contact's stored path: if it breaks, the client's usual repair applies (failed direct
sends, then a flood). Losing PCES costs its advantage, not reach. There is no single
coordinator: any station can run PCES, each measures for itself, and clients choose among the
servers they hear.

**If a PCES server is compromised or run by a bad actor**, it can misroute the clients that ask
it: through a relay that drops or watches traffic (message contents stay end-to-end encrypted),
or on long detours that waste airtime. The damage is limited:

- A route that doesn't deliver is repaired as above. A client can also test a route before
  keeping it (an answer from the target) and put its old route back if the test fails.
- The server reports the numbers a client checks (SNR, metric, data age), so those checks
  guard against weak data, not against a lying server.
- A server's data comes from its own radio. One way in remains: each relay writes its own SNR
  into a TRACE, so a hostile repeater could overstate its links to draw routes through itself.

Open work, on the client side:

- Trust only PCES servers the user chose (pinned by key), not any node with the marker.
- Check each route against the client's own view: relays it has heard of, and a hop count
  close to its own flood paths.
- Where two servers are heard, prefer routes both agree on.
- Flag links whose reported SNR disagrees with what the station hears itself.

The numbers here are Commsol's defaults as of 2026-11-30. Master copy: the Commsol repository.
