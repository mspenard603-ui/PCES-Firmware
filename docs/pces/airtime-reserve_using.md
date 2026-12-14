# Using Airtime Reserve for Regions

🌐 [Español](#translation-es) · [Français](#translation-fr) · [Deutsch](#translation-de) · [日本語](#translation-ja) · [简体中文](#translation-zh) (machine translations, at the end of this page)

## Overview
This is a user guide for `pces.reserve`, the PCES setting that reserves airtime for scoped traffic (regions)
and decides which floods a repeater stops repeating when its channel gets busy in order to preserve this
allocation. The setting is off by default. Turning it on sends nothing on air: it only changes which floods 
this repeater passes on.

The full specification is found here: [region_reserve.md](region_reserve.md);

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

The **load** is the larger of the two: here **26 %**. The rest of this guide works from it.

How busy is busy? LoRa nodes don't wait for each other in an orderly way, so packets start to collide
long before the channel is full. Around 20 to 30 % busy, a noticeable share of packets is already being
lost. Under 10 %, there is nothing to manage: leave the setting off.

(The `1min_load_ch` figure counts only packets this repeater could decode. Collisions and packets too
weak to decode don't count, so the real channel is a little busier than it says.)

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

## 5. Fairness: the busiest senders go first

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
| 10 to 20 % | heavy sources first | the busiest senders held back; the rest repeated |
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

- **A minimum.** Every source may always use 1.5 s of airtime a minute, about 6 short floods. If the
  others were nearly silent (1 flood each), twice their average would be just 2 floods; A still gets 6.
- **Alone, no soft limit.** A source with no others to compare with is never held back. Until the hard limit is hit.

The soft limits are counted in airtime rather than floods, because a long packet costs several times a short
one. And the minute slides: A's floods pass again as its older ones age out of the last 60 seconds.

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

**Is a reserve threatened?** Sources are counted even with the reserve feature is disabled, so you can look before you set it:

```
get pces.reserve.top
> Sndr:AA>F7 10000/2750/2750ms Key:1F2E3D4C 2000/2000/6750ms Chan:11>44 1500/1500/7000ms
```

The three busiest unscoped sources in the last minute, each as **demand / forwarded / soft-limit** in
milliseconds. Five sources were heard in the last minute (the other two asked for 1 s each), 15.5 s
in all. `Sndr:AA>F7` asked for 10 s; the other four asked for 5.5 s, an average of 1.375 s, so its soft limit is
twice that, 2.75 s. It was forwarded exactly 2.75 s: it is being held back. `Key:1F2E3D4C` and `Chan:11>44`
asked for far less than their soft limits (the others' averages include AA's 10 s), so they got everything
they asked for.

**What was dropped.** `get pces.reserve.stats` counts since the last restart:

```
> reserve=80% fair=on pass_scoped=812 pass_unscoped=95 drop_heavy=37 drop_tx=0 drop_ch=212 airtime_saved=62250ms
```

- `pass_scoped` / `pass_unscoped`: floods it let through
- `drop_heavy=37`: unscoped floods dropped in the heavy-sources-first soft limit stage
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
  Reports of what works are welcome.

<!-- translations -->
<!-- Machine translations of the English above, last run at 46afdfd3 by tools/release/translate_docs.py. Edit the English, not these. -->

---

<a id="translations"></a>

## Translations

<a id="translation-es"></a>

<details>
<summary><b>Español (traducción automática)</b></summary>

<a id="es-airtime-reserve-for-regions"></a>

# Reserva de tiempo en el aire para regiones

<a id="es-overview"></a>

## Descripción general
Esta es una guía de usuario de `pces.reserve`, el ajuste de PCES que reserva tiempo en el aire para el tráfico con ámbito (regiones)
y decide qué floods deja de repetir un repetidor cuando su canal se congestiona, para preservar esta
asignación. El ajuste está desactivado por defecto. Activarlo no transmite nada al aire: solo cambia qué floods
retransmite este repetidor.

La especificación completa está aquí: [region_reserve.md](region_reserve.md);

<a id="es-1-what-a-repeater-does-with-a-flood"></a>

## 1. Qué hace un repetidor con un flood

Un *flood* es un paquete destinado a propagarse por la malla: un advert, un mensaje de canal, un mensaje a un
nodo cuya ruta aún no se conoce. Cada repetidor que oye un flood nuevo lo repite una vez, así se propaga
salto a salto.

Cada repetición cuesta **tiempo en el aire**: el tiempo que la radio del repetidor está transmitiendo. Un flood corto con los
ajustes habituales en EE. UU. (SF7, 62.5 kHz) tarda alrededor de un cuarto de segundo. Solo una radio dentro del alcance puede
transmitir a la vez sin que los paquetes colisionen, así que el tiempo en el aire es el recurso limitado del canal.

MeshCore siempre permite que un repetidor *no* repita un flood. Otros repetidores pueden seguir retransmitiéndolo, así que
descartar un flood aquí no lo detiene en todas partes; hace que este repetidor no gaste tiempo en el aire en él.

<a id="es-2-evaluate-how-busy-is-the-channel-read-the-load"></a>

## 2. Evalúa: ¿qué tan ocupado está el canal? Lee la carga

Antes de cambiar nada, evalúa cómo está tu tiempo en el aire local. Puedes hacerlo con este comando de la CLI:

```
get pces.reserve.load
```

Una respuesta típica:

```
> 1min_load_tx=4200/30000ms 1min_load_ch=15600/60000ms
```

Ambas cifras abarcan el **último minuto**:

- `1min_load_tx=4200/30000ms`: este repetidor transmitió durante 4.2 s en el último minuto. Su asignación es de 30 s
  (con el ciclo de trabajo por defecto de MeshCore del 50 %, un repetidor puede transmitir hasta la mitad del tiempo). Así que su
  propia TX está al **14 %** de su asignación.
- `1min_load_ch=15600/60000ms`: su propia TX más los paquetes que recibió y decodificó sumaron 15.6 s de los últimos
  60 s. Así que el canal, tal como lo oye este repetidor, estuvo ocupado el **26 %** del tiempo.

La **carga** es la mayor de las dos: aquí, **26 %**. El resto de esta guía parte de ella.

¿Cuánto es "ocupado"? Los nodos LoRa no se esperan unos a otros de forma ordenada, así que los paquetes empiezan a colisionar
mucho antes de que el canal esté lleno. Hacia un 20 a 30 % de ocupación, ya se pierde una parte notable de los
paquetes. Por debajo del 10 %, no hay nada que gestionar: deja el ajuste desactivado.

(La cifra `1min_load_ch` solo cuenta los paquetes que este repetidor pudo decodificar. Las colisiones y los paquetes demasiado
débiles para decodificarse no cuentan, así que el canal real está un poco más ocupado de lo que indica).

<a id="es-3-regions-giving-floods-a-scope"></a>

## 3. Regiones: dar un ámbito a los floods

Los floods de MeshCore pueden llevar un **código de región**, como `#us-nh`, que fijan la app y el dispositivo companion del usuario final.
Un flood que lo lleva tiene *ámbito*; un flood sin él es *sin ámbito*. Los nodos que no han fijado una región, y el firmware
antiguo, envían floods sin ámbito. Y, aunque un repetidor puede configurarse con un código de región, el firmware de repetidor
MeshCore por defecto reenvía todos los floods de todos modos. Esto hace que las regiones sean opcionales para los usuarios finales. Y el tráfico de floods rara vez
baja aunque se implementen en muchos repetidores.

Esta es la limitación que viene a cubrir la Reserva de tiempo en el aire. Un repetidor siempre puede distinguir los dos. Y, aunque este
firmware obedece la norma vigente de MeshCore de hacer flood del tráfico sin ámbito. Ahora solo lo hará hasta el punto
que tú indiques.

<a id="es-4-airtime-reserve-the-setting-and-its-hard-limit"></a>

## 4. Reserva de tiempo en el aire: el ajuste y su límite estricto

**La idea:** cuando el canal se congestiona, deja de repetir floods sin ámbito, para que el tráfico con ámbito siga
pasando.

**El ajuste** es la parte del tiempo en el aire que se *mantiene libre* para floods con ámbito, en porcentaje:

```
set pces.reserve 80
```

significa "mantén libre el 80 %". La carga a la que solo queda libre ese 80 %, el 20 %, es **la línea**. Pasado el
límite estricto, se descarta todo flood sin ámbito. Los floods con ámbito nunca se descartan.

| `pces.reserve` | el límite estricto |
|---|---|
| 0 | desactivado |
| 70 | 30 % |
| 80 | 20 % |
| 90 | 10 % |
| 100 | 0 %: nunca se repite ningún flood sin ámbito |

<a id="es-5-fairness-the-busiest-senders-go-first"></a>

## 5. Equidad: los emisores más activos van primero

Descartar todos los floods sin ámbito de golpe es tosco: a menudo el canal está ocupado porque un nodo envía
demasiados floods (un nodo que hace advert cada pocos minutos, una app atascada en reintentos, un bot). Así que antes
del límite estricto, la reserva descarta primero solo a esos grandes emisores de floods.

A partir de **la mitad del límite estricto** (10 % de carga con `pces.reserve 80`), un flood sin ámbito se descarta si su **origen**
ya se ha repetido más que su **parte justa** en el último minuto. Los floods sin ámbito de todos los demás
se siguen repitiendo, hasta el límite estricto.

Esta etapa está activada por defecto. Para tener solo el límite estricto (todo flood sin ámbito descartado pasado él, nada
antes), desactívala:

```
set pces.reserve.fair off
```

Con ella activada hay un límite suave por origen además del límite estricto. Así, a medida que sube la carga, hay tres etapas:

| Carga (con `pces.reserve 80`) | Limitación | Floods sin ámbito |
|---|---|---|
| menos del 10 % | ninguna | todos repetidos |
| 10 a 20 % | primero los orígenes intensos | se frena a los emisores más activos; el resto se repite |
| más del 20 % | total | todos descartados |

<a id="es-what-a-source-is"></a>

### Qué es un "origen"

El repetidor no puede leer la mayoría de los paquetes (están cifrados), así que agrupa los floods por lo que muestra cada paquete:
la clave del emisor en los adverts y, si no, un hash corto de 1 byte del emisor o del canal más el primer repetidor por el que
pasó el flood. Cada grupo es un **origen**. Los verás en `get pces.reserve.top` como, por ejemplo,
`Key:1F2E3D4C` (una clave de advert) o `Sndr:7C>F7` (emisor 7C, retransmitido primero por F7).

<a id="es-what-a-fair-share-is"></a>

### Qué es una parte justa

El límite de cada origen es **el doble de lo que promedian los demás orígenes** en el último minuto.

Paso a paso, con cada flood ocupando 250 ms. En el último minuto se pidió al repetidor que repitiera
floods sin ámbito de cinco orígenes:

| Origen | Floods en el último minuto |
|---|---|
| A (un nodo atascado repitiendo adverts) | 40 |
| B | 6 |
| C | 4 |
| D | 2 |
| E | 8 |

Toma A. Los *otros* cuatro enviaron 6, 4, 2 y 8: un promedio de 5. El doble es **10**. Así que a A se le repiten 10 de sus
40 floods, y 30 se descartan.

Toma E. Los demás enviaron 40, 6, 4 y 2: un promedio de 13. El doble es 26. E envió 8, muy por debajo: todos
repetidos. B, C y D también están por debajo de los suyos.

| Origen | Los otros cuatro | Su promedio | × 2 = límite suave | Resultado |
|---|---|---|---|---|
| A | 6, 4, 2, 8 | 5 | **10** | 10 de 40 repetidos |
| B | 40, 4, 2, 8 | 13.5 | 27 | los 6 repetidos |
| C | 40, 6, 2, 8 | 14 | 28 | los 4 repetidos |
| D | 40, 6, 4, 8 | 14.5 | 29 | los 2 repetidos |
| E | 40, 6, 4, 2 | 13 | 26 | los 8 repetidos |

Dos cosas a tener en cuenta:

- **Solo se frena a A.** Los floods de A elevan los promedios de los demás, así que los nodos normales están lejos
  de sus límites suaves.
- **A no puede elevar su propio límite enviando más**, porque sus propios floods no entran en su promedio.

Dos reglas de seguridad:

- **Un mínimo.** Todo origen puede usar siempre 1.5 s de tiempo en el aire por minuto, unos 6 floods cortos. Si los
  demás estuvieran casi en silencio (1 flood cada uno), el doble de su promedio serían solo 2 floods; A sigue teniendo 6.
- **Solo, sin límite suave.** Un origen sin otros con los que compararse nunca se frena. Hasta que se alcanza el límite estricto.

Los límites suaves se cuentan en tiempo en el aire y no en floods, porque un paquete largo cuesta varias veces lo que uno
corto. Y el minuto es deslizante: los floods de A vuelven a pasar a medida que los más antiguos salen de los últimos 60 segundos.

<a id="es-6-an-example"></a>

## 6. Un ejemplo

Fijas `pces.reserve 80`. El límite estricto está en el 20 %, el límite suave de la etapa de orígenes intensos primero empieza en el 10 %. El origen A
envía mucho más que todos los demás; un nodo tranquilo Q envía de vez en cuando.

| Carga | Un flood sin ámbito de Q | Un flood sin ámbito de A | Cualquier flood con ámbito |
|---|---|---|---|
| 8 % | repetido | repetido (por debajo del 10 %: libre) | repetido |
| 14 % | repetido | **descartado**: A supera su parte justa | repetido |
| 26 % | **descartado**: pasada la línea | **descartado**: pasada la línea | repetido |

Con la carga del paso 2 (26 %), el repetidor está pasado el límite estricto: solo repite floods con ámbito. Cuando
el canal se calma por debajo del 20 %, vuelven los floods de Q; por debajo del 10 %, vuelven también los de A.

<a id="es-7-monitoring"></a>

## 7. Monitorización

**¿Está amenazada una reserva?** Los orígenes se cuentan aunque la función de reserva esté desactivada, así que puedes mirar antes de fijarla:

```
get pces.reserve.top
> Sndr:AA>F7 10000/2750/2750ms Key:1F2E3D4C 2000/2000/6750ms Chan:11>44 1500/1500/7000ms
```

Los tres orígenes sin ámbito más activos en el último minuto, cada uno como **demanda / reenviado / límite suave** en
milisegundos. Se oyeron cinco orígenes en el último minuto (los otros dos pidieron 1 s cada uno), 15.5 s
en total. `Sndr:AA>F7` pidió 10 s; los otros cuatro pidieron 5.5 s, un promedio de 1.375 s, así que su límite suave es
el doble, 2.75 s. Se le reenviaron exactamente 2.75 s: se le está frenando. `Key:1F2E3D4C` y `Chan:11>44`
pidieron mucho menos que sus límites suaves (los promedios de los demás incluyen los 10 s de AA), así que obtuvieron todo
lo que pidieron.

**Qué se descartó.** `get pces.reserve.stats` cuenta desde el último reinicio:

```
> reserve=80% fair=on pass_scoped=812 pass_unscoped=95 drop_heavy=37 drop_tx=0 drop_ch=212 airtime_saved=62250ms
```

- `pass_scoped` / `pass_unscoped`: floods que dejó pasar
- `drop_heavy=37`: floods sin ámbito descartados en la etapa de límite suave de orígenes intensos primero
- `drop_tx` / `drop_ch`: floods sin ámbito descartados pasado el límite estricto, según qué cifra lo superó (`tx` la propia
  transmisión, `ch` el canal)
- `airtime_saved`: el tiempo en el aire que todo eso le ahorró a este repetidor

<a id="es-8-scenarios-and-guidance"></a>

## 8. Escenarios y recomendaciones

- **Canal tranquilo (carga casi siempre por debajo del 10 %):** déjalo en 0.
- **Códigos de región en uso, con tráfico externo o sin configurar acaparando el canal:** `set pces.reserve 75` (orígenes
  intensos desde el 12.5 %, todo flood sin ámbito pasado el 25 %).
- **Nadie cerca de ti fija una región:** todo es sin ámbito, así que pasado el límite estricto esto descartaría todos los
  floods. Déjalo desactivado, o usa un valor bajo como `50` (orígenes intensos desde el 25 %, todo lo sin ámbito pasado el 50 %)
  para que actúe principalmente la etapa de límite suave de orígenes intensos.
- **Solo quieres la línea estricta, como en PCES v1.1.1:** `set pces.reserve.fair off`.
- **No estás seguro:** observa primero `get pces.reserve.load` y `get pces.reserve.top` durante una tarde con mucho tráfico.

Para deshacerlo:

```
set pces.reserve 0
```

El ajuste surte efecto de inmediato y se conserva tras los reinicios. Los contadores (`pass_scoped`,
`drop_heavy`, `airtime_saved`...) empiezan desde cero después de cada reinicio.

<a id="es-9-what-this-cant-do"></a>

## 9. Lo que esto no puede hacer

- **Detener un flood en toda la malla.** Descartar un flood aquí solo ahorra tiempo en el aire de este repetidor; los demás repetidores
  deciden por sí mismos.
- **Detener a un atacante deliberado.** Los hashes cortos de la mayoría de los paquetes no se pueden verificar, así que un emisor puede
  cambiarlos. La etapa de orígenes intensos se ocupa de nodos averiados y charlatanes.
- **Frenar los floods con ámbito de un nodo charlatán.** Aquí los floods con ámbito nunca se descartan.
- **Ver el canal completo.** La carga cuenta lo que decodifica este repetidor. Un sitio con ruido, o las colisiones,
  hacen que el canal real esté más ocupado de lo que indican las cifras.
- **Ajustes medidos.** Las cifras de esta guía son aritmética, todavía no resultados de una malla con mucho tráfico.
  Los informes sobre lo que funciona son bienvenidos.

</details>

<a id="translation-fr"></a>

<details>
<summary><b>Français (traduction automatique)</b></summary>

<a id="fr-airtime-reserve-for-regions"></a>

# Réserve de temps d'antenne pour les régions

<a id="fr-overview"></a>

## Vue d'ensemble
Ceci est un guide d'utilisation de `pces.reserve`, le réglage PCES qui réserve du temps d'antenne au trafic à portée définie (régions)
et décide quels floods un répéteur cesse de répéter lorsque son canal devient chargé, afin de préserver cette
allocation. Le réglage est désactivé par défaut. L'activer n'émet rien sur les ondes : il change seulement les floods que
ce répéteur retransmet.

La spécification complète se trouve ici : [region_reserve.md](region_reserve.md) ;

<a id="fr-1-what-a-repeater-does-with-a-flood"></a>

## 1. Ce qu'un répéteur fait d'un flood

Un *flood* est un paquet destiné à se propager dans tout le maillage : un advert, un message de canal, un message vers un
nœud dont la route n'est pas encore connue. Chaque répéteur qui entend un nouveau flood le répète une fois, de sorte qu'il se propage
saut par saut.

Chaque répétition coûte du **temps d'antenne** : le temps pendant lequel la radio du répéteur émet. Un flood court avec les
réglages américains courants (SF7, 62,5 kHz) prend environ un quart de seconde. Une seule radio à portée peut
émettre à la fois sans que les paquets entrent en collision ; le temps d'antenne est donc la ressource limitée du canal.

MeshCore permet toujours à un répéteur de *ne pas* répéter un flood. D'autres répéteurs peuvent encore le retransmettre ; ainsi,
abandonner un flood ici ne l'arrête pas partout : cela évite seulement que ce répéteur y consacre du temps d'antenne.

<a id="fr-2-evaluate-how-busy-is-the-channel-read-the-load"></a>

## 2. Évaluer : quelle est la charge du canal ? Lire la charge

Avant de modifier quoi que ce soit, évaluez l'état de votre temps d'antenne local. Cela se fait avec cette commande CLI :

```
get pces.reserve.load
```

Une réponse typique :

```
> 1min_load_tx=4200/30000ms 1min_load_ch=15600/60000ms
```

Les deux valeurs couvrent la **dernière minute** :

- `1min_load_tx=4200/30000ms` : ce répéteur a émis pendant 4,2 s au cours de la dernière minute. Son allocation est de 30 s
  (avec le rapport cyclique par défaut de MeshCore de 50 %, un répéteur peut émettre jusqu'à la moitié du temps). Sa
  propre émission est donc à **14 %** de son allocation.
- `1min_load_ch=15600/60000ms` : sa propre émission plus les paquets qu'il a reçus et décodés ont représenté 15,6 s des
  60 dernières secondes. Le canal, tel que ce répéteur l'entend, a donc été occupé **26 %** du temps.

La **charge** est la plus grande des deux : ici **26 %**. La suite de ce guide part de cette valeur.

À partir de quand le canal est-il chargé ? Les nœuds LoRa ne s'attendent pas les uns les autres de manière ordonnée ; les paquets commencent donc à entrer en collision
bien avant que le canal soit plein. Vers 20 à 30 % d'occupation, une part notable des paquets est déjà
perdue. En dessous de 10 %, il n'y a rien à gérer : laissez le réglage désactivé.

(La valeur `1min_load_ch` ne compte que les paquets que ce répéteur a pu décoder. Les collisions et les paquets trop
faibles pour être décodés ne comptent pas ; le canal réel est donc un peu plus chargé que ce qu'elle indique.)

<a id="fr-3-regions-giving-floods-a-scope"></a>

## 3. Régions : donner une portée aux floods

Les floods MeshCore peuvent porter un **code de région**, tel que `#us-nh`, défini par l'application et l'appareil compagnon de l'utilisateur final.
Un flood qui en porte un est *à portée définie* ; un flood qui n'en porte pas est *sans portée*. Les nœuds qui n'ont pas défini de région, ainsi que les anciens
firmwares, envoient des floods sans portée. Et, bien qu'un répéteur puisse être configuré pour un code de région, le firmware de répéteur MeshCore
par défaut retransmet malgré tout tous les floods. Les régions reposent donc sur l'adhésion volontaire des utilisateurs finaux. Et le trafic de floods
diminue rarement, même lorsqu'elles sont mises en œuvre sur de nombreux répéteurs.

C'est cette limitation que la réserve de temps d'antenne vient combler. Un répéteur sait toujours distinguer les deux. Et, si ce
firmware respecte la règle établie de MeshCore de retransmettre le trafic sans portée, il ne le fera désormais que jusqu'au seuil
que vous indiquez.

<a id="fr-4-airtime-reserve-the-setting-and-its-hard-limit"></a>

## 4. Réserve de temps d'antenne : le réglage et sa limite stricte

**Le principe :** lorsque le canal devient chargé, cesser de répéter les floods sans portée, afin que le trafic à portée définie continue
de passer.

**Le réglage** est la part du temps d'antenne à *garder libre* pour les floods à portée définie, en pourcentage :

```
set pces.reserve 80
```

signifie « garder 80 % libre ». La charge à laquelle il ne reste plus que ces 80 % de libre, 20 %, est **la ligne**. Au-delà de la
limite stricte, tout flood sans portée est abandonné. Les floods à portée définie ne sont jamais abandonnés.

| `pces.reserve` | la limite stricte |
|---|---|
| 0 | désactivé |
| 70 | 30 % |
| 80 | 20 % |
| 90 | 10 % |
| 100 | 0 % : aucun flood sans portée n'est jamais répété |

<a id="fr-5-fairness-the-busiest-senders-go-first"></a>

## 5. Équité : les émetteurs les plus actifs passent en premier

Abandonner tous les floods sans portée d'un coup est brutal : souvent, le canal est chargé à cause d'un seul nœud qui envoie
beaucoup trop de floods (un nœud qui émet un advert toutes les quelques minutes, une application bloquée en nouvelles tentatives, un bot). Ainsi, avant
la limite stricte, la réserve abandonne d'abord uniquement ces gros émetteurs de floods.

À partir de **la moitié de la limite stricte** (10 % de charge avec `pces.reserve 80`), un flood sans portée est abandonné si sa **source**
a déjà été répétée au-delà de sa **part équitable** au cours de la dernière minute. Les floods sans portée de tous les autres
sont encore répétés, jusqu'à la limite stricte.

Cette étape est activée par défaut. Pour n'avoir que la limite stricte (tout flood sans portée abandonné au-delà, rien
avant), désactivez-la :

```
set pces.reserve.fair off
```

Lorsqu'elle est activée, il existe une limite souple par source en plus de la limite stricte. Ainsi, à mesure que la charge augmente, trois étapes :

| Charge (avec `pces.reserve 80`) | Limitation | Floods sans portée |
|---|---|---|
| moins de 10 % | aucune | tous répétés |
| 10 à 20 % | sources lourdes d'abord | les émetteurs les plus actifs retenus ; les autres répétés |
| plus de 20 % | totale | tous abandonnés |

<a id="fr-what-a-source-is"></a>

### Ce qu'est une « source »

Le répéteur ne peut pas lire la plupart des paquets (ils sont chiffrés) ; il regroupe donc les floods selon ce que chaque paquet laisse voir :
la clé de l'émetteur pour les adverts, sinon un court hachage d'émetteur ou de canal sur 1 octet plus le premier répéteur par lequel le flood
est passé. Chaque groupe est une **source**. Vous les verrez dans `get pces.reserve.top` sous la forme, par exemple,
`Key:1F2E3D4C` (une clé d'advert) ou `Sndr:7C>F7` (émetteur 7C, relayé d'abord par F7).

<a id="fr-what-a-fair-share-is"></a>

### Ce qu'est une part équitable

La limite de chaque source est **le double de la moyenne des autres sources** sur la dernière minute.

Pas à pas, chaque flood prenant 250 ms. Au cours de la dernière minute, on a demandé au répéteur de répéter
des floods sans portée provenant de cinq sources :

| Source | Floods au cours de la dernière minute |
|---|---|
| A (un nœud bloqué qui renvoie des adverts) | 40 |
| B | 6 |
| C | 4 |
| D | 2 |
| E | 8 |

Prenons A. Les quatre *autres* en ont envoyé 6, 4, 2 et 8 : une moyenne de 5. Le double est **10**. A obtient donc la répétition de 10 de ses
40 floods, et 30 sont abandonnés.

Prenons E. Les autres en ont envoyé 40, 6, 4 et 2 : une moyenne de 13. Le double est 26. E en a envoyé 8, bien en dessous : tous
répétés. B, C et D sont eux aussi sous leur limite.

| Source | Les quatre autres | Leur moyenne | × 2 = limite souple | Résultat |
|---|---|---|---|---|
| A | 6, 4, 2, 8 | 5 | **10** | 10 sur 40 répétés |
| B | 40, 4, 2, 8 | 13,5 | 27 | les 6 répétés |
| C | 40, 6, 2, 8 | 14 | 28 | les 4 répétés |
| D | 40, 6, 4, 8 | 14,5 | 29 | les 2 répétés |
| E | 40, 6, 4, 2 | 13 | 26 | les 8 répétés |

Deux choses à remarquer :

- **Seul A est retenu.** Les floods de A font monter la moyenne des autres ; les nœuds ordinaires sont donc loin
  de leurs limites souples.
- **A ne peut pas relever sa propre limite en envoyant davantage**, car ses propres floods ne figurent pas dans sa moyenne.

Deux règles de sécurité :

- **Un minimum.** Chaque source peut toujours utiliser 1,5 s de temps d'antenne par minute, soit environ 6 floods courts. Si les
  autres étaient presque silencieuses (1 flood chacune), le double de leur moyenne ne serait que de 2 floods ; A en obtient tout de même 6.
- **Seule, pas de limite souple.** Une source sans autre source à laquelle se comparer n'est jamais retenue. Jusqu'à ce que la limite stricte soit atteinte.

Les limites souples sont comptées en temps d'antenne plutôt qu'en floods, car un paquet long coûte plusieurs fois un paquet
court. Et la minute est glissante : les floods de A passent à nouveau à mesure que les plus anciens sortent des 60 dernières secondes.

<a id="fr-6-an-example"></a>

## 6. Un exemple

Vous réglez `pces.reserve 80`. La limite stricte est à 20 %, la limite souple de l'étape « sources lourdes d'abord » commence à 10 %. La source A
envoie bien plus que tous les autres ; un nœud discret Q envoie de temps en temps.

| Charge | Un flood sans portée de Q | Un flood sans portée de A | Tout flood à portée définie |
|---|---|---|---|
| 8 % | répété | répété (moins de 10 % : libre) | répété |
| 14 % | répété | **abandonné** : A dépasse sa part équitable | répété |
| 26 % | **abandonné** : au-delà de la ligne | **abandonné** : au-delà de la ligne | répété |

Avec la charge de l'étape 2 (26 %), le répéteur est au-delà de la limite stricte : il ne répète que les floods à portée définie. À mesure que
le canal se calme sous 20 %, les floods de Q reviennent ; sous 10 %, ceux de A reviennent aussi.

<a id="fr-7-monitoring"></a>

## 7. Surveillance

**Une réserve est-elle menacée ?** Les sources sont comptées même lorsque la fonction de réserve est désactivée ; vous pouvez donc regarder avant de la régler :

```
get pces.reserve.top
> Sndr:AA>F7 10000/2750/2750ms Key:1F2E3D4C 2000/2000/6750ms Chan:11>44 1500/1500/7000ms
```

Les trois sources sans portée les plus actives au cours de la dernière minute, chacune sous la forme **demande / retransmis / limite souple** en
millisecondes. Cinq sources ont été entendues au cours de la dernière minute (les deux autres ont demandé 1 s chacune), 15,5 s
au total. `Sndr:AA>F7` a demandé 10 s ; les quatre autres ont demandé 5,5 s, une moyenne de 1,375 s, sa limite souple est donc
le double, 2,75 s. Elle a été retransmise exactement 2,75 s : elle est retenue. `Key:1F2E3D4C` et `Chan:11>44`
ont demandé bien moins que leurs limites souples (la moyenne des autres inclut les 10 s de AA) ; elles ont donc obtenu tout
ce qu'elles demandaient.

**Ce qui a été abandonné.** `get pces.reserve.stats` compte depuis le dernier redémarrage :

```
> reserve=80% fair=on pass_scoped=812 pass_unscoped=95 drop_heavy=37 drop_tx=0 drop_ch=212 airtime_saved=62250ms
```

- `pass_scoped` / `pass_unscoped` : floods qu'il a laissés passer
- `drop_heavy=37` : floods sans portée abandonnés à l'étape de limite souple « sources lourdes d'abord »
- `drop_tx` / `drop_ch` : floods sans portée abandonnés au-delà de la limite stricte, selon la valeur qui l'a franchie (`tx` sa propre
  émission, `ch` le canal)
- `airtime_saved` : le temps d'antenne que tout cela a économisé à ce répéteur

<a id="fr-8-scenarios-and-guidance"></a>

## 8. Scénarios et recommandations

- **Canal calme (charge surtout sous 10 %) :** laissez-le à 0.
- **Codes de région utilisés, trafic extérieur ou non configuré qui s'invite :** `set pces.reserve 75` (sources
  lourdes à partir de 12,5 %, tout flood sans portée au-delà de 25 %).
- **Personne autour de vous ne définit de région :** tout est sans portée ; au-delà de la limite stricte, cela abandonnerait donc tous
  les floods. Laissez-le désactivé, ou utilisez une valeur basse telle que `50` (sources lourdes à partir de 25 %, tout flood sans portée au-delà de 50 %)
  afin que ce soit surtout l'étape de limite souple « sources lourdes » qui agisse.
- **Vous voulez uniquement la ligne stricte, comme dans PCES v1.1.1 :** `set pces.reserve.fair off`.
- **En cas de doute :** surveillez d'abord `get pces.reserve.load` et `get pces.reserve.top` pendant une soirée chargée.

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
- **Arrêter un attaquant délibéré.** Les hachages courts de la plupart des paquets ne peuvent pas être vérifiés ; un émetteur peut donc
  les modifier. L'étape « sources lourdes » traite les nœuds défaillants et bavards.
- **Retenir les floods à portée définie d'un nœud bavard.** Les floods à portée définie ne sont jamais abandonnés ici.
- **Voir tout le canal.** La charge compte ce que ce répéteur décode. Un site bruité, ou les collisions,
  rendent le canal réel plus chargé que ne l'indiquent les valeurs.
- **Des réglages mesurés.** Les chiffres de ce guide sont de l'arithmétique, pas encore des résultats issus d'un maillage chargé.
  Les retours sur ce qui fonctionne sont les bienvenus.

</details>

<a id="translation-de"></a>

<details>
<summary><b>Deutsch (maschinelle Übersetzung)</b></summary>

<a id="de-airtime-reserve-for-regions"></a>

# Airtime-Reserve für Regionen

<a id="de-overview"></a>

## Überblick
Dies ist eine Anleitung für `pces.reserve`, die PCES-Einstellung, die Airtime für Traffic mit Scope (Regionen)
reserviert und entscheidet, welche Floods ein Repeater nicht mehr wiederholt, wenn sein Kanal ausgelastet ist, um diese
Zuteilung zu wahren. Die Einstellung ist standardmäßig aus. Wenn du sie einschaltest, wird nichts gesendet: Sie ändert nur, welche Floods
dieser Repeater weitergibt.

Die vollständige Spezifikation findest du hier: [region_reserve.md](region_reserve.md);

<a id="de-1-what-a-repeater-does-with-a-flood"></a>

## 1. Was ein Repeater mit einem Flood macht

Ein *Flood* ist ein Paket, das sich über das Mesh ausbreiten soll: ein Advert, eine Kanalnachricht, eine Nachricht an einen
Knoten, dessen Route noch nicht bekannt ist. Jeder Repeater, der einen neuen Flood hört, wiederholt ihn einmal, sodass er sich
Hop für Hop ausbreitet.

Jede Wiederholung kostet **Airtime**: die Zeit, in der das Funkmodul des Repeaters sendet. Ein kurzer Flood braucht bei den
üblichen US-Einstellungen (SF7, 62,5 kHz) etwa eine Viertelsekunde. Nur ein Funkgerät in Reichweite kann
gleichzeitig senden, ohne dass die Pakete kollidieren, daher ist Airtime die knappe Ressource des Kanals.

MeshCore erlaubt einem Repeater immer, einen Flood *nicht* zu wiederholen. Andere Repeater können ihn trotzdem weitergeben, daher
stoppt das Verwerfen eines Floods hier ihn nicht überall; es verhindert nur, dass dieser Repeater Airtime dafür aufwendet.

<a id="de-2-evaluate-how-busy-is-the-channel-read-the-load"></a>

## 2. Bewerten: Wie ausgelastet ist der Kanal? Die Last ablesen

Bevor du etwas änderst, bewerte, wie deine lokale Airtime aussieht. Das geht mit diesem CLI-Befehl:

```
get pces.reserve.load
```

Eine typische Antwort:

```
> 1min_load_tx=4200/30000ms 1min_load_ch=15600/60000ms
```

Beide Werte beziehen sich auf die **letzte Minute**:

- `1min_load_tx=4200/30000ms`: Dieser Repeater hat in der letzten Minute 4,2 s gesendet. Sein Kontingent beträgt 30 s
  (mit MeshCores Standard-Duty-Cycle von 50 % darf ein Repeater bis zur Hälfte der Zeit senden). Sein
  eigenes TX liegt also bei **14 %** seines Kontingents.
- `1min_load_ch=15600/60000ms`: Sein eigenes TX plus die Pakete, die er empfangen und dekodiert hat, kamen auf 15,6 s der letzten
  60 s. Der Kanal war also, so wie dieser Repeater ihn hört, **26 %** der Zeit belegt.

Die **Last** ist der größere der beiden Werte: hier **26 %**. Der Rest dieser Anleitung geht davon aus.

Wie viel ist viel? LoRa-Knoten warten nicht geordnet aufeinander, daher beginnen Pakete zu kollidieren,
lange bevor der Kanal voll ist. Bei etwa 20 bis 30 % Belegung geht bereits ein spürbarer Anteil der Pakete
verloren. Unter 10 % gibt es nichts zu regeln: Lass die Einstellung aus.

(Der Wert `1min_load_ch` zählt nur Pakete, die dieser Repeater dekodieren konnte. Kollisionen und Pakete, die zu
schwach zum Dekodieren sind, zählen nicht, daher ist der reale Kanal etwas stärker belegt, als angezeigt.)

<a id="de-3-regions-giving-floods-a-scope"></a>

## 3. Regionen: Floods einen Scope geben

MeshCore-Floods können einen **Regionscode** tragen, etwa `#us-nh`, gesetzt von der App und dem Companion-Gerät des Endnutzers.
Ein Flood mit Code hat einen *Scope*; ein Flood ohne Code ist *ohne Scope*. Knoten, die keine Region gesetzt haben, und ältere
Firmware senden Floods ohne Scope. Und obwohl ein Repeater für einen Regionscode konfiguriert werden kann, leitet die Standard-MeshCore-
Repeater-Firmware trotzdem alle Floods weiter. Dadurch sind Regionen für Endnutzer optional. Und der Flood-Traffic
sinkt selten, selbst wenn sie auf vielen Repeatern umgesetzt sind.

Diese Lücke füllt die Airtime-Reserve. Ein Repeater kann die beiden immer unterscheiden. Und obwohl diese
Firmware der geltenden MeshCore-Regel folgt, Traffic ohne Scope zu fluten, tut sie das jetzt nur noch bis zu dem Punkt,
den du festlegst.

<a id="de-4-airtime-reserve-the-setting-and-its-hard-limit"></a>

## 4. Airtime-Reserve: die Einstellung und ihr hartes Limit

**Die Idee:** Wenn der Kanal ausgelastet ist, keine Floods ohne Scope mehr wiederholen, damit Traffic mit Scope weiterhin
durchkommt.

**Die Einstellung** ist der Anteil der Airtime, der für Floods mit Scope *frei bleiben* soll, in Prozent:

```
set pces.reserve 80
```

bedeutet „80 % frei halten“. Die Last, bei der nur noch diese 80 % frei sind, 20 %, ist **die Grenze**. Jenseits des
harten Limits wird jeder Flood ohne Scope verworfen. Floods mit Scope werden nie verworfen.

| `pces.reserve` | das harte Limit |
|---|---|
| 0 | aus |
| 70 | 30 % |
| 80 | 20 % |
| 90 | 10 % |
| 100 | 0 %: Kein Flood ohne Scope wird je wiederholt |

<a id="de-5-fairness-the-busiest-senders-go-first"></a>

## 5. Fairness: Die aktivsten Sender zuerst

Alle Floods ohne Scope auf einmal zu verwerfen ist grob: Oft ist der Kanal ausgelastet, weil ein einziger Knoten
viel zu viele Floods sendet (ein Knoten, der alle paar Minuten ein Advert sendet, eine App, die in Wiederholungen hängt, ein Bot). Daher verwirft
die Reserve vor dem harten Limit zuerst nur diese Vielflooder.

Ab **der Hälfte des harten Limits** (10 % Last bei `pces.reserve 80`) wird ein Flood ohne Scope verworfen, wenn seine **Quelle**
in der letzten Minute bereits mehr als ihren **fairen Anteil** wiederholt bekommen hat. Die Floods ohne Scope aller anderen
werden weiterhin wiederholt, bis zum harten Limit.

Diese Stufe ist standardmäßig an. Wenn du nur das harte Limit willst (jeder Flood ohne Scope jenseits davon verworfen, nichts
davor), schalte sie aus:

```
set pces.reserve.fair off
```

Ist sie an, gibt es neben dem harten Limit auch ein weiches Limit pro Quelle. Mit steigender Last also drei Stufen:

| Last (bei `pces.reserve 80`) | Drosselung | Floods ohne Scope |
|---|---|---|
| unter 10 % | keine | alle wiederholt |
| 10 bis 20 % | aktive Quellen zuerst | die aktivsten Sender zurückgehalten; der Rest wiederholt |
| über 20 % | voll | alle verworfen |

<a id="de-what-a-source-is"></a>

### Was eine „Quelle“ ist

Der Repeater kann die meisten Pakete nicht lesen (sie sind verschlüsselt), daher gruppiert er Floods nach dem, was jedes Paket zeigt:
den Schlüssel des Senders bei Adverts, sonst einen kurzen 1-Byte-Sender- oder Kanal-Hash plus den ersten Repeater, den der Flood
durchlaufen hat. Jede Gruppe ist eine **Quelle**. Du siehst sie in `get pces.reserve.top` zum Beispiel als
`Key:1F2E3D4C` (ein Advert-Schlüssel) oder `Sndr:7C>F7` (Sender 7C, zuerst weitergeleitet von F7).

<a id="de-what-a-fair-share-is"></a>

### Was ein fairer Anteil ist

Das Limit jeder Quelle ist **das Doppelte des Durchschnitts der anderen Quellen** über die letzte Minute.

Schritt für Schritt, wobei jeder Flood 250 ms dauert. In der letzten Minute sollte der Repeater
Floods ohne Scope von fünf Quellen wiederholen:

| Quelle | Floods in der letzten Minute |
|---|---|
| A (ein Knoten, der in Advert-Wiederholungen hängt) | 40 |
| B | 6 |
| C | 4 |
| D | 2 |
| E | 8 |

Nimm A. Die *anderen* vier sendeten 6, 4, 2 und 8: im Durchschnitt 5. Das Doppelte davon ist **10**. A bekommt also 10 seiner
40 Floods wiederholt, und 30 werden verworfen.

Nimm E. Die anderen sendeten 40, 6, 4 und 2: im Durchschnitt 13. Das Doppelte davon ist 26. E sendete 8, deutlich darunter: alle
wiederholt. B, C und D liegen ebenfalls unter ihrem Limit.

| Quelle | Die anderen vier | Ihr Durchschnitt | × 2 = weiches Limit | Ergebnis |
|---|---|---|---|---|
| A | 6, 4, 2, 8 | 5 | **10** | 10 von 40 wiederholt |
| B | 40, 4, 2, 8 | 13,5 | 27 | alle 6 wiederholt |
| C | 40, 6, 2, 8 | 14 | 28 | alle 4 wiederholt |
| D | 40, 6, 4, 8 | 14,5 | 29 | alle 2 wiederholt |
| E | 40, 6, 4, 2 | 13 | 26 | alle 8 wiederholt |

Zwei Dinge fallen auf:

- **Nur A wird zurückgehalten.** As Flooding hebt die Durchschnitte der anderen, daher sind normale Knoten weit entfernt von
  ihren weichen Limits.
- **A kann sein eigenes Limit nicht durch mehr Senden erhöhen**, weil seine eigenen Floods nicht in seinem Durchschnitt stecken.

Zwei Sicherheitsregeln:

- **Ein Minimum.** Jede Quelle darf immer 1,5 s Airtime pro Minute nutzen, etwa 6 kurze Floods. Wären die
  anderen fast still (je 1 Flood), wäre das Doppelte ihres Durchschnitts nur 2 Floods; A bekommt trotzdem 6.
- **Allein kein weiches Limit.** Eine Quelle ohne andere zum Vergleich wird nie zurückgehalten. Bis das harte Limit erreicht ist.

Die weichen Limits werden in Airtime statt in Floods gezählt, weil ein langes Paket ein Mehrfaches eines kurzen
kostet. Und die Minute gleitet: As Floods gehen wieder durch, sobald seine älteren aus den letzten 60 Sekunden herausfallen.

<a id="de-6-an-example"></a>

## 6. Ein Beispiel

Du setzt `pces.reserve 80`. Das harte Limit liegt bei 20 %, das weiche Limit der Stufe „aktive Quellen zuerst“ beginnt bei 10 %. Quelle A
sendet weit mehr als alle anderen; ein ruhiger Knoten Q sendet ab und zu.

| Last | Ein Flood ohne Scope von Q | Ein Flood ohne Scope von A | Jeder Flood mit Scope |
|---|---|---|---|
| 8 % | wiederholt | wiederholt (unter 10 %: frei) | wiederholt |
| 14 % | wiederholt | **verworfen**: A liegt über seinem fairen Anteil | wiederholt |
| 26 % | **verworfen**: jenseits der Grenze | **verworfen**: jenseits der Grenze | wiederholt |

Mit der Last aus Schritt 2 (26 %) liegt der Repeater jenseits des harten Limits: Er wiederholt nur Floods mit Scope. Wenn
der Kanal unter 20 % ruhiger wird, kommen Qs Floods zurück; unter 10 % auch die von A.

<a id="de-7-monitoring"></a>

## 7. Überwachung

**Ist eine Reserve gefährdet?** Quellen werden auch bei ausgeschalteter Reserve gezählt, sodass du nachsehen kannst, bevor du sie setzt:

```
get pces.reserve.top
> Sndr:AA>F7 10000/2750/2750ms Key:1F2E3D4C 2000/2000/6750ms Chan:11>44 1500/1500/7000ms
```

Die drei aktivsten Quellen ohne Scope in der letzten Minute, jeweils als **Bedarf / weitergeleitet / weiches Limit** in
Millisekunden. In der letzten Minute wurden fünf Quellen gehört (die anderen beiden wollten je 1 s), insgesamt
15,5 s. `Sndr:AA>F7` wollte 10 s; die anderen vier wollten 5,5 s, im Durchschnitt 1,375 s, also ist sein weiches Limit
das Doppelte davon, 2,75 s. Es wurden genau 2,75 s weitergeleitet: Die Quelle wird zurückgehalten. `Key:1F2E3D4C` und `Chan:11>44`
wollten weit weniger als ihre weichen Limits (die Durchschnitte der anderen enthalten die 10 s von AA), also bekamen sie alles,
was sie wollten.

**Was verworfen wurde.** `get pces.reserve.stats` zählt seit dem letzten Neustart:

```
> reserve=80% fair=on pass_scoped=812 pass_unscoped=95 drop_heavy=37 drop_tx=0 drop_ch=212 airtime_saved=62250ms
```

- `pass_scoped` / `pass_unscoped`: Floods, die er durchgelassen hat
- `drop_heavy=37`: Floods ohne Scope, verworfen in der Stufe „aktive Quellen zuerst“ (weiches Limit)
- `drop_tx` / `drop_ch`: Floods ohne Scope, verworfen jenseits des harten Limits, je nachdem, welcher Wert es überschritten hat (`tx` eigenes
  Senden, `ch` der Kanal)
- `airtime_saved`: die Airtime, die all das diesem Repeater erspart hat

<a id="de-8-scenarios-and-guidance"></a>

## 8. Szenarien und Empfehlungen

- **Ruhiger Kanal (Last meist unter 10 %):** Lass es bei 0.
- **Regionscodes in Gebrauch, Traffic von außen oder unkonfigurierter Traffic drängt herein:** `set pces.reserve 75` (aktive
  Quellen ab 12,5 %, jeder Flood ohne Scope ab 25 %).
- **Niemand in deiner Nähe setzt eine Region:** Alles ist ohne Scope, daher würde dies jenseits des harten Limits jeden
  Flood verwerfen. Lass es aus, oder nimm einen niedrigen Wert wie `50` (aktive Quellen ab 25 %, alle ohne Scope ab 50 %),
  damit hauptsächlich die Stufe mit dem weichen Limit für aktive Quellen greift.
- **Du willst nur die harte Grenze, wie in PCES v1.1.1:** `set pces.reserve.fair off`.
- **Nicht sicher:** Beobachte zuerst `get pces.reserve.load` und `get pces.reserve.top` über einen geschäftigen Abend.

Zum Rückgängigmachen:

```
set pces.reserve 0
```

Die Einstellung wirkt sofort und bleibt über Neustarts erhalten. Die Zähler (`pass_scoped`,
`drop_heavy`, `airtime_saved`...) beginnen nach jedem Neustart bei null.

<a id="de-9-what-this-cant-do"></a>

## 9. Was das nicht kann

- **Einen Flood im ganzen Mesh stoppen.** Einen Flood hier zu verwerfen spart nur die Airtime dieses Repeaters; andere Repeater
  entscheiden selbst.
- **Einen absichtlichen Angreifer stoppen.** Die kurzen Hashes in den meisten Paketen lassen sich nicht prüfen, daher kann ein Sender
  sie ändern. Die Stufe für aktive Quellen kümmert sich um defekte und gesprächige Knoten.
- **Floods mit Scope eines gesprächigen Knotens zurückhalten.** Floods mit Scope werden hier nie verworfen.
- **Den ganzen Kanal sehen.** Die Last zählt, was dieser Repeater dekodiert. Ein verrauschter Standort oder Kollisionen
  machen den realen Kanal stärker belegt, als die Werte angeben.
- **Gemessene Einstellungen.** Die Zahlen in dieser Anleitung sind Rechnungen, noch keine Ergebnisse aus einem ausgelasteten Mesh.
  Berichte darüber, was funktioniert, sind willkommen.

</details>

<a id="translation-ja"></a>

<details>
<summary><b>日本語（機械翻訳）</b></summary>

<a id="ja-airtime-reserve-for-regions"></a>

# リージョン向けエアタイム予約

<a id="ja-overview"></a>

## 概要
これは `pces.reserve` のユーザーガイドです。この設定は、スコープ付きトラフィック（リージョン）のためにエアタイムを予約し、
チャネルが混雑したときにこの割り当てを守るため、リピーターがどの flood の中継をやめるかを決める PCES の設定です。
この設定は既定でオフです。オンにしても電波には何も送信されません。この
リピーターがどの flood を中継するかが変わるだけです。

完全な仕様はこちらにあります: [region_reserve.md](region_reserve.md);

<a id="ja-1-what-a-repeater-does-with-a-flood"></a>

## 1. リピーターは flood をどう扱うか

*flood* とは、メッシュ全体に広がることを意図したパケットです。advert、チャネルメッセージ、まだ経路が分かっていない
ノードへのメッセージなどがこれにあたります。新しい flood を受信した各リピーターはそれを一度だけ中継するので、
flood はホップごとに広がっていきます。

中継のたびに**エアタイム**、つまりリピーターの無線機が送信している時間を消費します。米国で一般的な設定
（SF7、62.5 kHz）では、短い flood は約 4 分の 1 秒かかります。パケットを衝突させずに送信できるのは、
通信範囲内で一度に 1 台の無線機だけなので、エアタイムはチャネルの限られた資源です。

MeshCore では、リピーターが flood を中継*しない*ことが常に許されています。ほかのリピーターがそれを中継することもあるので、
ここで flood を破棄してもどこでも止まるわけではありません。このリピーターがそれにエアタイムを使わなくなるだけです。

<a id="ja-2-evaluate-how-busy-is-the-channel-read-the-load"></a>

## 2. 評価: チャネルはどのくらい混雑しているか？ 負荷を読む

何かを変更する前に、ローカルのエアタイムの状況を評価してください。これは次の CLI コマンドで行えます。

```
get pces.reserve.load
```

典型的な応答:

```
> 1min_load_tx=4200/30000ms 1min_load_ch=15600/60000ms
```

どちらの数値も**直近 1 分間**を対象とします。

- `1min_load_tx=4200/30000ms`: このリピーターは直近 1 分間に 4.2 秒送信しました。許容量は 30 秒です
  （MeshCore の既定のデューティサイクル 50% では、リピーターは最大で時間の半分まで送信できます）。したがって、
  自身の TX は許容量の **14 %** です。
- `1min_load_ch=15600/60000ms`: 自身の TX に、受信してデコードしたパケットを加えると、直近 60 秒のうち 15.6 秒に
  なりました。したがって、このリピーターから聞こえる範囲では、チャネルは時間の **26 %** 混雑していました。

**負荷**は、この 2 つのうち大きいほうです。ここでは **26 %** です。このガイドの以降の説明はこの値に基づきます。

どのくらいなら混雑と言えるでしょうか？ LoRa ノードは互いに整然と待ち合わせるわけではないので、チャネルが一杯になる
ずっと前からパケットは衝突し始めます。混雑率 20〜30 % あたりで、すでにかなりの割合のパケットが失われています。
10 % 未満なら管理すべきことはありません。設定はオフのままにしてください。

（`1min_load_ch` の数値は、このリピーターがデコードできたパケットだけを数えます。衝突したパケットや、弱すぎて
デコードできないパケットは数えられないので、実際のチャネルは表示よりも少し混雑しています。）

<a id="ja-3-regions-giving-floods-a-scope"></a>

## 3. リージョン: flood にスコープを与える

MeshCore の flood は、エンドユーザーのアプリとコンパニオンデバイスが設定する `#us-nh` のような**リージョンコード**を持つことができます。
リージョンコードを持つ flood は*スコープ付き*、持たない flood は*スコープなし*です。リージョンを設定していないノードや古い
ファームウェアは、スコープなしの flood を送信します。また、リピーターにリージョンコードを設定できるものの、既定の MeshCore
リピーターファームウェアはそれでもすべての flood を転送します。このため、リージョンはエンドユーザーの任意参加となります。そして、多くのリピーターに
導入されても、flood トラフィックが減ることはめったにありません。

この限界を補うのが Airtime Reserve です。リピーターは常にこの 2 つを区別できます。そして、この
ファームウェアは、スコープなしトラフィックを flood するという MeshCore の従来からの決まりに従います。ただし今後は、
指定した点までに限ってそうします。

<a id="ja-4-airtime-reserve-the-setting-and-its-hard-limit"></a>

## 4. Airtime Reserve: 設定とそのハードリミット

**考え方:** チャネルが混雑したら、スコープなしの flood の中継をやめ、スコープ付きトラフィックが引き続き
届くようにします。

**設定値**は、スコープ付き flood のために*空けておく*エアタイムの割合で、単位はパーセントです。

```
set pces.reserve 80
```

は「80 % を空けておく」という意味です。その 80 % だけが空いている状態になる負荷、つまり 20 % が**ライン**です。
ハードリミットを超えると、スコープなしの flood はすべて破棄されます。スコープ付きの flood が破棄されることはありません。

| `pces.reserve` | ハードリミット |
|---|---|
| 0 | オフ |
| 70 | 30 % |
| 80 | 20 % |
| 90 | 10 % |
| 100 | 0 %: スコープなしの flood は一切中継されません |

<a id="ja-5-fairness-the-busiest-senders-go-first"></a>

## 5. 公平性: 最も多く送信している送信元から先に

スコープなしの flood を一度にすべて破棄するのは大ざっぱです。チャネルの混雑は、1 つのノードが
あまりにも多くの flood を送信していることが原因であることがよくあります（数分ごとに advert するノード、再試行から抜け出せないアプリ、ボットなど）。そこで
リザーブは、ハードリミットに達する前に、まずそうした大量 flood 送信元だけを破棄します。

**ハードリミットの半分**（`pces.reserve 80` では負荷 10 %）から、スコープなしの flood は、その**送信元**が
直近 1 分間にすでに**公平な取り分**を超えて中継されている場合に破棄されます。それ以外の送信元のスコープなし
flood は、ハードリミットまでは引き続き中継されます。

この段階は既定でオンです。ハードリミットだけにする（それを超えるとスコープなしの flood をすべて破棄し、それ以前は何もしない）には、
オフにしてください。

```
set pces.reserve.fair off
```

オンにすると、ハードリミットに加えて送信元ごとのソフトリミットがかかります。したがって、負荷が上がるにつれて 3 つの段階があります。

| 負荷（`pces.reserve 80` の場合） | 抑制 | スコープなしの flood |
|---|---|---|
| 10 % 未満 | なし | すべて中継 |
| 10〜20 % | 大量送信元から先に | 最も多く送信している送信元を抑制、残りは中継 |
| 20 % 超 | 全面 | すべて破棄 |

<a id="ja-what-a-source-is"></a>

### 「送信元」とは

リピーターはほとんどのパケットを読めない（暗号化されている）ので、各パケットから見える情報で flood をグループ分けします。
advert の場合は送信者の鍵、それ以外の場合は 1 バイトの短い送信者ハッシュまたはチャネルハッシュと、その flood が最初に
通過したリピーターの組み合わせです。各グループが 1 つの**送信元**です。`get pces.reserve.top` では、たとえば
`Key:1F2E3D4C`（advert の鍵）や `Sndr:7C>F7`（送信者 7C、最初の中継は F7）のように表示されます。

<a id="ja-what-a-fair-share-is"></a>

### 公平な取り分とは

各送信元の上限は、直近 1 分間の**ほかの送信元の平均の 2 倍**です。

すべての flood が 250 ms かかるものとして、順を追って見ていきます。直近 1 分間に、リピーターは 5 つの送信元からの
スコープなし flood の中継を求められました。

| 送信元 | 直近 1 分間の flood 数 |
|---|---|
| A（advert を繰り返し続けるノード） | 40 |
| B | 6 |
| C | 4 |
| D | 2 |
| E | 8 |

A を見てみます。*ほかの* 4 つは 6、4、2、8 を送信しました。平均は 5 です。その 2 倍は **10** です。したがって A は
40 の flood のうち 10 が中継され、30 が破棄されます。

E を見てみます。ほかの送信元は 40、6、4、2 を送信しました。平均は 13 です。その 2 倍は 26 です。E は 8 を送信しており、十分に下回っています。すべて
中継されます。B、C、D もそれぞれの上限を下回っています。

| 送信元 | ほかの 4 つ | その平均 | × 2 = ソフトリミット | 結果 |
|---|---|---|---|---|
| A | 6, 4, 2, 8 | 5 | **10** | 40 のうち 10 を中継 |
| B | 40, 4, 2, 8 | 13.5 | 27 | 6 すべて中継 |
| C | 40, 6, 2, 8 | 14 | 28 | 4 すべて中継 |
| D | 40, 6, 4, 8 | 14.5 | 29 | 2 すべて中継 |
| E | 40, 6, 4, 2 | 13 | 26 | 8 すべて中継 |

注目すべき点が 2 つあります。

- **抑制されるのは A だけです。** A の flood がほかの送信元の平均を引き上げるので、通常のノードはソフトリミットに
  まったく届きません。
- **A は送信を増やしても自分の上限を上げられません。** A 自身の flood は A の平均に含まれないからです。

安全のためのルールが 2 つあります。

- **最低保証。** どの送信元も、1 分あたり 1.5 秒のエアタイム（短い flood で約 6 個）は常に使えます。ほかの送信元が
  ほとんど沈黙している場合（それぞれ 1 flood）、平均の 2 倍はわずか 2 flood ですが、A にはそれでも 6 が認められます。
- **単独ならソフトリミットなし。** 比較対象となるほかの送信元がない送信元は、決して抑制されません。ハードリミットに達するまでは。

ソフトリミットは flood 数ではなくエアタイムで数えます。長いパケットは短いパケットの数倍のコストがかかるからです。
また、1 分間の枠はスライドします。A の古い flood が直近 60 秒から外れるにつれて、A の flood は再び中継されるようになります。

<a id="ja-6-an-example"></a>

## 6. 例

`pces.reserve 80` を設定したとします。ハードリミットは 20 %、大量送信元から先に抑制する段階のソフトリミットは 10 % から始まります。送信元 A
はほかのどの送信元よりもはるかに多く送信しており、静かなノード Q はときどき送信します。

| 負荷 | Q からのスコープなし flood | A からのスコープなし flood | スコープ付き flood |
|---|---|---|---|
| 8 % | 中継 | 中継（10 % 未満: 制限なし） | 中継 |
| 14 % | 中継 | **破棄**: A は公平な取り分を超えている | 中継 |
| 26 % | **破棄**: ラインを超えている | **破棄**: ラインを超えている | 中継 |

ステップ 2 の負荷（26 %）では、リピーターはハードリミットを超えており、スコープ付きの flood だけを中継しています。
チャネルが静かになって 20 % を下回ると Q の flood が戻り、10 % を下回ると A の flood も戻ります。

<a id="ja-7-monitoring"></a>

## 7. 監視

**リザーブは脅かされているか？** 送信元はリザーブ機能が無効でも数えられるので、設定する前に確認できます。

```
get pces.reserve.top
> Sndr:AA>F7 10000/2750/2750ms Key:1F2E3D4C 2000/2000/6750ms Chan:11>44 1500/1500/7000ms
```

直近 1 分間で最も多かったスコープなしの送信元 3 つが、それぞれ**要求 / 転送 / ソフトリミット**（単位はミリ秒）として
表示されます。直近 1 分間に 5 つの送信元が受信され（ほかの 2 つはそれぞれ 1 秒を要求）、合計 15.5 秒でした。
`Sndr:AA>F7` は 10 秒を要求しました。ほかの 4 つは 5.5 秒、平均 1.375 秒を要求したので、そのソフトリミットは
その 2 倍の 2.75 秒です。転送されたのはちょうど 2.75 秒で、抑制されています。`Key:1F2E3D4C` と `Chan:11>44`
は、ソフトリミットよりはるかに少ない量しか要求しなかった（ほかの送信元の平均に AA の 10 秒が含まれる）ので、要求したものを
すべて受け取りました。

**何が破棄されたか。** `get pces.reserve.stats` は前回の再起動からの件数を数えます。

```
> reserve=80% fair=on pass_scoped=812 pass_unscoped=95 drop_heavy=37 drop_tx=0 drop_ch=212 airtime_saved=62250ms
```

- `pass_scoped` / `pass_unscoped`: 通過させた flood
- `drop_heavy=37`: 大量送信元から先に抑制するソフトリミット段階で破棄されたスコープなしの flood
- `drop_tx` / `drop_ch`: ハードリミットを超えて破棄されたスコープなしの flood。どちらの数値が超えたかで分けています（`tx` は自身の
  送信、`ch` はチャネル）
- `airtime_saved`: これらすべてによってこのリピーターが節約したエアタイム

<a id="ja-8-scenarios-and-guidance"></a>

## 8. シナリオとガイダンス

- **静かなチャネル（負荷がほぼ 10 % 未満）:** 0 のままにしてください。
- **リージョンコードが使われており、外部や未設定のトラフィックが押し寄せている:** `set pces.reserve 75`（大量
  送信元は 12.5 % から、スコープなしの flood はすべて 25 % 超で）。
- **周囲で誰もリージョンを設定していない:** すべてがスコープなしなので、ハードリミットを超えるとすべての
  flood が破棄されます。オフのままにするか、`50` のような低い値（大量送信元は 25 % から、スコープなしはすべて 50 % 超で）を使い、
  主に大量送信元のソフトリミット段階が働くようにしてください。
- **PCES v1.1.1 のようにハードラインだけにしたい:** `set pces.reserve.fair off`。
- **よく分からない:** まず混雑する夕方の時間帯に `get pces.reserve.load` と `get pces.reserve.top` を観察してください。

元に戻すには:

```
set pces.reserve 0
```

設定はすぐに有効になり、再起動後も保持されます。カウンター（`pass_scoped`、
`drop_heavy`、`airtime_saved`...）は再起動のたびにゼロから始まります。

<a id="ja-9-what-this-cant-do"></a>

## 9. これにできないこと

- **メッシュ全体で flood を止めること。** ここで flood を破棄しても、節約できるのはこのリピーターのエアタイムだけです。ほかのリピーターは
  それぞれ独自に判断します。
- **意図的な攻撃者を止めること。** ほとんどのパケットに含まれる短いハッシュは検証できないので、送信者は
  それを変えることができます。大量送信元の段階が対処するのは、故障したノードやおしゃべりなノードです。
- **おしゃべりなノードのスコープ付き flood を抑制すること。** ここではスコープ付きの flood が破棄されることはありません。
- **チャネル全体を把握すること。** 負荷はこのリピーターがデコードしたものを数えます。ノイズの多い設置場所や衝突があると、
  実際のチャネルは数値よりも混雑しています。
- **実測に基づく設定。** このガイドの数値は計算によるもので、混雑したメッシュでの結果ではまだありません。
  うまくいった事例の報告を歓迎します。

</details>

<a id="translation-zh"></a>

<details>
<summary><b>简体中文（机器翻译）</b></summary>

<a id="zh-airtime-reserve-for-regions"></a>

# 为区域预留空口时间

<a id="zh-overview"></a>

## 概述
这是 `pces.reserve` 的用户指南。该 PCES 设置为有范围的流量（区域）预留空口时间，
并在信道繁忙时决定中继器停止转发哪些 flood，以保住这部分预留。
该设置默认关闭。开启它不会在空中发送任何内容：它只改变本中继器转发哪些 flood。

完整规范见：[region_reserve.md](region_reserve.md)；

<a id="zh-1-what-a-repeater-does-with-a-flood"></a>

## 1. 中继器如何处理 flood

*flood* 是一种要在整个 mesh 中扩散的数据包：advert、信道消息、发往尚不知道路由的节点的消息。
每个听到新 flood 的中继器会转发它一次，因此它逐跳扩散。

每次转发都要消耗**空口时间**：即中继器的电台处于发射状态的时间。在美国常用设置
（SF7，62.5 kHz）下，一个短 flood 大约需要四分之一秒。在覆盖范围内，同一时间只能有一台电台
发射而不发生数据包碰撞，所以空口时间是信道的有限资源。

MeshCore 始终允许中继器*不*转发某个 flood。其他中继器仍可能把它传下去，所以
在这里丢弃一个 flood 并不会让它在各处都停止；它只是让本中继器不再为它花费空口时间。

<a id="zh-2-evaluate-how-busy-is-the-channel-read-the-load"></a>

## 2. 评估：信道有多忙？读取负载

在更改任何设置之前，先评估你本地的空口时间情况。可以用这条 CLI 命令完成：

```
get pces.reserve.load
```

典型的回答：

```
> 1min_load_tx=4200/30000ms 1min_load_ch=15600/60000ms
```

两个数字都覆盖**最近一分钟**：

- `1min_load_tx=4200/30000ms`：本中继器在最近一分钟内发射了 4.2 秒。它的允许值是 30 秒
  （按 MeshCore 默认 50% 的占空比，中继器最多可以在一半的时间里发射）。所以它
  自身的 TX 达到其允许值的 **14 %**。
- `1min_load_ch=15600/60000ms`：它自身的 TX 加上它接收并解码的数据包，在最近 60 秒中合计 15.6 秒。
  所以从本中继器听到的情况来看，信道有 **26 %** 的时间处于繁忙状态。

**负载**取两者中较大的一个：这里是 **26 %**。本指南其余部分都以它为依据。

多忙才算忙？LoRa 节点之间不会有序地相互等待，所以远在信道占满之前数据包就开始碰撞。
大约在 20 % 到 30 % 繁忙时，已经有相当一部分数据包
丢失。低于 10 % 时，没有什么需要管理的：保持该设置关闭即可。

（`1min_load_ch` 这个数字只统计本中继器能够解码的数据包。碰撞以及太弱而无法解码的数据包
不计入，所以实际信道比它显示的要稍忙一些。）

<a id="zh-3-regions-giving-floods-a-scope"></a>

## 3. 区域：给 flood 一个范围

MeshCore flood 可以携带一个**区域代码**，例如 `#us-nh`，由最终用户的 app 和配套设备设置。
带有区域代码的 flood 是*有范围的*；没有的则是*无范围的*。未设置区域的节点以及较旧的
固件，发送的是无范围的 flood。而且，虽然中继器可以配置区域代码，默认的 MeshCore
中继器固件仍然会转发所有 flood。这使得区域成为最终用户自愿选用的功能。即使在许多中继器上实施，
flood 流量也很少因此下降。

这正是空口时间预留要弥补的局限。中继器总能区分这两类 flood。而且，虽然本
固件遵循 MeshCore 一贯的转发无范围流量的规则。它现在只会在你指定的限度内
这样做。

<a id="zh-4-airtime-reserve-the-setting-and-its-hard-limit"></a>

## 4. 空口时间预留：设置及其硬限制

**思路：**当信道变忙时，停止转发无范围的 flood，使有范围的流量能继续
通过。

**该设置**是为有范围的 flood *保持空闲*的空口时间份额，以百分比表示：

```
set pces.reserve 80
```

意思是“保持 80 % 空闲”。只剩这 80 % 空闲时的负载，即 20 %，就是**这条线**。超过
硬限制后，每个无范围的 flood 都会被丢弃。有范围的 flood 永远不会被丢弃。

| `pces.reserve` | 硬限制 |
|---|---|
| 0 | 关闭 |
| 70 | 30 % |
| 80 | 20 % |
| 90 | 10 % |
| 100 | 0 %：任何无范围的 flood 都不会被转发 |

<a id="zh-5-fairness-the-busiest-senders-go-first"></a>

## 5. 公平性：最繁忙的发送方先被限制

一次性丢弃所有无范围的 flood 过于粗暴：信道繁忙往往是因为某一个节点发送了
过多的 flood（每隔几分钟就发 advert 的节点、卡在重试中的 app、机器人）。所以在
达到硬限制之前，预留功能先只丢弃这些重度 flood 发送方的流量。

从**硬限制的一半**开始（在 `pces.reserve 80` 下为 10 % 负载），如果某个无范围 flood 的**来源**
在最近一分钟内被转发的量已超过其**公平份额**，该 flood 就会被丢弃。其他所有人的无范围
flood 仍会被转发，直到达到硬限制。

这一阶段默认开启。若只想要硬限制（超过它就丢弃每个无范围的 flood，在此之前什么都不丢），
将其关闭：

```
set pces.reserve.fair off
```

开启时，除了硬限制之外，还有按来源计算的软限制。因此，随着负载上升，分为三个阶段：

| 负载（在 `pces.reserve 80` 下） | 限流 | 无范围的 flood |
|---|---|---|
| 低于 10 % | 无 | 全部转发 |
| 10 % 到 20 % | 先限制重度来源 | 最繁忙的发送方被压制；其余转发 |
| 高于 20 % | 完全 | 全部丢弃 |

<a id="zh-what-a-source-is"></a>

### 什么是“来源”

中继器无法读取大多数数据包（它们是加密的），所以它按每个数据包显示的内容对 flood 分组：
对 advert 用发送方的密钥，否则用 1 字节的短发送方或信道哈希，再加上该 flood
经过的第一个中继器。每一组就是一个**来源**。你会在 `get pces.reserve.top` 中看到它们，例如
`Key:1F2E3D4C`（一个 advert 密钥）或 `Sndr:7C>F7`（发送方 7C，首先由 F7 中继）。

<a id="zh-what-a-fair-share-is"></a>

### 什么是公平份额

每个来源的限额是最近一分钟内**其他来源平均值的两倍**。

逐步说明，假设每个 flood 占用 250 ms。在最近一分钟内，中继器被要求转发
来自五个来源的无范围 flood：

| 来源 | 最近一分钟的 flood 数 |
|---|---|
| A（一个卡在反复发送 advert 的节点） | 40 |
| B | 6 |
| C | 4 |
| D | 2 |
| E | 8 |

以 A 为例。*其他*四个分别发送了 6、4、2 和 8：平均为 5。两倍即 **10**。所以 A 的
40 个 flood 中有 10 个被转发，30 个被丢弃。

以 E 为例。其他来源发送了 40、6、4 和 2：平均为 13。两倍即 26。E 发送了 8，远低于此：全部
转发。B、C 和 D 也都低于各自的限额。

| 来源 | 其他四个 | 它们的平均值 | × 2 = 软限制 | 结果 |
|---|---|---|---|---|
| A | 6, 4, 2, 8 | 5 | **10** | 40 个中转发 10 个 |
| B | 40, 4, 2, 8 | 13.5 | 27 | 6 个全部转发 |
| C | 40, 6, 2, 8 | 14 | 28 | 4 个全部转发 |
| D | 40, 6, 4, 8 | 14.5 | 29 | 2 个全部转发 |
| E | 40, 6, 4, 2 | 13 | 26 | 8 个全部转发 |

需要注意两点：

- **只有 A 被压制。**A 的大量 flood 抬高了其他来源的平均值，所以普通节点远远达不到
  各自的软限制。
- **A 无法通过发送更多来提高自己的限额**，因为它自己的 flood 不计入它的平均值。

两条安全规则：

- **最低额度。**每个来源始终可以每分钟使用 1.5 秒空口时间，约 6 个短 flood。如果
  其他来源几乎沉默（各 1 个 flood），它们平均值的两倍只有 2 个 flood；A 仍可得到 6 个。
- **单独一个来源时，没有软限制。**没有其他来源可比较的来源永远不会被压制。直到达到硬限制为止。

软限制按空口时间而不是 flood 数计算，因为一个长数据包的代价是短数据包的
好几倍。而且这一分钟是滑动的：随着 A 较早的 flood 移出最近 60 秒，A 的 flood 又会重新通过。

<a id="zh-6-an-example"></a>

## 6. 示例

你设置了 `pces.reserve 80`。硬限制在 20 %，先限制重度来源阶段的软限制从 10 % 开始。来源 A
发送的量远多于其他所有人；一个安静的节点 Q 偶尔发送。

| 负载 | 来自 Q 的无范围 flood | 来自 A 的无范围 flood | 任何有范围的 flood |
|---|---|---|---|
| 8 % | 转发 | 转发（低于 10 %：不受限） | 转发 |
| 14 % | 转发 | **丢弃**：A 超出了其公平份额 | 转发 |
| 26 % | **丢弃**：超过了这条线 | **丢弃**：超过了这条线 | 转发 |

按第 2 步的负载（26 %），中继器已超过硬限制：它只转发有范围的 flood。随着
信道安静到 20 % 以下，Q 的 flood 恢复转发；低于 10 % 时，A 的也恢复。

<a id="zh-7-monitoring"></a>

## 7. 监控

**预留是否受到威胁？**即使预留功能被禁用，来源也会被统计，所以你可以在设置之前先查看：

```
get pces.reserve.top
> Sndr:AA>F7 10000/2750/2750ms Key:1F2E3D4C 2000/2000/6750ms Chan:11>44 1500/1500/7000ms
```

最近一分钟内最繁忙的三个无范围来源，每个以**需求 / 已转发 / 软限制**表示，单位为
毫秒。最近一分钟共听到五个来源（另外两个各请求了 1 秒），合计
15.5 秒。`Sndr:AA>F7` 请求了 10 秒；其他四个请求了 5.5 秒，平均 1.375 秒，所以它的软限制是
其两倍，即 2.75 秒。它恰好被转发了 2.75 秒：它正在被压制。`Key:1F2E3D4C` 和 `Chan:11>44`
请求的量远低于各自的软限制（其他来源的平均值包含 AA 的 10 秒），所以它们请求的
全部都得到了转发。

**丢弃了什么。**`get pces.reserve.stats` 统计自上次重启以来的数据：

```
> reserve=80% fair=on pass_scoped=812 pass_unscoped=95 drop_heavy=37 drop_tx=0 drop_ch=212 airtime_saved=62250ms
```

- `pass_scoped` / `pass_unscoped`：它放行的 flood
- `drop_heavy=37`：在先限制重度来源的软限制阶段丢弃的无范围 flood
- `drop_tx` / `drop_ch`：超过硬限制后丢弃的无范围 flood，按越限的数字区分（`tx` 为自身
  发射，`ch` 为信道）
- `airtime_saved`：以上所有丢弃为本中继器节省的空口时间

<a id="zh-8-scenarios-and-guidance"></a>

## 8. 场景与建议

- **安静的信道（负载大多低于 10 %）：**保持为 0。
- **正在使用区域代码，外部或未配置的流量挤进来：**`set pces.reserve 75`（从 12.5 % 起
  限制重度来源，超过 25 % 丢弃每个无范围的 flood）。
- **你附近没有人设置区域：**所有流量都是无范围的，所以超过硬限制后这会丢弃每个
  flood。保持关闭，或使用较低的值，例如 `50`（从 25 % 起限制重度来源，超过 50 % 丢弃所有无范围 flood），
  这样主要由重度来源软限制阶段起作用。
- **你只想要硬线，如 PCES v1.1.1 中那样：**`set pces.reserve.fair off`。
- **不确定：**先在一个繁忙的晚上观察 `get pces.reserve.load` 和 `get pces.reserve.top`。

撤销：

```
set pces.reserve 0
```

该设置立即生效，并在重启后保留。计数器（`pass_scoped`、
`drop_heavy`、`airtime_saved`……）在每次重启后从零开始。

<a id="zh-9-what-this-cant-do"></a>

## 9. 它做不到的事

- **在整个 mesh 范围内阻止 flood。**在这里丢弃 flood 只节省本中继器的空口时间；其他中继器
  自行决定。
- **阻止蓄意的攻击者。**大多数数据包中的短哈希无法校验，所以发送方可以
  更改它们。重度来源阶段应对的是故障节点和话多的节点。
- **压制话多节点的有范围 flood。**有范围的 flood 在这里永远不会被丢弃。
- **看到整个信道。**负载统计的是本中继器解码到的内容。嘈杂的站点或碰撞
  会使实际信道比这些数字显示的更忙。
- **经过实测的设置。**本指南中的数字是计算得出的，还不是来自繁忙 mesh 的实测结果。
  欢迎报告哪些设置有效。

</details>
