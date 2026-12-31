# Using Airtime Reserve for Regions

🌐 [Español](#translation-es) · [Français](#translation-fr) · [Deutsch](#translation-de) · [日本語](#translation-ja) · [简体中文](#translation-zh) (machine translations, at the end of this page)

## Overview
This is a user guide for `pces.reserve`, the PCES setting that reserves airtime for scoped traffic (regions)
and decides which floods a repeater stops repeating when its channel gets busy in order to preserve this
allocation. The setting is off by default. Turning it on sends nothing on air: it only changes which floods 
this repeater passes on.

Why is this needed? Filtering floods by a sender hash or channel hash is ineffective in MeshCore. Most encrypted
packets name their sender and recipient only by the first byte of the public key. A channel message names its
channel only by 1 byte of the channel key's hash. And few packets carry a full public key. Therefore, hash 
ambiguity is normal and filtering likely to drop the innocent. 

This is why the reserve's `fairness` feature uses "sources" rather than identities. It groups floods by sender
hash plus first relay, or by key where there is one, and acts by load only: a busy group gives way first under
congestion, and no hash is ever blocked outright.

The full specification is found here: [airtime-reserve_protocol_spec.md](airtime-reserve_protocol_spec.md);

## 1. What a repeater does with a flood

A *flood* is a packet meant to spread across the mesh: an advert, a channel message, a message to a
node whose route isn't known yet. Each repeater that hears a new flood repeats it once, so it spreads
hop by hop.

Every repeat costs **airtime**: the time the repeater's radio is transmitting. A short flood at the
common US settings (SF7, 62.5 kHz) takes about a quarter of a second. Only one radio in range can
transmit at a time without the packets colliding, so airtime is the channel's limited resource.

MeshCore always allows a repeater to *not* repeat a flood. Other repeaters may still pass it on, so
dropping a flood here doesn't stop it everywhere; it stops this repeater spending airtime on it.

## 2. Evaluate: How busy is the channel? Read the load

Before changing anything, evaluate what your local airtime looks like. This can be done with this CLI command:

```
get pces.reserve.load
```

A typical answer:

```
> 1min_load_tx=4200/30000ms 1min_load_ch=15600/60000ms
```

Both figures cover the **last minute**:

- `1min_load_tx=4200/30000ms`: this repeater transmitted for 4.2 s in the last minute. Its allowance is 30 s
  (with MeshCore's default duty cycle of 50% a repeater may transmit up to half the time). So its
  own TX is at **14 %** of its allowance.
- `1min_load_ch=15600/60000ms`: its own TX plus the packets it received and decoded came to 15.6 s of the last
  60 s. So the channel, as this repeater hears it, was busy **26 %** of the time.

The `1min_load_tx` usage of 14% is within the 50% duty cycle this repeater runs. Whereas, the `1min_load_ch` usage of 26%
is out of the total airtime (note 60000ms = 1min, and 30000 is 50% of that).

The **load** is the larger of the two: here **26 %**. The rest of this guide works from it.

How busy is busy? LoRa nodes don't wait for each other in an orderly way, so packets start to collide
long before the channel is full. Around 20 to 30 % busy, a noticeable share of packets is already being
lost. Under 10 %, there is nothing to manage: leave the setting off.

(The `1min_load_ch` figure counts only packets this repeater could decode. Collisions and packets too
weak to decode don't count, so the real channel is a little busier than it says.) A `load` command will provide
stats (rx/busy) that break down decoded vs non-decoded airtime.

## 3. Regions: giving floods a scope

MeshCore floods can carry a **region code**, such as `#us-nh`, set by the end user's app and companion device.
A flood with one is *scoped*; a flood without one is *unscoped*. Nodes that haven't set a region, and older
firmware, send unscoped floods. And, while a repeater can be configured for a region code, default MeshCore
repeater firmware forwards all floods even so. This makes regions opt-in by end users. And flood traffic seldom
goes down even if implemented across many repeaters.

This is the limitation Airtime Reserve steps in to fill. A repeater can always tell the two apart. And, while this
firmware obeys the standing MeshCore order of flooding unscoped traffic. It will now do so only up to point 
you specify.

## 4. Airtime Reserve: the setting and its hard limit

**The idea:** when the channel gets busy, stop repeating unscoped floods, so scoped traffic keeps
getting through.

**The setting** is the share of airtime to *keep free* for scoped floods, in percent:

```
set pces.reserve 80
```

means "keep 80 % free". The load at which only that 80 % is left free, 20 %, is **the hard limit**. Past the
hard limit, every unscoped flood is dropped. Scoped floods are never dropped.

| `pces.reserve` | the hard limit |
|---|---|
| 0 | off |
| 70 | 30 % |
| 80 | 20 % |
| 90 | 10 % |
| 100 | 0 %: no unscoped flood is ever repeated |

## 5. Fairness: the busiest senders get dropped first

Dropping every unscoped flood at once is blunt: often the channel is busy because of one node sending
far too many floods (a node advertising every few minutes, an app stuck retrying, a bot). So before
the hard limit, the reserve first drops just those heavy flooders.

From **half the hard limit** (10 % load at `pces.reserve 80`), an unscoped flood is dropped if its **source**
has already been repeated more than its **fair share** in the last minute. Everyone else's unscoped
floods are still repeated, until the hard limit.

This stage is on by default. To have only the hard limit (every unscoped flood dropped past it, nothing
before), turn it off:

```
set pces.reserve.fair off
```

With it on there is a soft limit on a per source basis as well as the hard limit. So, as the load rises, three stages:

| Load (at `pces.reserve 80`) | Throttling | Unscoped floods |
|---|---|---|
| under 10 % | none | all repeated |
| 10 to 20 % | heavy sources first | the busiest senders, and steady all-hour senders, held back; the rest repeated |
| over 20 % | full | all dropped |

### What a "source" is

The repeater can't read most packets (they're encrypted), so it groups floods by what each packet shows:
the sender's key for adverts, otherwise a short 1-byte sender or channel hash plus the first repeater the flood
passed through. Each group is a **source**. You'll see them in `get pces.reserve.top` as, for example,
`Key:1F2E3D4C` (an advert key) or `Sndr:7C>F7` (sender 7C, first relayed by F7).

### What a fair share is

Each source's limit is **twice what the other sources average** over the last minute.

Step by step, with every flood taking 250 ms. In the last minute the repeater was asked to repeat
unscoped floods from five sources:

| Source | Floods in the last minute |
|---|---|
| A (a node stuck re-advertising) | 40 |
| B | 6 |
| C | 4 |
| D | 2 |
| E | 8 |

Take A. The *other* four sent 6, 4, 2 and 8: an average of 5. Twice that is **10**. So A gets 10 of its
40 floods repeated, and 30 are dropped.

Take E. The others sent 40, 6, 4 and 2: an average of 13. Twice that is 26. E sent 8, well under: all
repeated. B, C and D are under theirs too.

| Source | The other four | Their average | × 2 = soft limit | Result |
|---|---|---|---|---|
| A | 6, 4, 2, 8 | 5 | **10** | 10 of 40 repeated |
| B | 40, 4, 2, 8 | 13.5 | 27 | all 6 repeated |
| C | 40, 6, 2, 8 | 14 | 28 | all 4 repeated |
| D | 40, 6, 4, 8 | 14.5 | 29 | all 2 repeated |
| E | 40, 6, 4, 2 | 13 | 26 | all 8 repeated |

Two things to notice:

- **Only A is held back.** A's flooding raises the others' averages, so ordinary nodes are nowhere near
  their soft limits.
- **A can't raise its own limit by sending more**, because its own floods aren't in its average.

Two safety rules:

- **A minimum.** Every source may always use 1.5 s of airtime a minute (i.e., a floor of 1500ms), about 6 short floods. If the
  others were nearly silent twice their average would be effectively 0. Therefore, a floor is needed. This way A still gets 6
  of the 40 floods it asked for.
- **Alone, no soft limit.** A source with no others to compare with is never held back. Until the hard limit is hit.

The soft limits are counted in airtime rather than floods, because a long packet costs several times a short
one. And the minute slides: A's floods pass again as its older ones age out of the last 60 seconds.

### Throttling Persistent Senders

Some sources never look heavy in any one minute, yet flood all hour: a companion advertising every minute, or
a bot posting to a channel every 30 seconds. One or two floods a minute stays under the soft limit, but over
an hour they add up to a large share of the channel. So the repeater also looks back over the **last hour**,
in twelve 5-minute slots.

A source is flagged as **persistent** when both are true over the last hour:

- it sent in at least **9 of the 12** slots (it is there nearly all the time), and
- it asked for at least **3 %** of all the unscoped airtime the repeater heard in that hour.

In the heavy-sources-first stage, a persistent source is held to **2 %** of the hour's unscoped airtime:
once what was repeated for it over the hour reaches that, its floods are dropped until older slots age out.
2 % was chosen so as to ensure a persistent sender has its traffic cut by at least 1/3rd. Additionally, it
must still fall within the above mentioned minute "soft limit" (2x sum of other's averages).

Why both tests: a busy node that floods for ten minutes isn't present in 9 slots, and a node that checks in
once every few minutes all day is present but nowhere near 3 %. Only the steady, heavy ones are flagged.
On a mesh with about 330 unscoped floods an hour, 3 % is about 10 floods an hour; whereas, the companion that
prompted this feature was heard 24 times an hour.

Flagging counts what the source **asked for**; the 2 % counts what was **repeated**. So holding a source back
doesn't unflag it: it stays persistent as long as it keeps sending.

The 2 % counts everything repeated in the hour, including while the channel was quiet and nothing was held.
So when the overall load rises, a persistent source has usually had more than 2 % already, and its floods are
dropped for the rest of the busy stretch, until its older slots age out. It has had its share of the hour.

This is on by default and only acts while the reserve is above 0 and `pces.reserve.fair` is on. To turn it off:

```
set pces.reserve.throttle off
```

## 6. An Example

You set `pces.reserve 80`. The hard limit is at 20 %, the heavy-sources-first stage soft limit starts at 10 %. Source A
is sending far more than everyone else; a quiet node Q sends now and then.

| Load | An unscoped flood from Q | An unscoped flood from A | Any scoped flood |
|---|---|---|---|
| 8 % | repeated | repeated (under 10 %: free) | repeated |
| 14 % | repeated | **dropped**: A is over its fair share | repeated |
| 26 % | **dropped**: past the hard limit | **dropped**: past the hard limit | repeated |

With the load from step 2 (26 %), the repeater is past the hard limit: it is repeating scoped floods only. As
the channel quietens below 20 %, Q's floods come back; below 10 %, A's come back too.

## 7. Monitoring

A guest login (no admin password) may run the `get pces.reserve…` commands and gets the same replies, so anyone can see how a repeater shares airtime and who is being throttled; the `set` commands need admin.

**Is a reserve threatened?** Sources are counted even with the reserve feature is disabled, so you can look before you set it:

```
get pces.reserve.top
> Sndr:AA>F7 10000/2750/2750ms Key:1F2E3D4C 2000/2000/6750ms Chan:11>44 1500/1500/7000ms
```

The three busiest unscoped sources in the last minute, each as **demand / forwarded / soft-limit** in
milliseconds. `top` shows only these three; in this example the repeater also heard two quieter sources
(1 s each, not shown), 15.5 s in all. `Sndr:AA>F7` asked for 10 s; the other four asked for 5.5 s, an average of 1.375 s, so its soft limit is
twice that, 2.75 s. It was forwarded exactly 2.75 s: it is being held back. `Key:1F2E3D4C` and `Chan:11>44`
asked for far less than their soft limits (the others' averages include AA's 10 s), so they got everything
they asked for.

**Who floods all hour.** `get pces.reserve.hour` lists the persistent sources (up to three, the largest
share first). Like `top`, it works even with the reserve at 0, so you can see who would be held back:

```
get pces.reserve.hour
> held=212 Key:F0C9E7F4 11/12 10.1% 9300/1800ms Chan:D1>B5 10/12 6.9% 6300/1800ms
```

Each as **slots active of 12, share of the hour's unscoped airtime, demand / forwarded over the hour**
in ms. `Key:F0C9E7F4` sent in 11 of the last 12 slots and asked for 10.1 % of the hour; 1.8 s of its 9.3 s
was repeated: its 2 % of the hour's 92 s. `held=212` counts the floods dropped for being over their share of the hour since the last
restart or `clear stats`. A source only shows up after about 45 minutes (9 slots), so give it an hour after
a restart. `> held=0 none persistent in the last hour` means no source qualifies.

**What was dropped.** `get pces.reserve.stats` counts since the last restart or `clear stats`:

```
> reserve=80% fair=on pass_scoped=812 pass_unscoped=95 drop_heavy=37 drop_tx=0 drop_ch=212 airtime_saved=62250ms
```

- `pass_scoped` / `pass_unscoped`: floods it let through
- `drop_heavy=37`: unscoped floods dropped in the heavy-sources-first soft limit stage (the
  persistent sources' `held` floods are counted here too)
- `drop_tx` / `drop_ch`: unscoped floods dropped past the hard limit, by which figure crossed it (`tx` own
  transmitting, `ch` the channel)
- `airtime_saved`: the airtime all of that saved this repeater

## 8. Scenarios and Guidance

- **Quiet channel (load mostly under 10 %):** leave it at 0.
- **Region codes in use, outside or unconfigured traffic crowding in:** `set pces.reserve 75` (heavy
  sources from 12.5 %, every unscoped flood past 25 %).
- **Nobody near you sets a region:** everything is unscoped, so past the hard limit this would drop every
  flood. Leave it off, or use a low value such as `50` (heavy sources from 25 %, all unscoped past 50 %)
  so mainly the heavy-sources soft limit stage acts.
- **You want only the hard limit, as in PCES v1.1.1:** `set pces.reserve.fair off`.
- **A steady sender you want left alone** (a beacon everyone relies on): `set pces.reserve.throttle off`
  keeps the minute soft limit and drops only the hour check.
- **Not sure:** watch `get pces.reserve.load` and `get pces.reserve.top` over a busy evening first.

To undo:

```
set pces.reserve 0
```

The setting takes effect at once and is kept across restarts. The counters (`pass_scoped`,
`drop_heavy`, `airtime_saved`...) start from zero after each restart.

## 9. What this can't do

- **Stop a flood mesh-wide.** Dropping a flood here only saves this repeater's airtime; other repeaters
  decide for themselves.
- **Stop a deliberate attacker.** The short hashes in most packets can't be checked, so a sender can
  change them. The heavy-sources stage handles broken and chatty nodes.
- **Hold back a chatty node's scoped floods.** Scoped floods are never dropped here.
- **See the whole channel.** The load counts what this repeater decodes. A noisy site, or collisions,
  make the real channel busier than the figures say.
- **Measured settings.** The numbers in this guide are arithmetic, not results from a busy mesh yet.
  The hour's 9 of 12 slots, 3 % and 2 % come from replaying one station's 48 hours of traffic, not from a
  repeater on air. Reports of what works are welcome.

<!-- translations -->
<!-- Machine translations of the English above, last run at 29010024 by tools/release/translate_docs.py. Edit the English, not these. -->

---

<a id="translations"></a>

## Translations

<a id="translation-es"></a>

<details>
<summary><b>Español (traducción automática)</b></summary>

<a id="es-using-airtime-reserve-for-regions"></a>

# Uso de la reserva de tiempo de aire para regiones

<a id="es-overview"></a>

## Descripción general
Esta es una guía de usuario de `pces.reserve`, el ajuste de PCES que reserva tiempo de aire para el tráfico con ámbito (regiones)
y decide qué floods deja de repetir un repetidor cuando su canal se congestiona, para preservar esta
asignación. El ajuste está desactivado por defecto. Activarlo no transmite nada por el aire: solo cambia qué floods 
deja pasar este repetidor.

¿Por qué hace falta esto? Filtrar floods por un hash de remitente o de canal no es eficaz en MeshCore. La mayoría
de los paquetes cifrados identifican a su remitente y destinatario solo por el primer byte de la clave pública. Un
mensaje de canal identifica su canal solo por 1 byte del hash de la clave del canal. Y pocos paquetes llevan una clave
pública completa. Por eso la ambigüedad de los hashes es normal, y un filtro así tiende a descartar a inocentes.

Por eso la función `fairness` de la reserva usa "fuentes" en lugar de identidades. Agrupa los floods por hash de
remitente más primer repetidor, o por clave cuando la hay, y actúa solo según la carga: un grupo cargado cede primero
ante la congestión, y nunca se bloquea un hash por completo.

La especificación completa está aquí: [airtime-reserve_protocol_spec.md](airtime-reserve_protocol_spec.md);

<a id="es-1-what-a-repeater-does-with-a-flood"></a>

## 1. Qué hace un repetidor con un flood

Un *flood* es un paquete destinado a propagarse por toda la malla: un advert, un mensaje de canal, un mensaje a un
nodo cuya ruta aún no se conoce. Cada repetidor que oye un flood nuevo lo repite una vez, de modo que se propaga
salto a salto.

Cada repetición cuesta **tiempo de aire**: el tiempo durante el cual la radio del repetidor está transmitiendo. Un flood corto con los
ajustes habituales en EE. UU. (SF7, 62.5 kHz) tarda aproximadamente un cuarto de segundo. Solo una radio dentro del alcance puede
transmitir a la vez sin que los paquetes colisionen, así que el tiempo de aire es el recurso limitado del canal.

MeshCore siempre permite que un repetidor *no* repita un flood. Otros repetidores pueden seguir retransmitiéndolo, así que
descartar un flood aquí no lo detiene en todas partes; lo que hace es que este repetidor no gaste tiempo de aire en él.

<a id="es-2-evaluate-how-busy-is-the-channel-read-the-load"></a>

## 2. Evalúa: ¿qué tan ocupado está el canal? Lee la carga

Antes de cambiar nada, evalúa cómo está tu tiempo de aire local. Puedes hacerlo con este comando de la CLI:

```
get pces.reserve.load
```

Una respuesta típica:

```
> 1min_load_tx=4200/30000ms 1min_load_ch=15600/60000ms
```

Ambas cifras abarcan el **último minuto**:

- `1min_load_tx=4200/30000ms`: este repetidor transmitió durante 4,2 s en el último minuto. Su asignación es de 30 s
  (con el ciclo de trabajo predeterminado de MeshCore del 50 %, un repetidor puede transmitir hasta la mitad del tiempo). Así que su
  propia TX está al **14 %** de su asignación.
- `1min_load_ch=15600/60000ms`: su propia TX más los paquetes que recibió y decodificó sumaron 15,6 s de los últimos
  60 s. Así que el canal, tal como lo oye este repetidor, estuvo ocupado el **26 %** del tiempo.

El uso de `1min_load_tx` del 14 % está dentro del ciclo de trabajo del 50 % con el que funciona este repetidor. En cambio, el uso de `1min_load_ch` del 26 %
es sobre el tiempo de aire total (fíjate en que 60000ms = 1 min, y 30000 es el 50 % de eso).

La **carga** es la mayor de las dos: aquí, el **26 %**. El resto de esta guía parte de ella.

¿Cuánto es estar ocupado? Los nodos LoRa no se esperan unos a otros de forma ordenada, así que los paquetes empiezan a colisionar
mucho antes de que el canal esté lleno. Con alrededor de un 20 a 30 % de ocupación, ya se pierde una parte apreciable de los
paquetes. Por debajo del 10 %, no hay nada que gestionar: deja el ajuste desactivado.

(La cifra de `1min_load_ch` solo cuenta los paquetes que este repetidor pudo decodificar. Las colisiones y los paquetes demasiado
débiles para decodificarse no cuentan, así que el canal real está algo más ocupado de lo que indica). Un comando `load` te dará
estadísticas (rx/busy) que desglosan el tiempo de aire decodificado frente al no decodificado.

<a id="es-3-regions-giving-floods-a-scope"></a>

## 3. Regiones: dar un ámbito a los floods

Los floods de MeshCore pueden llevar un **código de región**, como `#us-nh`, que fijan la app y el dispositivo companion del usuario final.
Un flood que lo lleva tiene *ámbito*; un flood sin él es *sin ámbito*. Los nodos que no han configurado una región, y el firmware
más antiguo, envían floods sin ámbito. Y, aunque un repetidor puede configurarse con un código de región, el firmware de repetidor
predeterminado de MeshCore reenvía de todos modos todos los floods. Esto hace que las regiones dependan de que los usuarios finales las adopten. Y el tráfico de floods rara vez
disminuye, aunque se implementen en muchos repetidores.

Esta es la limitación que viene a cubrir la reserva de tiempo de aire. Un repetidor siempre puede distinguir los dos. Y, aunque este
firmware respeta la norma vigente de MeshCore de hacer flood del tráfico sin ámbito, ahora solo lo hará hasta el punto 
que tú indiques.

<a id="es-4-airtime-reserve-the-setting-and-its-hard-limit"></a>

## 4. Reserva de tiempo de aire: el ajuste y su límite estricto

**La idea:** cuando el canal se congestiona, dejar de repetir floods sin ámbito, para que el tráfico con ámbito siga
pasando.

**El ajuste** es la parte del tiempo de aire que se *mantiene libre* para los floods con ámbito, en porcentaje:

```
set pces.reserve 80
```

significa "mantener libre el 80 %". La carga a la que solo queda libre ese 80 %, el 20 %, es **el límite estricto**. Pasado el
límite estricto, se descarta todo flood sin ámbito. Los floods con ámbito nunca se descartan.

| `pces.reserve` | el límite estricto |
|---|---|
| 0 | desactivado |
| 70 | 30 % |
| 80 | 20 % |
| 90 | 10 % |
| 100 | 0 %: nunca se repite ningún flood sin ámbito |

<a id="es-5-fairness-the-busiest-senders-get-dropped-first"></a>

## 5. Equidad: los emisores más activos se descartan primero

Descartar todos los floods sin ámbito de golpe es una medida tosca: a menudo el canal está ocupado por culpa de un nodo que envía
demasiados floods (un nodo que envía adverts cada pocos minutos, una app atascada en reintentos, un bot). Así que, antes del
límite estricto, la reserva descarta primero solo a esos emisores intensivos de floods.

A partir de **la mitad del límite estricto** (10 % de carga con `pces.reserve 80`), un flood sin ámbito se descarta si su **fuente**
ya se ha repetido más de lo que le **corresponde equitativamente** en el último minuto. Los floods sin ámbito de todos los demás
se siguen repitiendo, hasta el límite estricto.

Esta etapa está activada por defecto. Para tener solo el límite estricto (todo flood sin ámbito descartado al superarlo, nada
antes), desactívala:

```
set pces.reserve.fair off
```

Con ella activada hay un límite flexible por fuente además del límite estricto. Así, a medida que sube la carga, hay tres etapas:

| Carga (con `pces.reserve 80`) | Limitación | Floods sin ámbito |
|---|---|---|
| por debajo del 10 % | ninguna | todos repetidos |
| del 10 al 20 % | primero las fuentes intensivas | los emisores más activos, y los emisores constantes de toda la hora, se retienen; el resto se repite |
| por encima del 20 % | total | todos descartados |

<a id="es-what-a-source-is"></a>

### Qué es una "fuente"

El repetidor no puede leer la mayoría de los paquetes (están cifrados), así que agrupa los floods según lo que muestra cada paquete:
la clave del emisor en los adverts y, si no, un hash corto de 1 byte del emisor o del canal más el primer repetidor por el que pasó
el flood. Cada grupo es una **fuente**. Las verás en `get pces.reserve.top` como, por ejemplo,
`Key:1F2E3D4C` (una clave de advert) o `Sndr:7C>F7` (emisor 7C, retransmitido primero por F7).

<a id="es-what-a-fair-share-is"></a>

### Qué es la parte equitativa

El límite de cada fuente es **el doble de la media de las demás fuentes** durante el último minuto.

Paso a paso, con cada flood ocupando 250 ms. En el último minuto se le pidió al repetidor que repitiera
floods sin ámbito de cinco fuentes:

| Fuente | Floods en el último minuto |
|---|---|
| A (un nodo atascado reenviando adverts) | 40 |
| B | 6 |
| C | 4 |
| D | 2 |
| E | 8 |

Toma A. Las *otras* cuatro enviaron 6, 4, 2 y 8: una media de 5. El doble es **10**. Así que A obtiene 10 de sus
40 floods repetidos, y 30 se descartan.

Toma E. Las demás enviaron 40, 6, 4 y 2: una media de 13. El doble es 26. E envió 8, muy por debajo: todos
repetidos. B, C y D también están por debajo de los suyos.

| Fuente | Las otras cuatro | Su media | × 2 = límite flexible | Resultado |
|---|---|---|---|---|
| A | 6, 4, 2, 8 | 5 | **10** | 10 de 40 repetidos |
| B | 40, 4, 2, 8 | 13.5 | 27 | los 6 repetidos |
| C | 40, 6, 2, 8 | 14 | 28 | los 4 repetidos |
| D | 40, 6, 4, 8 | 14.5 | 29 | los 2 repetidos |
| E | 40, 6, 4, 2 | 13 | 26 | los 8 repetidos |

Dos cosas a tener en cuenta:

- **Solo A se retiene.** El flooding de A sube las medias de las demás, así que los nodos normales están muy lejos
  de sus límites flexibles.
- **A no puede subir su propio límite enviando más**, porque sus propios floods no están en su media.

Dos reglas de seguridad:

- **Un mínimo.** Cada fuente puede usar siempre 1,5 s de tiempo de aire por minuto (es decir, un piso de 1500 ms), unos 6 floods cortos. Si las
  demás estuvieran casi en silencio, el doble de su media sería prácticamente 0. Por eso hace falta un piso. Así A sigue obteniendo 6
  de los 40 floods que pidió.
- **Sola, sin límite flexible.** Una fuente sin otras con las que compararse nunca se retiene. Hasta que se alcanza el límite estricto.

Los límites flexibles se cuentan en tiempo de aire y no en floods, porque un paquete largo cuesta varias veces lo que uno
corto. Y el minuto es deslizante: los floods de A vuelven a pasar a medida que los más antiguos salen de los últimos 60 segundos.

<a id="es-throttling-steady-senders-the-last-hour"></a>

### Emisores constantes: la última hora

Algunas fuentes nunca parecen intensivas en un minuto dado, pero hacen flooding toda la hora: un companion que se anuncia cada 95
segundos, o un bot que publica en un canal cada 50 segundos. Uno o dos floods por minuto quedan por debajo del límite
flexible, pero a lo largo de una hora suman una gran parte del canal. Por eso el repetidor también mira hacia atrás en
la **última hora**, en doce franjas de 5 minutos.

Una fuente es **persistente** cuando se cumplen ambas condiciones en la última hora:

- envió en al menos **9 de las 12** franjas (está presente casi todo el tiempo), y
- pidió al menos el **3 %** de todo el tiempo de aire sin ámbito que el repetidor oyó en esa hora.

En la etapa de fuentes intensivas primero, una fuente persistente queda limitada al **2 %** del tiempo de aire sin ámbito de la hora:
cuando lo que se le repitió en la hora llega a eso, sus floods se descartan hasta que las franjas más antiguas caducan.
Su límite flexible por minuto también sigue aplicándose.

Por qué ambas pruebas: un nodo activo que hace flooding durante diez minutos no está presente en 9 franjas, y un nodo que se reporta
una vez cada pocos minutos todo el día está presente pero muy lejos del 3 %. Solo se marcan los constantes e intensivos.
En una malla con unos 330 floods sin ámbito por hora, el 3 % son unos 10 floods por hora; el companion que
motivó esto se oyó 24 veces por hora.

La marca cuenta lo que la fuente **pidió**; el 2 % cuenta lo que se **repitió**. Así que retener una fuente
no le quita la marca: sigue siendo persistente mientras siga enviando.

El 2 % cuenta todo lo repetido en la hora, incluso mientras el canal estaba tranquilo y no se retenía nada.
Así que cuando sube la carga, una fuente persistente normalmente ya ha tenido más del 2 %, y sus floods se
descartan durante el resto del tramo concurrido, hasta que caducan sus franjas más antiguas. Ya tuvo su parte de la hora.

Está activado por defecto y solo actúa mientras la reserva está por encima de 0 y `pces.reserve.fair` está activado. Para desactivarlo:

```
set pces.reserve.throttle off
```

<a id="es-6-an-example"></a>

## 6. Un ejemplo

Configuras `pces.reserve 80`. El límite estricto está en el 20 %; el límite flexible de la etapa de fuentes intensivas primero empieza en el 10 %. La fuente A
envía mucho más que todos los demás; un nodo tranquilo Q envía de vez en cuando.

| Carga | Un flood sin ámbito de Q | Un flood sin ámbito de A | Cualquier flood con ámbito |
|---|---|---|---|
| 8 % | repetido | repetido (por debajo del 10 %: libre) | repetido |
| 14 % | repetido | **descartado**: A supera su parte equitativa | repetido |
| 26 % | **descartado**: pasado el límite estricto | **descartado**: pasado el límite estricto | repetido |

Con la carga del paso 2 (26 %), el repetidor está pasado el límite estricto: solo repite floods con ámbito. A medida que
el canal se calma por debajo del 20 %, los floods de Q vuelven; por debajo del 10 %, también vuelven los de A.

<a id="es-7-monitoring"></a>

## 7. Monitorización

**¿Está amenazada una reserva?** Las fuentes se cuentan incluso con la función de reserva desactivada, así que puedes mirar antes de configurarla:

```
get pces.reserve.top
> Sndr:AA>F7 10000/2750/2750ms Key:1F2E3D4C 2000/2000/6750ms Chan:11>44 1500/1500/7000ms
```

Las tres fuentes sin ámbito más activas del último minuto, cada una como **demanda / reenviado / límite flexible** en
milisegundos. `top` muestra solo estas tres; en este ejemplo el repetidor oyó además dos fuentes más tranquilas
(1 s cada una, no mostradas), 15,5 s en total. `Sndr:AA>F7` pidió 10 s; las otras cuatro pidieron 5,5 s, una media de 1,375 s, así que su límite flexible es
el doble, 2,75 s. Se le reenviaron exactamente 2,75 s: se está reteniendo. `Key:1F2E3D4C` y `Chan:11>44`
pidieron mucho menos que sus límites flexibles (las medias de las demás incluyen los 10 s de AA), así que obtuvieron todo
lo que pidieron.

**Quién hace flooding toda la hora.** `get pces.reserve.hour` lista las fuentes persistentes (hasta tres, primero la de mayor
parte). Como `top`, funciona incluso con la reserva en 0, así que puedes ver a quién se retendría:

```
get pces.reserve.hour
> held=212 Key:F0C9E7F4 11/12 10.1% 9300/1800ms Chan:D1>B5 10/12 6.9% 6300/1800ms
```

Cada una como **franjas activas de 12, parte del tiempo de aire sin ámbito de la hora, demanda / reenviado en la hora**
en ms. `Key:F0C9E7F4` envió en 11 de las últimas 12 franjas y pidió el 10.1 % de la hora; se repitieron 1.8 s de sus 9.3 s:
su 2 % de los 92 s de la hora. `held=212` cuenta los floods descartados por superar su parte de la hora desde el último
reinicio o `clear stats`. Una fuente solo aparece tras unos 45 minutos (9 franjas), así que dale una hora después
de un reinicio. `> held=0 none persistent in the last hour` significa que ninguna fuente cumple las condiciones.

**Qué se descartó.** `get pces.reserve.stats` cuenta desde el último reinicio o `clear stats`:

```
> reserve=80% fair=on pass_scoped=812 pass_unscoped=95 drop_heavy=37 drop_tx=0 drop_ch=212 airtime_saved=62250ms
```

- `pass_scoped` / `pass_unscoped`: floods que dejó pasar
- `drop_heavy=37`: floods sin ámbito descartados en la etapa del límite flexible de fuentes intensivas primero (los
  floods `held` de las fuentes persistentes también se cuentan aquí)
- `drop_tx` / `drop_ch`: floods sin ámbito descartados pasado el límite estricto, según qué cifra lo superó (`tx` la transmisión
  propia, `ch` el canal)
- `airtime_saved`: el tiempo de aire que todo eso le ahorró a este repetidor

<a id="es-8-scenarios-and-guidance"></a>

## 8. Escenarios y recomendaciones

- **Canal tranquilo (carga mayormente por debajo del 10 %):** déjalo en 0.
- **Códigos de región en uso, con tráfico externo o sin configurar que satura el canal:** `set pces.reserve 75` (fuentes
  intensivas desde el 12,5 %, todo flood sin ámbito pasado el 25 %).
- **Nadie cerca de ti configura una región:** todo es sin ámbito, así que pasado el límite estricto esto descartaría todos los
  floods. Déjalo desactivado, o usa un valor bajo como `50` (fuentes intensivas desde el 25 %, todo lo sin ámbito pasado el 50 %)
  para que actúe principalmente la etapa del límite flexible de fuentes intensivas.
- **Quieres solo el límite estricto, como en PCES v1.1.1:** `set pces.reserve.fair off`.
- **Un emisor constante que quieres dejar en paz** (una baliza de la que todos dependen): `set pces.reserve.throttle off`
  mantiene el límite flexible por minuto y quita solo la comprobación de la hora.
- **No estás seguro:** observa primero `get pces.reserve.load` y `get pces.reserve.top` durante una tarde-noche concurrida.

Para deshacerlo:

```
set pces.reserve 0
```

El ajuste entra en vigor de inmediato y se conserva entre reinicios. Los contadores (`pass_scoped`,
`drop_heavy`, `airtime_saved`...) empiezan desde cero después de cada reinicio.

<a id="es-9-what-this-cant-do"></a>

## 9. Lo que esto no puede hacer

- **Detener un flood en toda la malla.** Descartar un flood aquí solo ahorra tiempo de aire de este repetidor; los demás repetidores
  deciden por sí mismos.
- **Detener a un atacante deliberado.** Los hashes cortos de la mayoría de los paquetes no se pueden verificar, así que un emisor puede
  cambiarlos. La etapa de fuentes intensivas se ocupa de nodos averiados y demasiado activos.
- **Retener los floods con ámbito de un nodo demasiado activo.** Los floods con ámbito nunca se descartan aquí.
- **Ver todo el canal.** La carga cuenta lo que este repetidor decodifica. Un emplazamiento ruidoso, o las colisiones,
  hacen que el canal real esté más ocupado de lo que indican las cifras.
- **Ajustes medidos.** Los números de esta guía son aritmética, todavía no resultados de una malla concurrida.
  Las 9 de 12 franjas, el 3 % y el 2 % de la hora salen de reproducir 48 horas de tráfico de una estación, no de un
  repetidor en el aire. Se agradecen los informes sobre lo que funciona.

</details>

<a id="translation-fr"></a>

<details>
<summary><b>Français (traduction automatique)</b></summary>

<a id="fr-using-airtime-reserve-for-regions"></a>

# Utiliser la réserve de temps d'antenne pour les régions

<a id="fr-overview"></a>

## Présentation
Ce guide d'utilisation porte sur `pces.reserve`, le réglage PCES qui réserve du temps d'antenne au trafic à portée définie (régions)
et qui décide quels flood un répéteur cesse de répéter quand son canal devient chargé, afin de préserver cette
allocation. Le réglage est désactivé par défaut. L'activer n'émet rien sur l'air : il change seulement les flood 
que ce répéteur transmet.

Pourquoi est-ce nécessaire ? Filtrer les floods par hash d'expéditeur ou de canal est inefficace dans MeshCore. La
plupart des paquets chiffrés ne désignent leur expéditeur et leur destinataire que par le premier octet de la clé
publique. Un message de canal ne désigne son canal que par 1 octet du hash de la clé du canal. Et peu de paquets
portent une clé publique complète. L'ambiguïté des hashes est donc normale, et un tel filtrage risque d'écarter des
innocents.

C'est pourquoi la fonction `fairness` de la réserve utilise des « sources » plutôt que des identités. Elle regroupe les
floods par hash d'expéditeur plus premier relais, ou par clé lorsqu'il y en a une, et n'agit que selon la charge : un
groupe chargé cède le premier en cas de congestion, et aucun hash n'est jamais bloqué d'office.

La spécification complète se trouve ici : [airtime-reserve_protocol_spec.md](airtime-reserve_protocol_spec.md) ;

<a id="fr-1-what-a-repeater-does-with-a-flood"></a>

## 1. Ce qu'un répéteur fait d'un flood

Un *flood* est un paquet destiné à se propager dans tout le maillage : un advert, un message de canal, un message à un
nœud dont la route n'est pas encore connue. Chaque répéteur qui entend un nouveau flood le répète une fois, si bien qu'il se propage
de saut en saut.

Chaque répétition coûte du **temps d'antenne** : le temps pendant lequel la radio du répéteur émet. Un flood court aux
réglages courants aux États-Unis (SF7, 62,5 kHz) prend environ un quart de seconde. Une seule radio à portée peut
émettre à la fois sans que les paquets entrent en collision ; le temps d'antenne est donc la ressource limitée du canal.

MeshCore permet toujours à un répéteur de *ne pas* répéter un flood. D'autres répéteurs peuvent encore le transmettre, donc
abandonner un flood ici ne l'arrête pas partout ; cela empêche ce répéteur d'y consacrer du temps d'antenne.

<a id="fr-2-evaluate-how-busy-is-the-channel-read-the-load"></a>

## 2. Évaluer : quelle est la charge du canal ? Lire la charge

Avant de modifier quoi que ce soit, évaluez à quoi ressemble votre temps d'antenne local. Cela se fait avec cette commande CLI :

```
get pces.reserve.load
```

Une réponse typique :

```
> 1min_load_tx=4200/30000ms 1min_load_ch=15600/60000ms
```

Les deux chiffres portent sur la **dernière minute** :

- `1min_load_tx=4200/30000ms` : ce répéteur a émis pendant 4,2 s au cours de la dernière minute. Son allocation est de 30 s
  (avec le rapport cyclique par défaut de MeshCore de 50 %, un répéteur peut émettre jusqu'à la moitié du temps). Sa
  propre émission (TX) est donc à **14 %** de son allocation.
- `1min_load_ch=15600/60000ms` : sa propre émission plus les paquets qu'il a reçus et décodés ont totalisé 15,6 s sur les
  60 dernières secondes. Le canal, tel que ce répéteur l'entend, a donc été occupé **26 %** du temps.

L'utilisation `1min_load_tx` de 14 % se situe dans le rapport cyclique de 50 % sous lequel fonctionne ce répéteur. En revanche, l'utilisation `1min_load_ch` de 26 %
se rapporte au temps d'antenne total (notez que 60000ms = 1min, et 30000 en est 50 %).

La **charge** est la plus grande des deux : ici **26 %**. La suite de ce guide part de ce chiffre.

À partir de quand un canal est-il chargé ? Les nœuds LoRa ne s'attendent pas les uns les autres de façon ordonnée, donc les paquets commencent à entrer en collision
bien avant que le canal soit plein. Vers 20 à 30 % d'occupation, une part notable des paquets est déjà
perdue. En dessous de 10 %, il n'y a rien à gérer : laissez le réglage désactivé.

(Le chiffre `1min_load_ch` ne compte que les paquets que ce répéteur a pu décoder. Les collisions et les paquets trop
faibles pour être décodés ne comptent pas, donc le canal réel est un peu plus chargé que ce qu'il indique.) Une commande `load` fournit
des statistiques (rx/busy) qui distinguent le temps d'antenne décodé du temps non décodé.

<a id="fr-3-regions-giving-floods-a-scope"></a>

## 3. Régions : donner une portée aux flood

Les flood MeshCore peuvent porter un **code de région**, tel que `#us-nh`, défini par l'application et le dispositif compagnon de l'utilisateur final.
Un flood qui en a un est *à portée définie* ; un flood sans code est *sans portée*. Les nœuds qui n'ont pas défini de région, ainsi que les anciens
firmwares, envoient des flood sans portée. Et, même si un répéteur peut être configuré pour un code de région, le firmware de répéteur MeshCore
par défaut transmet malgré tout tous les flood. Les régions relèvent donc d'un choix volontaire des utilisateurs finaux. Et le trafic de flood baisse rarement,
même si elles sont mises en œuvre sur de nombreux répéteurs.

C'est cette lacune que la réserve de temps d'antenne vient combler. Un répéteur sait toujours distinguer les deux. Et, si ce
firmware respecte la règle établie de MeshCore de répéter le trafic sans portée, il ne le fera désormais que jusqu'au seuil 
que vous indiquez.

<a id="fr-4-airtime-reserve-the-setting-and-its-hard-limit"></a>

## 4. Réserve de temps d'antenne : le réglage et sa limite stricte

**Le principe :** quand le canal devient chargé, cesser de répéter les flood sans portée, afin que le trafic à portée définie continue
de passer.

**Le réglage** est la part du temps d'antenne à *garder libre* pour les flood à portée définie, en pourcentage :

```
set pces.reserve 80
```

signifie « garder 80 % libres ». La charge à laquelle il ne reste que ces 80 % de libres, 20 %, est **la limite stricte**. Au-delà de la
limite stricte, tout flood sans portée est abandonné. Les flood à portée définie ne sont jamais abandonnés.

| `pces.reserve` | la limite stricte |
|---|---|
| 0 | désactivée |
| 70 | 30 % |
| 80 | 20 % |
| 90 | 10 % |
| 100 | 0 % : aucun flood sans portée n'est jamais répété |

<a id="fr-5-fairness-the-busiest-senders-get-dropped-first"></a>

## 5. Équité : les émetteurs les plus actifs sont abandonnés en premier

Abandonner d'un coup tous les flood sans portée est brutal : souvent, le canal est chargé à cause d'un seul nœud qui envoie
bien trop de flood (un nœud qui s'annonce toutes les quelques minutes, une application bloquée dans ses nouvelles tentatives, un bot). Donc, avant
la limite stricte, la réserve abandonne d'abord uniquement ces gros émetteurs de flood.

À partir de **la moitié de la limite stricte** (10 % de charge avec `pces.reserve 80`), un flood sans portée est abandonné si sa **source**
a déjà été répétée au-delà de sa **juste part** au cours de la dernière minute. Les flood sans portée de tous les autres
sont encore répétés, jusqu'à la limite stricte.

Cette étape est activée par défaut. Pour n'avoir que la limite stricte (tout flood sans portée abandonné au-delà, rien
avant), désactivez-la :

```
set pces.reserve.fair off
```

Lorsqu'elle est activée, il y a une limite souple par source en plus de la limite stricte. Ainsi, à mesure que la charge monte, trois étapes :

| Charge (avec `pces.reserve 80`) | Limitation | Flood sans portée |
|---|---|---|
| moins de 10 % | aucune | tous répétés |
| 10 à 20 % | gros émetteurs d'abord | les émetteurs les plus actifs, et les émetteurs réguliers de toute l'heure, retenus ; le reste répété |
| plus de 20 % | totale | tous abandonnés |

<a id="fr-what-a-source-is"></a>

### Ce qu'est une « source »

Le répéteur ne peut pas lire la plupart des paquets (ils sont chiffrés), il regroupe donc les flood selon ce que montre chaque paquet :
la clé de l'émetteur pour les adverts, sinon un court hash d'émetteur ou de canal d'un octet plus le premier répéteur par lequel le flood
est passé. Chaque groupe est une **source**. Vous les verrez dans `get pces.reserve.top` sous la forme, par exemple,
`Key:1F2E3D4C` (une clé d'advert) ou `Sndr:7C>F7` (émetteur 7C, relayé d'abord par F7).

<a id="fr-what-a-fair-share-is"></a>

### Ce qu'est une juste part

La limite de chaque source est **le double de la moyenne des autres sources** sur la dernière minute.

Pas à pas, avec chaque flood prenant 250 ms. Au cours de la dernière minute, on a demandé au répéteur de répéter
des flood sans portée provenant de cinq sources :

| Source | Flood au cours de la dernière minute |
|---|---|
| A (un nœud bloqué qui se réannonce sans cesse) | 40 |
| B | 6 |
| C | 4 |
| D | 2 |
| E | 8 |

Prenons A. Les quatre *autres* ont envoyé 6, 4, 2 et 8 : une moyenne de 5. Le double fait **10**. A obtient donc la répétition de 10 de ses
40 flood, et 30 sont abandonnés.

Prenons E. Les autres ont envoyé 40, 6, 4 et 2 : une moyenne de 13. Le double fait 26. E en a envoyé 8, bien en dessous : tous
répétés. B, C et D sont aussi sous la leur.

| Source | Les quatre autres | Leur moyenne | × 2 = limite souple | Résultat |
|---|---|---|---|---|
| A | 6, 4, 2, 8 | 5 | **10** | 10 sur 40 répétés |
| B | 40, 4, 2, 8 | 13,5 | 27 | les 6 répétés |
| C | 40, 6, 2, 8 | 14 | 28 | les 4 répétés |
| D | 40, 6, 4, 8 | 14,5 | 29 | les 2 répétés |
| E | 40, 6, 4, 2 | 13 | 26 | les 8 répétés |

Deux choses à remarquer :

- **Seul A est retenu.** Les flood de A font monter les moyennes des autres, donc les nœuds ordinaires sont loin
  de leurs limites souples.
- **A ne peut pas relever sa propre limite en envoyant davantage**, car ses propres flood n'entrent pas dans sa moyenne.

Deux règles de sécurité :

- **Un minimum.** Chaque source peut toujours utiliser 1,5 s de temps d'antenne par minute (c'est-à-dire un plancher de 1500 ms), soit environ 6 flood courts. Si les
  autres étaient presque silencieuses, le double de leur moyenne serait pratiquement 0. Il faut donc un plancher. Ainsi A obtient tout de même 6
  des 40 flood qu'il a demandés.
- **Seule, pas de limite souple.** Une source sans autre source à laquelle se comparer n'est jamais retenue. Jusqu'à ce que la limite stricte soit atteinte.

Les limites souples se comptent en temps d'antenne plutôt qu'en flood, car un paquet long coûte plusieurs fois un paquet
court. Et la minute est glissante : les flood de A passent de nouveau à mesure que les plus anciens sortent des 60 dernières secondes.

<a id="fr-throttling-steady-senders-the-last-hour"></a>

### Émetteurs réguliers : la dernière heure

Certaines sources ne paraissent jamais grosses sur une minute donnée, mais font du flood toute l'heure : un companion qui s'annonce toutes
les 95 secondes, ou un bot qui publie sur un canal toutes les 50 secondes. Un ou deux flood par minute restent sous la limite
souple, mais sur une heure ils finissent par représenter une grande part du canal. Le répéteur regarde donc aussi la
**dernière heure**, en douze créneaux de 5 minutes.

Une source est **persistante** quand les deux conditions sont vraies sur la dernière heure :

- elle a émis dans au moins **9 des 12** créneaux (elle est là presque tout le temps), et
- elle a demandé au moins **3 %** de tout le temps d'antenne sans portée que le répéteur a entendu dans cette heure.

À l'étape « gros émetteurs d'abord », une source persistante est limitée à **2 %** du temps d'antenne sans portée de l'heure :
dès que ce qui a été répété pour elle sur l'heure atteint ce seuil, ses flood sont abandonnés jusqu'à ce que les créneaux plus anciens expirent.
Sa limite souple par minute s'applique toujours aussi.

Pourquoi les deux tests : un nœud actif qui fait du flood pendant dix minutes n'est pas présent dans 9 créneaux, et un nœud qui se signale
une fois toutes les quelques minutes toute la journée est présent mais loin des 3 %. Seuls les réguliers et gros sont signalés.
Sur un maillage d'environ 330 flood sans portée par heure, 3 % font environ 10 flood par heure ; le companion qui
a motivé cela était entendu 24 fois par heure.

Le signalement compte ce que la source a **demandé** ; les 2 % comptent ce qui a été **répété**. Retenir une source
ne la désignale donc pas : elle reste persistante tant qu'elle continue d'émettre.

Les 2 % comptent tout ce qui a été répété dans l'heure, y compris quand le canal était calme et que rien n'était retenu.
Donc quand la charge monte, une source persistante a généralement déjà eu plus de 2 %, et ses flood sont
abandonnés pour le reste de la période chargée, jusqu'à ce que ses créneaux plus anciens expirent. Elle a eu sa part de l'heure.

C'est activé par défaut et n'agit que lorsque la réserve est au-dessus de 0 et que `pces.reserve.fair` est activé. Pour le désactiver :

```
set pces.reserve.throttle off
```

<a id="fr-6-an-example"></a>

## 6. Un exemple

Vous réglez `pces.reserve 80`. La limite stricte est à 20 %, la limite souple de l'étape « gros émetteurs d'abord » commence à 10 %. La source A
envoie bien plus que tous les autres ; un nœud discret Q envoie de temps en temps.

| Charge | Un flood sans portée de Q | Un flood sans portée de A | Tout flood à portée définie |
|---|---|---|---|
| 8 % | répété | répété (sous 10 % : libre) | répété |
| 14 % | répété | **abandonné** : A dépasse sa juste part | répété |
| 26 % | **abandonné** : au-delà de la limite stricte | **abandonné** : au-delà de la limite stricte | répété |

Avec la charge de l'étape 2 (26 %), le répéteur est au-delà de la limite stricte : il ne répète que les flood à portée définie. À mesure que
le canal se calme sous 20 %, les flood de Q reviennent ; sous 10 %, ceux de A reviennent aussi.

<a id="fr-7-monitoring"></a>

## 7. Surveillance

**Une réserve est-elle menacée ?** Les sources sont comptées même lorsque la fonction de réserve est désactivée, vous pouvez donc regarder avant de la régler :

```
get pces.reserve.top
> Sndr:AA>F7 10000/2750/2750ms Key:1F2E3D4C 2000/2000/6750ms Chan:11>44 1500/1500/7000ms
```

Les trois sources sans portée les plus actives de la dernière minute, chacune sous la forme **demande / transmis / limite souple** en
millisecondes. `top` n'affiche que ces trois ; dans cet exemple, le répéteur a aussi entendu deux sources plus calmes
(1 s chacune, non affichées), 15,5 s au total. `Sndr:AA>F7` a demandé 10 s ; les quatre autres ont demandé 5,5 s, une moyenne de 1,375 s, donc sa limite souple en est
le double, 2,75 s. Elle a été transmise exactement 2,75 s : elle est retenue. `Key:1F2E3D4C` et `Chan:11>44`
ont demandé bien moins que leurs limites souples (les moyennes des autres incluent les 10 s de AA), elles ont donc obtenu tout
ce qu'elles demandaient.

**Qui fait du flood toute l'heure.** `get pces.reserve.hour` liste les sources persistantes (jusqu'à trois, la plus grande
part d'abord). Comme `top`, il fonctionne même avec la réserve à 0, ce qui permet de voir qui serait retenu :

```
get pces.reserve.hour
> held=212 Key:F0C9E7F4 11/12 10.1% 9300/1800ms Chan:D1>B5 10/12 6.9% 6300/1800ms
```

Chacune sous la forme **créneaux actifs sur 12, part du temps d'antenne sans portée de l'heure, demande / transmis sur l'heure**
en ms. `Key:F0C9E7F4` a émis dans 11 des 12 derniers créneaux et a demandé 10.1 % de l'heure ; 1.8 s de ses 9.3 s
ont été répétées : ses 2 % des 92 s de l'heure. `held=212` compte les flood abandonnés pour dépassement de leur part de l'heure depuis le dernier
redémarrage ou `clear stats`. Une source n'apparaît qu'après environ 45 minutes (9 créneaux), donc laissez passer une heure après
un redémarrage. `> held=0 none persistent in the last hour` signifie qu'aucune source ne remplit les conditions.

**Ce qui a été abandonné.** `get pces.reserve.stats` compte depuis le dernier redémarrage ou `clear stats` :

```
> reserve=80% fair=on pass_scoped=812 pass_unscoped=95 drop_heavy=37 drop_tx=0 drop_ch=212 airtime_saved=62250ms
```

- `pass_scoped` / `pass_unscoped` : les flood qu'il a laissés passer
- `drop_heavy=37` : flood sans portée abandonnés à l'étape de limite souple « gros émetteurs d'abord » (les
  flood `held` des sources persistantes sont aussi comptés ici)
- `drop_tx` / `drop_ch` : flood sans portée abandonnés au-delà de la limite stricte, selon le chiffre qui l'a franchie (`tx` sa propre
  émission, `ch` le canal)
- `airtime_saved` : le temps d'antenne que tout cela a économisé à ce répéteur

<a id="fr-8-scenarios-and-guidance"></a>

## 8. Scénarios et conseils

- **Canal calme (charge surtout sous 10 %) :** laissez-le à 0.
- **Codes de région en usage, trafic extérieur ou non configuré qui afflue :** `set pces.reserve 75` (gros
  émetteurs à partir de 12,5 %, tout flood sans portée au-delà de 25 %).
- **Personne autour de vous ne définit de région :** tout est sans portée, donc au-delà de la limite stricte, cela abandonnerait tous les
  flood. Laissez-le désactivé, ou utilisez une valeur basse comme `50` (gros émetteurs à partir de 25 %, tout flood sans portée au-delà de 50 %)
  pour que ce soit surtout l'étape de limite souple des gros émetteurs qui agisse.
- **Vous ne voulez que la limite stricte, comme dans PCES v1.1.1 :** `set pces.reserve.fair off`.
- **Un émetteur régulier que vous voulez laisser tranquille** (une balise dont tout le monde dépend) : `set pces.reserve.throttle off`
  garde la limite souple par minute et supprime seulement le contrôle sur l'heure.
- **En cas de doute :** observez d'abord `get pces.reserve.load` et `get pces.reserve.top` pendant une soirée chargée.

Pour annuler :

```
set pces.reserve 0
```

Le réglage prend effet immédiatement et est conservé après les redémarrages. Les compteurs (`pass_scoped`,
`drop_heavy`, `airtime_saved`...) repartent de zéro après chaque redémarrage.

<a id="fr-9-what-this-cant-do"></a>

## 9. Ce que cela ne peut pas faire

- **Arrêter un flood dans tout le maillage.** Abandonner un flood ici n'économise que le temps d'antenne de ce répéteur ; les autres répéteurs
  décident par eux-mêmes.
- **Arrêter un attaquant délibéré.** Les hash courts de la plupart des paquets ne peuvent pas être vérifiés, donc un émetteur peut
  les changer. L'étape des gros émetteurs traite les nœuds défaillants et bavards.
- **Retenir les flood à portée définie d'un nœud bavard.** Les flood à portée définie ne sont jamais abandonnés ici.
- **Voir l'ensemble du canal.** La charge compte ce que ce répéteur décode. Un site bruyant, ou des collisions,
  rendent le canal réel plus chargé que ne l'indiquent les chiffres.
- **Des réglages mesurés.** Les chiffres de ce guide sont de l'arithmétique, pas encore des résultats issus d'un maillage chargé.
  Les 9 créneaux sur 12, les 3 % et les 2 % de l'heure viennent de la relecture de 48 heures de trafic d'une station, pas d'un
  répéteur en service. Les retours sur ce qui fonctionne sont les bienvenus.

</details>

<a id="translation-de"></a>

<details>
<summary><b>Deutsch (maschinelle Übersetzung)</b></summary>

<a id="de-using-airtime-reserve-for-regions"></a>

# Airtime-Reserve für Regionen nutzen

<a id="de-overview"></a>

## Überblick
Dies ist eine Anleitung für `pces.reserve`, die PCES-Einstellung, die Sendezeit für Traffic mit Scope (Regionen) reserviert
und entscheidet, welche Floods ein Repeater nicht mehr wiederholt, wenn sein Kanal ausgelastet ist, um diese
Zuteilung zu erhalten. Die Einstellung ist standardmäßig aus. Wenn du sie einschaltest, wird nichts gesendet: Sie ändert nur, welche Floods
dieser Repeater weitergibt.

Warum ist das nötig? Floods nach einem Absender- oder Kanal-Hash zu filtern, ist in MeshCore wirkungslos. Die meisten
verschlüsselten Pakete nennen Absender und Empfänger nur über das erste Byte des öffentlichen Schlüssels. Eine
Kanalnachricht nennt ihren Kanal nur über 1 Byte des Hashs des Kanalschlüssels. Und nur wenige Pakete tragen einen
vollständigen öffentlichen Schlüssel. Mehrdeutige Hashes sind deshalb normal, und ein solcher Filter trifft leicht
Unbeteiligte.

Deshalb arbeitet die Funktion `fairness` der Reserve mit „Quellen“ statt mit Identitäten. Sie gruppiert Floods nach
Absender-Hash plus erstem Relay oder, wo vorhanden, nach Schlüssel und handelt nur nach Last: Eine stark belastende
Gruppe weicht bei Überlastung zuerst, und kein Hash wird jemals pauschal gesperrt.

Die vollständige Spezifikation findest du hier: [airtime-reserve_protocol_spec.md](airtime-reserve_protocol_spec.md);

<a id="de-1-what-a-repeater-does-with-a-flood"></a>

## 1. Was ein Repeater mit einem Flood macht

Ein *Flood* ist ein Paket, das sich über das Mesh ausbreiten soll: ein Advert, eine Kanalnachricht, eine Nachricht an einen
Knoten, dessen Route noch nicht bekannt ist. Jeder Repeater, der einen neuen Flood hört, wiederholt ihn einmal, sodass er sich
Hop für Hop ausbreitet.

Jede Wiederholung kostet **Sendezeit**: die Zeit, in der das Funkmodul des Repeaters sendet. Ein kurzer Flood bei den
in den USA üblichen Einstellungen (SF7, 62,5 kHz) dauert etwa eine Viertelsekunde. Nur ein Funkgerät in Reichweite kann
gleichzeitig senden, ohne dass die Pakete kollidieren, daher ist Sendezeit die begrenzte Ressource des Kanals.

MeshCore erlaubt einem Repeater immer, einen Flood *nicht* zu wiederholen. Andere Repeater können ihn trotzdem weitergeben, daher
stoppt das Verwerfen eines Floods hier ihn nicht überall; es verhindert nur, dass dieser Repeater Sendezeit dafür aufwendet.

<a id="de-2-evaluate-how-busy-is-the-channel-read-the-load"></a>

## 2. Bewerten: Wie ausgelastet ist der Kanal? Lies die Last ab

Bevor du etwas änderst, verschaff dir ein Bild davon, wie deine lokale Sendezeit aussieht. Das geht mit diesem CLI-Befehl:

```
get pces.reserve.load
```

Eine typische Antwort:

```
> 1min_load_tx=4200/30000ms 1min_load_ch=15600/60000ms
```

Beide Werte beziehen sich auf die **letzte Minute**:

- `1min_load_tx=4200/30000ms`: Dieser Repeater hat in der letzten Minute 4,2 s lang gesendet. Sein Kontingent beträgt 30 s
  (mit dem Standard-Duty-Cycle von MeshCore von 50 % darf ein Repeater bis zur Hälfte der Zeit senden). Sein
  eigenes TX liegt also bei **14 %** seines Kontingents.
- `1min_load_ch=15600/60000ms`: Sein eigenes TX plus die Pakete, die er empfangen und dekodiert hat, ergaben 15,6 s der letzten
  60 s. Der Kanal war also, so wie dieser Repeater ihn hört, **26 %** der Zeit belegt.

Die `1min_load_tx`-Nutzung von 14 % bezieht sich auf den Duty-Cycle von 50 %, mit dem dieser Repeater läuft. Die `1min_load_ch`-Nutzung von 26 % dagegen
bezieht sich auf die gesamte Sendezeit (beachte: 60000ms = 1 min, und 30000 sind 50 % davon).

Die **Last** ist der größere der beiden Werte: hier **26 %**. Der Rest dieser Anleitung geht von ihr aus.

Wie ausgelastet ist ausgelastet? LoRa-Knoten warten nicht geordnet aufeinander, daher beginnen Pakete zu kollidieren,
lange bevor der Kanal voll ist. Bei etwa 20 bis 30 % Auslastung geht bereits ein merklicher Anteil der Pakete
verloren. Unter 10 % gibt es nichts zu regeln: Lass die Einstellung aus.

(Der Wert `1min_load_ch` zählt nur Pakete, die dieser Repeater dekodieren konnte. Kollisionen und Pakete, die zu
schwach zum Dekodieren sind, zählen nicht, daher ist der echte Kanal etwas stärker ausgelastet, als der Wert angibt.) Ein `load`-Befehl liefert
Statistiken (rx/busy), die dekodierte und nicht dekodierte Sendezeit aufschlüsseln.

<a id="de-3-regions-giving-floods-a-scope"></a>

## 3. Regionen: Floods einen Scope geben

MeshCore-Floods können einen **Regionscode** tragen, etwa `#us-nh`, der von der App und dem Companion-Gerät des Endnutzers gesetzt wird.
Ein Flood mit einem solchen Code hat einen *Scope*; ein Flood ohne ihn ist *ohne Scope*. Knoten, die keine Region gesetzt haben, und ältere
Firmware senden Floods ohne Scope. Und auch wenn ein Repeater für einen Regionscode konfiguriert werden kann, leitet die Standard-MeshCore-Repeater-Firmware
trotzdem alle Floods weiter. Dadurch sind Regionen für Endnutzer freiwillig. Und der Flood-Traffic geht selten
zurück, selbst wenn sie auf vielen Repeatern eingerichtet sind.

Genau diese Lücke füllt Airtime Reserve. Ein Repeater kann die beiden immer unterscheiden. Und auch wenn diese
Firmware die geltende MeshCore-Regel befolgt, Traffic ohne Scope zu fluten, tut sie das jetzt nur noch bis zu dem Punkt,
den du festlegst.

<a id="de-4-airtime-reserve-the-setting-and-its-hard-limit"></a>

## 4. Airtime Reserve: die Einstellung und ihre harte Grenze

**Die Idee:** Wenn der Kanal ausgelastet ist, werden Floods ohne Scope nicht mehr wiederholt, damit Traffic mit Scope weiterhin
durchkommt.

**Die Einstellung** ist der Anteil der Sendezeit, der für Floods mit Scope *frei gehalten* werden soll, in Prozent:

```
set pces.reserve 80
```

bedeutet „80 % frei halten“. Die Last, bei der nur noch diese 80 % frei sind, also 20 %, ist **die harte Grenze**. Jenseits der
harten Grenze wird jeder Flood ohne Scope verworfen. Floods mit Scope werden nie verworfen.

| `pces.reserve` | die harte Grenze |
|---|---|
| 0 | aus |
| 70 | 30 % |
| 80 | 20 % |
| 90 | 10 % |
| 100 | 0 %: kein Flood ohne Scope wird jemals wiederholt |

<a id="de-5-fairness-the-busiest-senders-get-dropped-first"></a>

## 5. Fairness: Die aktivsten Absender werden zuerst verworfen

Jeden Flood ohne Scope auf einmal zu verwerfen, ist grob: Oft ist der Kanal ausgelastet, weil ein einzelner Knoten
viel zu viele Floods sendet (ein Knoten, der alle paar Minuten ein Advert schickt, eine App, die in Wiederholungsversuchen festhängt, ein Bot). Deshalb
verwirft die Reserve vor der harten Grenze zuerst nur diese Vielflooder.

Ab **der halben harten Grenze** (10 % Last bei `pces.reserve 80`) wird ein Flood ohne Scope verworfen, wenn seine **Quelle**
in der letzten Minute bereits mehr als ihren **fairen Anteil** wiederholt bekommen hat. Die Floods ohne Scope aller anderen
werden weiterhin wiederholt, bis zur harten Grenze.

Diese Stufe ist standardmäßig an. Wenn du nur die harte Grenze haben willst (jenseits davon wird jeder Flood ohne Scope verworfen, vorher
nichts), schalte sie aus:

```
set pces.reserve.fair off
```

Ist sie an, gibt es zusätzlich zur harten Grenze eine weiche Grenze pro Quelle. Mit steigender Last also drei Stufen:

| Last (bei `pces.reserve 80`) | Drosselung | Floods ohne Scope |
|---|---|---|
| unter 10 % | keine | alle wiederholt |
| 10 bis 20 % | aktive Quellen zuerst | die aktivsten Absender und stetige Absender der ganzen Stunde zurückgehalten; der Rest wiederholt |
| über 20 % | vollständig | alle verworfen |

<a id="de-what-a-source-is"></a>

### Was eine „Quelle“ ist

Der Repeater kann die meisten Pakete nicht lesen (sie sind verschlüsselt), daher gruppiert er Floods nach dem, was jedes Paket zeigt:
dem Schlüssel des Absenders bei Adverts, sonst einem kurzen 1-Byte-Absender- oder Kanal-Hash plus dem ersten Repeater, den der Flood
durchlaufen hat. Jede Gruppe ist eine **Quelle**. Du siehst sie in `get pces.reserve.top` zum Beispiel als
`Key:1F2E3D4C` (ein Advert-Schlüssel) oder `Sndr:7C>F7` (Absender 7C, zuerst weitergeleitet von F7).

<a id="de-what-a-fair-share-is"></a>

### Was ein fairer Anteil ist

Die Grenze jeder Quelle liegt beim **Doppelten des Durchschnitts der anderen Quellen** über die letzte Minute.

Schritt für Schritt, wobei jeder Flood 250 ms dauert. In der letzten Minute sollte der Repeater
Floods ohne Scope von fünf Quellen wiederholen:

| Quelle | Floods in der letzten Minute |
|---|---|
| A (ein Knoten, der in wiederholten Adverts festhängt) | 40 |
| B | 6 |
| C | 4 |
| D | 2 |
| E | 8 |

Nimm A. Die *anderen* vier haben 6, 4, 2 und 8 gesendet: im Durchschnitt 5. Das Doppelte davon ist **10**. A bekommt also 10 seiner
40 Floods wiederholt, und 30 werden verworfen.

Nimm E. Die anderen haben 40, 6, 4 und 2 gesendet: im Durchschnitt 13. Das Doppelte davon ist 26. E hat 8 gesendet, deutlich darunter: alle
wiederholt. B, C und D liegen ebenfalls unter ihren Grenzen.

| Quelle | Die anderen vier | Ihr Durchschnitt | × 2 = weiche Grenze | Ergebnis |
|---|---|---|---|---|
| A | 6, 4, 2, 8 | 5 | **10** | 10 von 40 wiederholt |
| B | 40, 4, 2, 8 | 13,5 | 27 | alle 6 wiederholt |
| C | 40, 6, 2, 8 | 14 | 28 | alle 4 wiederholt |
| D | 40, 6, 4, 8 | 14,5 | 29 | alle 2 wiederholt |
| E | 40, 6, 4, 2 | 13 | 26 | alle 8 wiederholt |

Zwei Dinge fallen auf:

- **Nur A wird zurückgehalten.** As Flooding hebt die Durchschnitte der anderen an, daher sind normale Knoten weit von
  ihren weichen Grenzen entfernt.
- **A kann seine eigene Grenze nicht anheben, indem es mehr sendet**, weil seine eigenen Floods nicht in seinen Durchschnitt eingehen.

Zwei Sicherheitsregeln:

- **Ein Minimum.** Jede Quelle darf immer 1,5 s Sendezeit pro Minute nutzen (also eine Untergrenze von 1500 ms), etwa 6 kurze Floods. Wären die
  anderen fast still, läge das Doppelte ihres Durchschnitts praktisch bei 0. Deshalb braucht es eine Untergrenze. So bekommt A trotzdem 6
  der 40 Floods, die es angefordert hat.
- **Allein, keine weiche Grenze.** Eine Quelle ohne andere zum Vergleich wird nie zurückgehalten. Bis die harte Grenze erreicht ist.

Die weichen Grenzen werden in Sendezeit statt in Floods gezählt, weil ein langes Paket ein Mehrfaches eines kurzen
kostet. Und die Minute gleitet: As Floods kommen wieder durch, sobald seine älteren aus den letzten 60 Sekunden herausfallen.

<a id="de-throttling-steady-senders-the-last-hour"></a>

### Stetige Absender: die letzte Stunde

Manche Quellen wirken in keiner einzelnen Minute aktiv, fluten aber die ganze Stunde: ein Companion, der alle 95
Sekunden ein Advert sendet, oder ein Bot, der alle 50 Sekunden in einen Kanal postet. Ein oder zwei Floods pro Minute bleiben unter der weichen
Grenze, ergeben über eine Stunde aber einen großen Anteil des Kanals. Deshalb schaut der Repeater auch auf die
**letzte Stunde**, in zwölf 5-Minuten-Slots.

Eine Quelle ist **beständig**, wenn über die letzte Stunde beides zutrifft:

- sie hat in mindestens **9 der 12** Slots gesendet (sie ist fast die ganze Zeit da), und
- sie hat mindestens **3 %** der gesamten Sendezeit ohne Scope angefordert, die der Repeater in dieser Stunde gehört hat.

In der Stufe „aktive Quellen zuerst“ wird eine beständige Quelle auf **2 %** der Sendezeit ohne Scope der Stunde begrenzt:
Sobald das, was für sie über die Stunde wiederholt wurde, das erreicht, werden ihre Floods verworfen, bis ältere Slots herausfallen.
Ihre weiche Grenze pro Minute gilt weiterhin auch.

Warum beide Tests: Ein aktiver Knoten, der zehn Minuten lang flutet, ist nicht in 9 Slots vertreten, und ein Knoten, der sich den ganzen Tag
alle paar Minuten meldet, ist zwar vertreten, aber weit unter 3 %. Nur die stetigen, aktiven werden markiert.
In einem Mesh mit etwa 330 Floods ohne Scope pro Stunde sind 3 % etwa 10 Floods pro Stunde; der Companion, der
der Anlass dafür war, wurde 24-mal pro Stunde gehört.

Die Markierung zählt, was die Quelle **angefordert** hat; die 2 % zählen, was **wiederholt** wurde. Eine Quelle zurückzuhalten
hebt die Markierung also nicht auf: Sie bleibt beständig, solange sie weiter sendet.

Die 2 % zählen alles, was in der Stunde wiederholt wurde, auch während der Kanal ruhig war und nichts zurückgehalten wurde.
Steigt die Last, hatte eine beständige Quelle daher meist schon mehr als 2 %, und ihre Floods werden für den Rest
der ausgelasteten Phase verworfen, bis ihre älteren Slots herausfallen. Sie hatte ihren Anteil an der Stunde.

Das ist standardmäßig an und wirkt nur, solange die Reserve über 0 liegt und `pces.reserve.fair` an ist. Zum Ausschalten:

```
set pces.reserve.throttle off
```

<a id="de-6-an-example"></a>

## 6. Ein Beispiel

Du setzt `pces.reserve 80`. Die harte Grenze liegt bei 20 %, die weiche Grenze der Stufe „aktive Quellen zuerst“ beginnt bei 10 %. Quelle A
sendet weit mehr als alle anderen; ein ruhiger Knoten Q sendet ab und zu.

| Last | Ein Flood ohne Scope von Q | Ein Flood ohne Scope von A | Jeder Flood mit Scope |
|---|---|---|---|
| 8 % | wiederholt | wiederholt (unter 10 %: frei) | wiederholt |
| 14 % | wiederholt | **verworfen**: A liegt über seinem fairen Anteil | wiederholt |
| 26 % | **verworfen**: jenseits der harten Grenze | **verworfen**: jenseits der harten Grenze | wiederholt |

Mit der Last aus Schritt 2 (26 %) liegt der Repeater jenseits der harten Grenze: Er wiederholt nur noch Floods mit Scope. Wenn
der Kanal unter 20 % zur Ruhe kommt, kommen Qs Floods zurück; unter 10 % auch die von A.

<a id="de-7-monitoring"></a>

## 7. Überwachung

**Ist eine Reserve gefährdet?** Quellen werden auch bei ausgeschalteter Reserve-Funktion gezählt, sodass du nachsehen kannst, bevor du sie setzt:

```
get pces.reserve.top
> Sndr:AA>F7 10000/2750/2750ms Key:1F2E3D4C 2000/2000/6750ms Chan:11>44 1500/1500/7000ms
```

Die drei aktivsten Quellen ohne Scope in der letzten Minute, jeweils als **Bedarf / weitergeleitet / weiche Grenze** in
Millisekunden. `top` zeigt nur diese drei; in diesem Beispiel hörte der Repeater außerdem zwei ruhigere Quellen
(je 1 s, nicht angezeigt), insgesamt 15,5 s.
`Sndr:AA>F7` forderte 10 s an; die anderen vier forderten 5,5 s an, im Durchschnitt 1,375 s, also liegt seine weiche Grenze beim
Doppelten davon, 2,75 s. Es wurden genau 2,75 s weitergeleitet: Die Quelle wird zurückgehalten. `Key:1F2E3D4C` und `Chan:11>44`
forderten weit weniger als ihre weichen Grenzen an (die Durchschnitte der anderen enthalten die 10 s von AA), daher bekamen sie alles,
was sie angefordert hatten.

**Wer die ganze Stunde flutet.** `get pces.reserve.hour` listet die beständigen Quellen (bis zu drei, größter
Anteil zuerst). Wie `top` funktioniert es auch mit der Reserve auf 0, sodass du sehen kannst, wer zurückgehalten würde:

```
get pces.reserve.hour
> held=212 Key:F0C9E7F4 11/12 10.1% 9300/1800ms Chan:D1>B5 10/12 6.9% 6300/1800ms
```

Jeweils als **aktive Slots von 12, Anteil an der Sendezeit ohne Scope der Stunde, Bedarf / weitergeleitet über die Stunde**
in ms. `Key:F0C9E7F4` hat in 11 der letzten 12 Slots gesendet und 10.1 % der Stunde angefordert; 1.8 s seiner 9.3 s
wurden wiederholt: seine 2 % der 92 s der Stunde. `held=212` zählt die Floods, die seit dem letzten Neustart oder `clear stats`
verworfen wurden, weil sie über ihrem Anteil an der Stunde lagen. Eine Quelle erscheint erst nach etwa 45 Minuten (9 Slots), also gib ihr nach
einem Neustart eine Stunde. `> held=0 none persistent in the last hour` bedeutet, dass keine Quelle die Bedingungen erfüllt.

**Was verworfen wurde.** `get pces.reserve.stats` zählt seit dem letzten Neustart oder `clear stats`:

```
> reserve=80% fair=on pass_scoped=812 pass_unscoped=95 drop_heavy=37 drop_tx=0 drop_ch=212 airtime_saved=62250ms
```

- `pass_scoped` / `pass_unscoped`: Floods, die durchgelassen wurden
- `drop_heavy=37`: Floods ohne Scope, die in der Stufe der weichen Grenze „aktive Quellen zuerst“ verworfen wurden (die
  `held`-Floods der beständigen Quellen werden ebenfalls hier gezählt)
- `drop_tx` / `drop_ch`: Floods ohne Scope, die jenseits der harten Grenze verworfen wurden, nach dem Wert, der sie überschritten hat (`tx` eigenes
  Senden, `ch` der Kanal)
- `airtime_saved`: die Sendezeit, die all das diesem Repeater erspart hat

<a id="de-8-scenarios-and-guidance"></a>

## 8. Szenarien und Empfehlungen

- **Ruhiger Kanal (Last meist unter 10 %):** Lass es bei 0.
- **Regionscodes in Gebrauch, fremder oder nicht konfigurierter Traffic drängt herein:** `set pces.reserve 75` (aktive
  Quellen ab 12,5 %, jeder Flood ohne Scope jenseits von 25 %).
- **Niemand in deiner Nähe setzt eine Region:** Alles ist ohne Scope, daher würde das jenseits der harten Grenze jeden
  Flood verwerfen. Lass es aus oder nimm einen niedrigen Wert wie `50` (aktive Quellen ab 25 %, alle ohne Scope jenseits von 50 %),
  sodass hauptsächlich die Stufe der weichen Grenze für aktive Quellen greift.
- **Du willst nur die harte Grenze, wie in PCES v1.1.1:** `set pces.reserve.fair off`.
- **Ein stetiger Absender, den du in Ruhe lassen willst** (eine Bake, auf die sich alle verlassen): `set pces.reserve.throttle off`
  behält die weiche Grenze pro Minute und entfernt nur die Prüfung über die Stunde.
- **Unsicher:** Beobachte zuerst `get pces.reserve.load` und `get pces.reserve.top` über einen geschäftigen Abend.

Zum Rückgängigmachen:

```
set pces.reserve 0
```

Die Einstellung wirkt sofort und bleibt über Neustarts erhalten. Die Zähler (`pass_scoped`,
`drop_heavy`, `airtime_saved`...) beginnen nach jedem Neustart bei null.

<a id="de-9-what-this-cant-do"></a>

## 9. Was das nicht kann

- **Einen Flood im ganzen Mesh stoppen.** Einen Flood hier zu verwerfen, spart nur die Sendezeit dieses Repeaters; andere Repeater
  entscheiden selbst.
- **Einen gezielten Angreifer stoppen.** Die kurzen Hashes in den meisten Paketen lassen sich nicht prüfen, daher kann ein Absender
  sie ändern. Die Stufe für aktive Quellen kümmert sich um defekte und gesprächige Knoten.
- **Die Floods mit Scope eines gesprächigen Knotens zurückhalten.** Floods mit Scope werden hier nie verworfen.
- **Den ganzen Kanal sehen.** Die Last zählt, was dieser Repeater dekodiert. Ein verrauschter Standort oder Kollisionen
  machen den echten Kanal stärker ausgelastet, als die Werte angeben.
- **Gemessene Einstellungen.** Die Zahlen in dieser Anleitung sind Rechenwerte, noch keine Ergebnisse aus einem ausgelasteten Mesh.
  Die 9 von 12 Slots, 3 % und 2 % der Stunde stammen aus dem Nachspielen von 48 Stunden Verkehr einer Station, nicht von einem
  Repeater im Betrieb. Berichte darüber, was funktioniert, sind willkommen.

</details>

<a id="translation-ja"></a>

<details>
<summary><b>日本語（機械翻訳）</b></summary>

<a id="ja-using-airtime-reserve-for-regions"></a>

# リージョン向け Airtime Reserve の使い方

<a id="ja-overview"></a>

## 概要
本書は `pces.reserve` のユーザーガイドです。これは、スコープ付きトラフィック（リージョン）のためにエアタイムを確保し、
この割り当てを守るため、チャネルが混雑したときにリピーターがどの flood の中継をやめるかを決める PCES の設定です。
この設定はデフォルトでオフです。オンにしても電波には何も送信されません。このリピーターがどの flood を中継するかが
変わるだけです。

なぜこれが必要なのでしょうか。MeshCore では、送信者ハッシュやチャネルハッシュで flood をフィルタリングしても効果がありません。
暗号化されたパケットの多くは、送信者と宛先を公開鍵の先頭 1 バイトでしか示しません。チャネルメッセージは、チャネルを
チャネル鍵のハッシュの 1 バイトでしか示しません。また、完全な公開鍵を含むパケットはわずかです。そのためハッシュの重複は
よくあることで、こうしたフィルタリングは無関係なノードまで落としがちです。

そのため、リザーブの `fairness` 機能は、識別子ではなく「送信元」を使います。flood を送信者ハッシュと最初のリレーの
組み合わせで、鍵がある場合は鍵でまとめ、負荷だけに基づいて動作します。混雑時には負荷の大きいグループから先に譲り、
ハッシュを丸ごとブロックすることはありません。

完全な仕様はこちらにあります：[airtime-reserve_protocol_spec.md](airtime-reserve_protocol_spec.md);

<a id="ja-1-what-a-repeater-does-with-a-flood"></a>

## 1. リピーターは flood をどう扱うか

*flood* とは、メッシュ全体に広がることを目的としたパケットです。advert、チャネルメッセージ、まだルートが分かっていない
ノードへのメッセージなどがこれに当たります。新しい flood を受信した各リピーターはそれを一度だけ中継するので、
flood はホップごとに広がっていきます。

中継のたびに **エアタイム**、つまりリピーターの無線機が送信している時間を消費します。米国で一般的な設定
（SF7、62.5 kHz）では、短い flood で約 0.25 秒かかります。範囲内でパケットを衝突させずに同時に送信できる無線機は
一台だけなので、エアタイムはチャネルの限られた資源です。

MeshCore では、リピーターが flood を中継*しない*ことが常に認められています。他のリピーターがそれを中継する
可能性はあるので、ここで flood を破棄してもあらゆる場所で止まるわけではありません。このリピーターがそれにエアタイムを
費やすのをやめるだけです。

<a id="ja-2-evaluate-how-busy-is-the-channel-read-the-load"></a>

## 2. 評価：チャネルはどれくらい混んでいるか？ 負荷を読む

何かを変更する前に、ローカルのエアタイムがどのような状態かを評価してください。これは次の CLI コマンドで行えます：

```
get pces.reserve.load
```

典型的な応答：

```
> 1min_load_tx=4200/30000ms 1min_load_ch=15600/60000ms
```

どちらの数値も **直近 1 分間** を対象とします：

- `1min_load_tx=4200/30000ms`：このリピーターは直近 1 分間に 4.2 秒送信しました。許容量は 30 秒です
  （MeshCore のデフォルトのデューティサイクル 50% では、リピーターは最大で時間の半分まで送信できます）。したがって
  自身の TX は許容量の **14 %** です。
- `1min_load_ch=15600/60000ms`：自身の TX に、受信してデコードしたパケットを加えると、直近 60 秒のうち 15.6 秒に
  なりました。したがって、このリピーターが聞いている限り、チャネルは時間の **26 %** 混雑していました。

`1min_load_tx` の使用率 14% は、このリピーターが運用しているデューティサイクル 50% に対する値です。一方、`1min_load_ch` の使用率 26%
は全エアタイムに対する値です（60000ms = 1 分であり、30000 はその 50% であることに注意してください）。

**負荷** は両者のうち大きい方で、ここでは **26 %** です。本ガイドの以降の説明はこの値に基づきます。

どの程度なら混雑なのでしょうか？ LoRa ノードは互いに整然と待ち合うわけではないので、チャネルが満杯になるずっと前から
パケットは衝突し始めます。20〜30 % 程度の混雑で、すでにかなりの割合のパケットが失われています。10 % 未満なら
管理すべきことは何もありません。この設定はオフのままにしてください。

（この `1min_load_ch` の数値は、このリピーターがデコードできたパケットだけを数えます。衝突や、デコードするには
弱すぎるパケットは数えられないので、実際のチャネルは表示よりも少し混んでいます。）`load` コマンドを使うと、
デコードされたエアタイムとデコードされなかったエアタイムを分けた統計（rx/busy）が得られます。

<a id="ja-3-regions-giving-floods-a-scope"></a>

## 3. リージョン：flood にスコープを与える

MeshCore の flood は `#us-nh` のような **リージョンコード** を持つことができ、これはエンドユーザーのアプリとコンパニオンデバイスで設定されます。
これを持つ flood は *スコープ付き*、持たない flood は *スコープなし* です。リージョンを設定していないノードや古い
ファームウェアは、スコープなしの flood を送信します。また、リピーターにリージョンコードを設定できるとはいえ、デフォルトの MeshCore
リピーターファームウェアはそれでもすべての flood を転送します。このため、リージョンはエンドユーザーが任意で選ぶものになっています。そして
多くのリピーターに導入されても、flood トラフィックが減ることはめったにありません。

これが、Airtime Reserve が補う制約です。リピーターは常にこの二つを区別できます。そして、このファームウェアは
スコープなしのトラフィックを flood するという MeshCore の従来の方針に従いますが、今後はそれをあなたが指定した
上限までに限ります。

<a id="ja-4-airtime-reserve-the-setting-and-its-hard-limit"></a>

## 4. Airtime Reserve：設定とそのハードリミット

**考え方：** チャネルが混雑したら、スコープなしの flood の中継をやめ、スコープ付きのトラフィックが引き続き
通るようにします。

**設定値** は、スコープ付き flood のために *空けておく* エアタイムの割合（パーセント）です：

```
set pces.reserve 80
```

これは「80 % を空けておく」という意味です。空きがちょうどその 80 % だけになる負荷、つまり 20 % が **ハードリミット** です。
ハードリミットを超えると、スコープなしの flood はすべて破棄されます。スコープ付きの flood は決して破棄されません。

| `pces.reserve` | ハードリミット |
|---|---|
| 0 | オフ |
| 70 | 30 % |
| 80 | 20 % |
| 90 | 10 % |
| 100 | 0 %：スコープなしの flood は一切中継されません |

<a id="ja-5-fairness-the-busiest-senders-get-dropped-first"></a>

## 5. 公平性：最も多く送信する送信元から先に破棄される

スコープなしの flood を一度にすべて破棄するのは大雑把です。チャネルが混雑している原因は、多くの場合、flood を
あまりにも多く送る一つのノード（数分ごとに advert するノード、再試行から抜け出せないアプリ、ボット）です。そこで
ハードリミットに達する前に、リザーブはまずそうした大量に flood する送信元だけを破棄します。

**ハードリミットの半分**（`pces.reserve 80` なら負荷 10 %）から、スコープなしの flood は、その **送信元** が直近 1 分間に
すでに **公平な取り分** を超えて中継されていれば破棄されます。それ以外の送信元のスコープなしの flood は、
ハードリミットまで引き続き中継されます。

この段階はデフォルトでオンです。ハードリミットだけにする（それを超えたらスコープなしの flood をすべて破棄し、
それより前には何もしない）には、オフにします：

```
set pces.reserve.fair off
```

オンの場合は、ハードリミットに加えて送信元ごとのソフトリミットもあります。したがって、負荷が上がるにつれて三つの段階があります：

| 負荷（`pces.reserve 80` の場合） | スロットリング | スコープなしの flood |
|---|---|---|
| 10 % 未満 | なし | すべて中継 |
| 10〜20 % | 大量送信元から先に | 最も多く送る送信元と、1 時間を通して送り続ける送信元は抑制、それ以外は中継 |
| 20 % 超 | 全面 | すべて破棄 |

<a id="ja-what-a-source-is"></a>

### 「送信元」とは

リピーターはほとんどのパケットを読めない（暗号化されている）ので、各パケットから見える情報で flood をグループ化します。
advert なら送信者の鍵、それ以外は 1 バイトの短い送信者ハッシュまたはチャネルハッシュと、その flood が最初に通過した
リピーターの組み合わせです。各グループが一つの **送信元** です。これらは `get pces.reserve.top` に、例えば
`Key:1F2E3D4C`（advert の鍵）や `Sndr:7C>F7`（送信者 7C、最初の中継は F7）のように表示されます。

<a id="ja-what-a-fair-share-is"></a>

### 公平な取り分とは

各送信元の上限は、直近 1 分間の **他の送信元の平均の 2 倍** です。

各 flood が 250 ms かかるとして、順を追って見ていきます。直近 1 分間に、リピーターは五つの送信元からの
スコープなしの flood の中継を求められました：

| 送信元 | 直近 1 分間の flood 数 |
|---|---|
| A（advert の再送から抜け出せないノード） | 40 |
| B | 6 |
| C | 4 |
| D | 2 |
| E | 8 |

A を見てみます。*他の* 四つは 6、4、2、8 を送信しており、平均は 5 です。その 2 倍は **10** です。したがって A は
40 の flood のうち 10 が中継され、30 が破棄されます。

E を見てみます。他は 40、6、4、2 を送信しており、平均は 13 です。その 2 倍は 26 です。E が送ったのは 8 で、十分に
下回っているので、すべて中継されます。B、C、D もそれぞれの上限を下回っています。

| 送信元 | 他の四つ | その平均 | × 2 = ソフトリミット | 結果 |
|---|---|---|---|---|
| A | 6, 4, 2, 8 | 5 | **10** | 40 のうち 10 を中継 |
| B | 40, 4, 2, 8 | 13.5 | 27 | 6 すべて中継 |
| C | 40, 6, 2, 8 | 14 | 28 | 4 すべて中継 |
| D | 40, 6, 4, 8 | 14.5 | 29 | 2 すべて中継 |
| E | 40, 6, 4, 2 | 13 | 26 | 8 すべて中継 |

注目すべき点が二つあります：

- **抑制されるのは A だけです。** A の flood が他の送信元の平均を押し上げるので、通常のノードはソフトリミットに
  まったく届きません。
- **A は送信を増やしても自分の上限を上げられません。** A 自身の flood は A の平均に含まれないからです。

安全のための規則が二つあります：

- **最低保証。** どの送信元も、1 分あたり 1.5 秒（つまり 1500 ms の下限、短い flood で約 6 個）のエアタイムは常に使えます。他の送信元が
  ほぼ無音なら、その平均の 2 倍は実質 0 になります。そのため下限が必要です。こうして A は要求した 40 の flood のうち
  6 を得ます。
- **単独ならソフトリミットなし。** 比較対象となる他の送信元がない送信元は決して抑制されません。ハードリミットに達するまでは。

ソフトリミットは flood 数ではなくエアタイムで数えます。長いパケットは短いパケットの数倍のコストがかかるからです。
また、1 分間の窓はスライドします。A の古い flood が直近 60 秒から外れるにつれて、A の flood は再び通るようになります。

<a id="ja-throttling-steady-senders-the-last-hour"></a>

### 送り続ける送信元：直近 1 時間

どの 1 分を見ても大量には見えないのに、1 時間ずっと flood する送信元があります。95 秒ごとに advert を送る
companion や、50 秒ごとにチャネルへ投稿する bot です。1 分に 1〜2 個の flood はソフトリミットを下回りますが、
1 時間ではチャネルの大きな割合になります。そこでリピーターは**直近 1 時間**も、5 分単位の 12 スロットで
振り返ります。

直近 1 時間で次の両方を満たす送信元は**持続的**とみなされます。

- 12 スロットのうち少なくとも **9** で送信した（ほぼ常にいる）、かつ
- その 1 時間にリピーターが受信したスコープなしのエアタイム全体の少なくとも **3 %** を要求した。

大量送信元優先の段階では、持続的な送信元は 1 時間のスコープなしエアタイムの **2 %** に制限されます。
1 時間でその送信元のために中継した量がそれに達すると、古いスロットが期限切れになるまでその flood は破棄されます。
1 分単位のソフトリミットも引き続き適用されます。

両方の条件を使う理由：10 分間だけ flood する活発なノードは 9 スロットに現れず、一日中数分おきに
チェックインするノードは現れていても 3 % にはほど遠いからです。継続的で大量のものだけが対象になります。
1 時間に約 330 のスコープなし flood があるメッシュでは、3 % は 1 時間に約 10 flood です。この機能の
きっかけとなった companion は 1 時間に 24 回受信されていました。

判定は送信元が**要求した**量で数え、2 % は**中継された**量で数えます。そのため送信元を抑制しても判定は
外れません。送信を続ける限り持続的なままです。

2 % は、チャネルが静かで何も抑制していなかった間も含め、その 1 時間に中継したすべてを数えます。
そのため負荷が上がったとき、持続的な送信元はたいていすでに 2 % を超えており、混雑した時間帯の残りは
古いスロットが期限切れになるまでその flood が破棄されます。その 1 時間の取り分はすでに使ったということです。

これはデフォルトで有効で、リザーブが 0 より大きく `pces.reserve.fair` が有効なときだけ働きます。無効にするには：

```
set pces.reserve.throttle off
```

<a id="ja-6-an-example"></a>

## 6. 例

`pces.reserve 80` を設定したとします。ハードリミットは 20 %、大量送信元優先段階のソフトリミットは 10 % から始まります。送信元 A
は他の誰よりもはるかに多く送信しており、静かなノード Q は時々送信します。

| 負荷 | Q からのスコープなし flood | A からのスコープなし flood | スコープ付き flood |
|---|---|---|---|
| 8 % | 中継 | 中継（10 % 未満：制限なし） | 中継 |
| 14 % | 中継 | **破棄**：A は公平な取り分を超過 | 中継 |
| 26 % | **破棄**：ハードリミット超過 | **破棄**：ハードリミット超過 | 中継 |

ステップ 2 の負荷（26 %）では、リピーターはハードリミットを超えており、スコープ付きの flood だけを中継しています。
チャネルが 20 % 未満に静まると Q の flood が戻り、10 % 未満になると A の flood も戻ります。

<a id="ja-7-monitoring"></a>

## 7. モニタリング

**リザーブが脅かされているか？** 送信元はリザーブ機能が無効でも数えられているので、設定する前に確認できます：

```
get pces.reserve.top
> Sndr:AA>F7 10000/2750/2750ms Key:1F2E3D4C 2000/2000/6750ms Chan:11>44 1500/1500/7000ms
```

直近 1 分間で最も多く送信したスコープなしの送信元三つが、それぞれ **要求 / 転送 / ソフトリミット** として
ミリ秒単位で表示されます。`top` が表示するのはこの三つだけです。この例では、リピーターはさらに静かな送信元を二つ受信しており
（それぞれ 1 秒、表示なし）、合計で 15.5 秒でした。`Sndr:AA>F7` は 10 秒を要求しました。他の四つは 5.5 秒、平均 1.375 秒を要求したので、そのソフトリミットは
その 2 倍の 2.75 秒です。転送されたのはちょうど 2.75 秒で、抑制されています。`Key:1F2E3D4C` と `Chan:11>44`
はソフトリミットをはるかに下回る量しか要求しなかったので（他の送信元の平均には AA の 10 秒が含まれます）、要求した
分をすべて得ました。

**1 時間ずっと flood しているのは誰か。** `get pces.reserve.hour` は持続的な送信元を（最大 3 つ、割合の大きい
順に）一覧表示します。`top` と同様にリザーブが 0 でも動くので、誰が抑制されるかを確認できます：

```
get pces.reserve.hour
> held=212 Key:F0C9E7F4 11/12 10.1% 9300/1800ms Chan:D1>B5 10/12 6.9% 6300/1800ms
```

それぞれ **12 のうち活動したスロット数、1 時間のスコープなしエアタイムに占める割合、1 時間の要求 / 転送量**
（ms）です。`Key:F0C9E7F4` は直近 12 スロットのうち 11 で送信し、1 時間の 10.1 % を要求しました。9.3 秒のうち
1.8 秒が中継されました。これが 1 時間の 92 秒の 2 % です。`held=212` は、前回の再起動または `clear stats` 以降に
1 時間の取り分を超えたため破棄された flood の数です。送信元が表示されるのは約 45 分（9 スロット）後からなので、
再起動後は 1 時間待ってください。`> held=0 none persistent in the last hour` は条件を満たす送信元がないことを示します。

**何が破棄されたか。** `get pces.reserve.stats` は前回の再起動または `clear stats` 以降の件数を数えます：

```
> reserve=80% fair=on pass_scoped=812 pass_unscoped=95 drop_heavy=37 drop_tx=0 drop_ch=212 airtime_saved=62250ms
```

- `pass_scoped` / `pass_unscoped`：通過させた flood
- `drop_heavy=37`：大量送信元優先のソフトリミット段階で破棄されたスコープなしの flood（持続的な送信元の
  `held` の flood もここに数えます）
- `drop_tx` / `drop_ch`：ハードリミット超過で破棄されたスコープなしの flood。どちらの数値が超えたかで分けます（`tx` は自身の
  送信、`ch` はチャネル）
- `airtime_saved`：それらすべてによってこのリピーターが節約したエアタイム

<a id="ja-8-scenarios-and-guidance"></a>

## 8. シナリオとガイダンス

- **静かなチャネル（負荷がおおむね 10 % 未満）：** 0 のままにしてください。
- **リージョンコードを使用中で、外部や未設定のトラフィックが押し寄せている：** `set pces.reserve 75`（大量
  送信元は 12.5 % から、スコープなしの flood はすべて 25 % 超で破棄）。
- **近くに誰もリージョンを設定していない：** すべてがスコープなしなので、ハードリミットを超えるとすべての
  flood が破棄されます。オフのままにするか、`50` のような低い値（大量送信元は 25 % から、スコープなしはすべて 50 % 超で破棄）
  にして、主に大量送信元のソフトリミット段階が働くようにしてください。
- **PCES v1.1.1 のようにハードリミットだけにしたい：** `set pces.reserve.fair off`。
- **そのままにしておきたい、送り続ける送信元**（皆が頼りにしているビーコンなど）：`set pces.reserve.throttle off`
  は 1 分単位のソフトリミットを残し、1 時間のチェックだけを外します。
- **よく分からない：** まず混雑する夜の時間帯に `get pces.reserve.load` と `get pces.reserve.top` を観察してください。

元に戻すには：

```
set pces.reserve 0
```

この設定はすぐに有効になり、再起動後も保持されます。カウンター（`pass_scoped`、
`drop_heavy`、`airtime_saved`...）は再起動のたびにゼロから始まります。

<a id="ja-9-what-this-cant-do"></a>

## 9. これができないこと

- **メッシュ全体で flood を止めること。** ここで flood を破棄しても、節約できるのはこのリピーターのエアタイムだけです。他のリピーターは
  それぞれ独自に判断します。
- **意図的な攻撃者を止めること。** ほとんどのパケットに含まれる短いハッシュは検証できないので、送信者はそれを
  変更できます。大量送信元段階が対処するのは、故障したノードやおしゃべりなノードです。
- **おしゃべりなノードのスコープ付き flood を抑制すること。** スコープ付きの flood はここでは決して破棄されません。
- **チャネル全体を見ること。** 負荷はこのリピーターがデコードしたものを数えます。ノイズの多い設置場所や衝突があると、
  実際のチャネルは数値よりも混雑しています。
- **実測に基づく設定値。** 本ガイドの数値は計算によるもので、まだ混雑したメッシュでの結果ではありません。
  1 時間の 12 スロット中 9、3 %、2 % は、1 局の 48 時間分のトラフィックを再生して得たもので、実際に運用中の
  リピーターによるものではありません。何がうまくいったかの報告を歓迎します。

</details>

<a id="translation-zh"></a>

<details>
<summary><b>简体中文（机器翻译）</b></summary>

<a id="zh-using-airtime-reserve-for-regions"></a>

# 为区域预留空口时间

<a id="zh-overview"></a>

## 概述
这是 `pces.reserve` 的使用指南。该设置是 PCES 的一项设置，用于为带作用域的流量（区域）预留空口时间，
并决定当信道繁忙时，中继器为保住这部分预留而停止转发哪些 flood。该设置默认关闭。开启它不会在空中发送任何内容：
它只改变这台中继器转发哪些 flood。

为什么需要它？在 MeshCore 中，按发送者哈希或频道哈希过滤 flood 并不有效。大多数加密数据包只用公钥的第一个字节来
标识发送者和接收者。频道消息只用频道密钥哈希的 1 个字节来标识其频道。而且很少有数据包携带完整公钥。因此哈希重复是常态，
这种过滤很容易误伤无辜节点。

这就是预留的 `fairness` 功能使用“来源”而非身份的原因。它按发送者哈希加第一个中继（如有公钥则按公钥）对 flood 分组，
并且只按负载行事：拥塞时负载大的分组先让路，从不直接封禁任何哈希。

完整规范见：[airtime-reserve_protocol_spec.md](airtime-reserve_protocol_spec.md)；

<a id="zh-1-what-a-repeater-does-with-a-flood"></a>

## 1. 中继器如何处理 flood

*flood* 是一种要在整个 mesh 中扩散的数据包：一条 advert、一条频道消息、一条发往尚不知道路由的节点的消息。
每台听到新 flood 的中继器都会转发它一次，这样它就逐跳扩散开来。

每次转发都要消耗**空口时间**：即中继器的射频在发射的时间。在美国常用设置（SF7，62.5 kHz）下，一个短 flood
大约占用四分之一秒。在覆盖范围内，同一时间只能有一台电台发射而不发生数据包碰撞，因此空口时间是信道的有限资源。

MeshCore 始终允许中继器*不*转发某个 flood。其他中继器仍可能转发它，所以在这里丢弃一个 flood 并不会让它处处停止；
它只是让这台中继器不再为它消耗空口时间。

<a id="zh-2-evaluate-how-busy-is-the-channel-read-the-load"></a>

## 2. 评估：信道有多忙？读取负载

在做任何改动之前，先评估你本地的空口时间情况。可以用以下 CLI 命令完成：

```
get pces.reserve.load
```

典型的回复：

```
> 1min_load_tx=4200/30000ms 1min_load_ch=15600/60000ms
```

这两个数字都覆盖**最近一分钟**：

- `1min_load_tx=4200/30000ms`：这台中继器在最近一分钟内发射了 4.2 s。它的配额是 30 s
  （按 MeshCore 默认的 50% 占空比，中继器最多可以在一半的时间里发射）。因此它
  自身的 TX 占其配额的 **14 %**。
- `1min_load_ch=15600/60000ms`：它自身的 TX 加上它接收并解码的数据包，在最近 60 s 中共占 15.6 s。
  因此，按这台中继器听到的情况，信道有 **26 %** 的时间处于繁忙状态。

`1min_load_tx` 的 14% 用量是相对于这台中继器所运行的 50% 占空比而言的。而 `1min_load_ch` 的 26% 用量
是相对于全部空口时间而言的（注意 60000ms = 1 分钟，30000 是它的 50%）。

**负载**取两者中较大的一个：这里是 **26 %**。本指南的其余部分都以它为依据。

多忙才算忙？LoRa 节点之间不会有序地相互等待，所以远在信道占满之前数据包就开始碰撞。
繁忙度在 20 到 30 % 左右时，已有相当一部分数据包丢失。低于 10 % 时，没有什么需要管理的：保持该设置关闭即可。

（该 `1min_load_ch` 数字只统计这台中继器能够解码的数据包。碰撞以及太弱
而无法解码的数据包不计在内，所以真实信道比它显示的稍忙一些。）`load` 命令会提供
统计数据（rx/busy），把已解码与未解码的空口时间分开列出。

<a id="zh-3-regions-giving-floods-a-scope"></a>

## 3. 区域：给 flood 设定作用域

MeshCore 的 flood 可以携带一个**区域代码**，例如 `#us-nh`，由终端用户的应用和配套设备设置。
带有区域代码的 flood 是*有作用域的*；不带的 flood 是*无作用域的*。未设置区域的节点以及较旧的
固件，发送的是无作用域的 flood。而且，尽管中继器可以配置区域代码，默认的 MeshCore
中继器固件仍会转发所有 flood。这使得区域是否启用取决于终端用户自行选择。即便在许多中继器上都实施了区域，flood 流量也很少
因此下降。

这正是空口时间预留要弥补的局限。中继器总能区分这两类 flood。而且，虽然本
固件遵守 MeshCore 一贯的规则转发无作用域流量，但现在它只会在你指定的限度之内这样做。

<a id="zh-4-airtime-reserve-the-setting-and-its-hard-limit"></a>

## 4. 空口时间预留：设置及其硬上限

**思路：**当信道变忙时，停止转发无作用域的 flood，让有作用域的流量能继续
通过。

**该设置**是为有作用域的 flood *保持空闲*的空口时间比例，以百分比表示：

```
set pces.reserve 80
```

意思是“保持 80 % 空闲”。只剩这 80 % 空闲时的负载，即 20 %，就是**硬上限**。超过
硬上限后，所有无作用域的 flood 都会被丢弃。有作用域的 flood 永远不会被丢弃。

| `pces.reserve` | 硬上限 |
|---|---|
| 0 | 关闭 |
| 70 | 30 % |
| 80 | 20 % |
| 90 | 10 % |
| 100 | 0 %：任何无作用域的 flood 都不会被转发 |

<a id="zh-5-fairness-the-busiest-senders-get-dropped-first"></a>

## 5. 公平性：最繁忙的发送者最先被丢弃

一次性丢弃所有无作用域的 flood 过于粗暴：信道繁忙往往是因为某一个节点发送了
过多的 flood（每隔几分钟就发一次 advert 的节点、卡在重试中的应用、一个机器人）。所以在
达到硬上限之前，预留功能会先只丢弃这些重度 flood 发送者的数据包。

从**硬上限的一半**开始（`pces.reserve 80` 时为 10 % 负载），如果某个无作用域 flood 的**来源**
在最近一分钟内已被转发的量超过其**公平份额**，该 flood 就会被丢弃。其他所有来源的无作用域
flood 仍会被转发，直到达到硬上限。

这一阶段默认开启。如果只想要硬上限（超过它就丢弃所有无作用域的 flood，在此之前什么都不丢），
请将其关闭：

```
set pces.reserve.fair off
```

开启时，除了硬上限之外，还有一个按来源计算的软上限。因此，随着负载上升，共有三个阶段：

| 负载（`pces.reserve 80` 时） | 限流 | 无作用域的 flood |
|---|---|---|
| 低于 10 % | 无 | 全部转发 |
| 10 到 20 % | 先限制重度来源 | 最繁忙的发送者，以及整小时持续发送的发送者，被压住；其余的转发 |
| 高于 20 % | 全部 | 全部丢弃 |

<a id="zh-what-a-source-is"></a>

### 什么是“来源”

中继器无法读取大多数数据包（它们是加密的），所以它按每个数据包所显示的内容对 flood 进行分组：
advert 按发送者的密钥分组，其他则按 1 字节的发送者或频道短哈希加上该 flood
经过的第一台中继器分组。每一组就是一个**来源**。你会在 `get pces.reserve.top` 中看到它们，例如
`Key:1F2E3D4C`（一个 advert 密钥）或 `Sndr:7C>F7`（发送者 7C，首先由 F7 转发）。

<a id="zh-what-a-fair-share-is"></a>

### 什么是公平份额

每个来源的上限是最近一分钟内**其他来源平均值的两倍**。

逐步说明，假设每个 flood 占用 250 ms。最近一分钟内，中继器被要求转发
来自五个来源的无作用域 flood：

| 来源 | 最近一分钟内的 flood 数 |
|---|---|
| A（一个卡在反复发 advert 的节点） | 40 |
| B | 6 |
| C | 4 |
| D | 2 |
| E | 8 |

以 A 为例。*其他*四个来源分别发送了 6、4、2 和 8：平均为 5。其两倍是 **10**。所以 A 的
40 个 flood 中有 10 个被转发，30 个被丢弃。

以 E 为例。其他来源分别发送了 40、6、4 和 2：平均为 13。其两倍是 26。E 发送了 8 个，远低于此：全部
被转发。B、C 和 D 也都低于各自的上限。

| 来源 | 其他四个来源 | 它们的平均值 | × 2 = 软上限 | 结果 |
|---|---|---|---|---|
| A | 6, 4, 2, 8 | 5 | **10** | 40 个中转发 10 个 |
| B | 40, 4, 2, 8 | 13.5 | 27 | 6 个全部转发 |
| C | 40, 6, 2, 8 | 14 | 28 | 4 个全部转发 |
| D | 40, 6, 4, 8 | 14.5 | 29 | 2 个全部转发 |
| E | 40, 6, 4, 2 | 13 | 26 | 8 个全部转发 |

有两点需要注意：

- **只有 A 被压住。**A 的大量 flood 抬高了其他来源的平均值，所以普通节点远远达不到
  它们的软上限。
- **A 无法通过发送更多来提高自己的上限**，因为它自己的 flood 不计入它的平均值。

两条安全规则：

- **下限。**每个来源每分钟始终可以使用 1.5 s 的空口时间（即 1500 ms 的下限），约合 6 个短 flood。如果
  其他来源几乎都不发送，其平均值的两倍实际上为 0。因此需要一个下限。这样 A 仍能在它请求的 40 个 flood 中
  获得 6 个。
- **单独一个来源时没有软上限。**没有其他来源可供比较的来源永远不会被压住。直到达到硬上限为止。

软上限按空口时间而不是 flood 数量计算，因为一个长数据包的开销是短数据包的数倍。
而且这一分钟是滑动的：随着 A 较早的 flood 移出最近 60 秒，A 的 flood 又会重新被转发。

<a id="zh-throttling-steady-senders-the-last-hour"></a>

### 持续发送者：最近一小时

有些来源在任何一分钟内都不显得繁重，却整小时都在 flood：每 95 秒发一次 advert 的 companion，
或每 50 秒向频道发帖的 bot。每分钟一两个 flood 低于软上限，但一小时累计下来就占了信道的很大一部分。
因此中继器还会回看**最近一小时**，分为十二个 5 分钟时段。

当最近一小时内以下两条都成立时，来源被视为**持续的**：

- 它在 12 个时段中至少 **9** 个里发送过（几乎一直都在），并且
- 它请求的空口时间至少占中继器在这一小时内听到的全部无作用域空口时间的 **3 %**。

在“先限制重度来源”阶段，持续来源被限制在这一小时无作用域空口时间的 **2 %**：
一旦这一小时内为它转发的量达到这个值，它的 flood 就会被丢弃，直到较早的时段过期。
它的每分钟软上限也仍然适用。

为什么要两个条件：一个只 flood 十分钟的繁忙节点不会出现在 9 个时段中，而一个全天每隔几分钟报到一次的节点
虽然一直出现，却远达不到 3 %。只有持续且繁重的来源会被标记。
在每小时约 330 个无作用域 flood 的网络上，3 % 约为每小时 10 个 flood；促成这一功能的那个 companion
每小时被听到 24 次。

标记依据的是来源**请求**的量；2 % 计算的是**转发**的量。所以压住一个来源并不会取消标记：只要它继续发送，
就一直是持续的。

2 % 计算的是这一小时内转发的全部，包括信道安静、没有压住任何东西的时候。
所以当负载上升时，持续来源通常已经用了超过 2 %，在繁忙时段的剩余时间里它的 flood 都会被丢弃，
直到它较早的时段过期。它已经用完了这一小时的份额。

此功能默认开启，并且只在保留值大于 0 且 `pces.reserve.fair` 开启时起作用。要关闭它：

```
set pces.reserve.throttle off
```

<a id="zh-6-an-example"></a>

## 6. 示例

你设置了 `pces.reserve 80`。硬上限在 20 %，“先限制重度来源”阶段的软上限从 10 % 开始。来源 A
发送的量远多于其他所有来源；一个安静的节点 Q 偶尔发送。

| 负载 | 来自 Q 的无作用域 flood | 来自 A 的无作用域 flood | 任何有作用域的 flood |
|---|---|---|---|
| 8 % | 转发 | 转发（低于 10 %：不受限） | 转发 |
| 14 % | 转发 | **丢弃**：A 超过了其公平份额 | 转发 |
| 26 % | **丢弃**：超过硬上限 | **丢弃**：超过硬上限 | 转发 |

按第 2 步中的负载（26 %），中继器已超过硬上限：它只转发有作用域的 flood。随着
信道安静到 20 % 以下，Q 的 flood 恢复转发；低于 10 % 时，A 的也恢复。

<a id="zh-7-monitoring"></a>

## 7. 监控

**预留是否受到威胁？**即使预留功能被禁用，来源也会被统计，所以你可以在设置之前先查看：

```
get pces.reserve.top
> Sndr:AA>F7 10000/2750/2750ms Key:1F2E3D4C 2000/2000/6750ms Chan:11>44 1500/1500/7000ms
```

这是最近一分钟内最繁忙的三个无作用域来源，每个都以**需求 / 已转发 / 软上限**表示，单位为
毫秒。`top` 只显示这三个；在本例中，中继器还听到了两个较安静的来源
（各 1 s，未显示），总计 15.5 s。
`Sndr:AA>F7` 请求了 10 s；其他四个来源共请求了 5.5 s，平均为 1.375 s，所以它的软上限是
其两倍，即 2.75 s。它恰好被转发了 2.75 s：它正被压住。`Key:1F2E3D4C` 和 `Chan:11>44`
请求的量远低于各自的软上限（其他来源的平均值包含了 AA 的 10 s），所以它们请求的
全部都得到了转发。

**谁整小时都在 flood。**`get pces.reserve.hour` 列出持续来源（最多三个，占比最大的在前）。
与 `top` 一样，即使保留值为 0 也能使用，这样你可以看到谁会被压住：

```
get pces.reserve.hour
> held=212 Key:F0C9E7F4 11/12 10.1% 9300/1800ms Chan:D1>B5 10/12 6.9% 6300/1800ms
```

每项依次为 **12 个时段中活跃的时段数、占这一小时无作用域空口时间的比例、这一小时的需求 / 已转发**
（ms）。`Key:F0C9E7F4` 在最近 12 个时段中的 11 个里发送过，请求了这一小时的 10.1 %；它的 9.3 s 中有 1.8 s
被转发：即这一小时 92 s 的 2 %。`held=212` 统计自上次重启或 `clear stats` 以来因超出其小时份额而被丢弃的
flood。来源大约 45 分钟（9 个时段）后才会出现，所以重启后请等一小时。`> held=0 none persistent in the last hour`
表示没有来源符合条件。

**丢弃了什么。**`get pces.reserve.stats` 统计自上次重启或 `clear stats` 以来的数据：

```
> reserve=80% fair=on pass_scoped=812 pass_unscoped=95 drop_heavy=37 drop_tx=0 drop_ch=212 airtime_saved=62250ms
```

- `pass_scoped` / `pass_unscoped`：它放行的 flood
- `drop_heavy=37`：在“先限制重度来源”软上限阶段被丢弃的无作用域 flood（持续来源的
  `held` flood 也计入这里）
- `drop_tx` / `drop_ch`：超过硬上限后被丢弃的无作用域 flood，按哪个数字越过了上限区分（`tx` 为自身
  发射，`ch` 为信道）
- `airtime_saved`：以上所有丢弃为这台中继器节省的空口时间

<a id="zh-8-scenarios-and-guidance"></a>

## 8. 场景与建议

- **信道安静（负载大多低于 10 %）：**保持为 0。
- **正在使用区域代码，外部或未配置的流量挤进来：**`set pces.reserve 75`（从 12.5 % 起限制重度
  来源，超过 25 % 丢弃所有无作用域的 flood）。
- **你附近没有人设置区域：**所有流量都是无作用域的，所以超过硬上限后这会丢弃所有
  flood。保持关闭，或使用较低的值，例如 `50`（从 25 % 起限制重度来源，超过 50 % 丢弃所有无作用域的 flood），
  这样主要起作用的是重度来源软上限阶段。
- **你只想要硬上限，如同 PCES v1.1.1 中那样：**`set pces.reserve.fair off`。
- **你想放过的持续发送者**（大家都依赖的信标）：`set pces.reserve.throttle off`
  保留每分钟软上限，只去掉小时检查。
- **不确定：**先在一个繁忙的晚上观察 `get pces.reserve.load` 和 `get pces.reserve.top`。

撤销设置：

```
set pces.reserve 0
```

该设置立即生效，并在重启后保留。计数器（`pass_scoped`、
`drop_heavy`、`airtime_saved`……）在每次重启后从零开始。

<a id="zh-9-what-this-cant-do"></a>

## 9. 它做不到的事

- **在整个 mesh 范围内阻止一个 flood。**在这里丢弃一个 flood 只能节省这台中继器的空口时间；其他中继器
  各自做出决定。
- **阻止蓄意的攻击者。**大多数数据包中的短哈希无法校验，所以发送者可以
  更改它们。重度来源阶段应对的是有故障和过于话多的节点。
- **压住话多节点的有作用域 flood。**有作用域的 flood 在这里永远不会被丢弃。
- **看到整个信道。**负载统计的是这台中继器解码到的内容。噪声大的站点或碰撞
  会使真实信道比数字显示的更忙。
- **经过实测的设置。**本指南中的数字是算术推算，尚不是在繁忙 mesh 上得到的结果。
  小时检查中的 12 个时段取 9 个、3 % 和 2 %，来自回放一个站点 48 小时的流量，而不是来自实际在空中运行的
  中继器。欢迎报告实际有效的做法。

</details>
