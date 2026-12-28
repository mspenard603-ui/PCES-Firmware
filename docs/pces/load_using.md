# Understanding Channel Load on a Repeater

🌐 [Español](#translation-es) · [Français](#translation-fr) · [Deutsch](#translation-de) · [日本語](#translation-ja) · [简体中文](#translation-zh) (machine translations, at the end of this page)

## Overview

A repeater running PCES firmware keeps a history of how busy it and its radio channel are: how much it
transmits, how much it decodes, how often the channel is occupied, and how full its transmit queue is. 
Moreover, it keeps these statistics as averages over various time windows, e.g., 1 min, 15 min, 1 hr, 24 hrs.
The admin CLI command `load` shows that history. It sends nothing on air: it only reads counters the
repeater keeps anyway.

The full specification is found here: [`load_protocol_spec.md`](load_protocol_spec.md).

## 1. Check It Is On

Channel load is **on by default**.

```
get pces.load
> on
```

To turn it off (no sampling, no answers to PCES servers, its advert marker bit cleared from the next
advert): `set pces.load off`. Turning it off also empties the history.

## 2. Example Output

Log in as admin (remotely or over USB) and send the `load` CLI command. An example from a repeater that had been running
for 19 minutes:

```
load % tx/rx/busy q
1m 3.1/9.8/16.7 0.1/1
15m 3.2/6.6/19.2 0.1/2
1h(19) 2.8/5.8/17.6 0.1/2
```

The first line is the legend. Each line after it is one **time window**, then four figures:

| Field | Example | Meaning |
|---|---|---|
| window | `1m` | the period the line covers, ending at the last complete minute (or hour) |
| tx | `3.1` | % of the window this repeater spent **transmitting** |
| rx | `9.8` | % of the window spent **receiving packets it decoded** |
| busy | `16.7` | % of the time it was listening that the **channel was occupied** by anything (signal more than 6 dB over the noise floor) |
| q | `0.1/2` | its **transmit queue**: the average / the most packets waiting at once, read each second |

Tx and rx are percentages of the time window. Busy is a percentage of the time the radio was
listening, and it counts only strong signals (more than 6 dB over the noise floor), decoded or not.
Busy and rx therefore overlap only partly: a strong decoded packet counts in both, a weak decoded one
in rx only, and strong traffic that wasn't decoded in busy only. Neither is the whole picture (see
Section 3). To put busy on the same scale as tx and rx, multiply it by (1 − tx): for the 1m line,
16.7 % × 0.969 ≈ 16.2 % of the window.

To recap, the first line says: in the last minute this repeater transmitted 3.1 % of the time, decoded
packets 9.8 % of the time, heard a strong signal on the channel 16.7 % of the time it was listening, and
its queue was nearly always empty (average 0.1, at most 1 waiting).

### The windows

| Label | Covers |
|---|---|
| `1m` | the last complete minute |
| `15m` | the last 15 complete minutes |
| `1h` | the last 60 complete minutes |
| `24h` | the last 24 complete hours |
| `peak-Nh` | the busiest complete hour of the last day (highest busy share), N hours before the last complete one |

- **Only complete minutes and hours count.** The minute in progress is left out, so every figure covers
  a full period.
- **After a restart the history starts empty.** A window with less data than its name says so in
  brackets: `1h(19)` is 19 minutes, `24h(3h)` is 3 hours.
- **A window that would repeat the one before it is left out.** In the example, `24h` isn't shown: after
  19 minutes it would be the same 19 minutes as `1h(19)`. `peak` appears once two complete hours are kept.
- In the first minute after a restart there is nothing yet: the reply ends with
  `(first minute not complete)`.
- Stats start at boot time. Therefore, `peak-2h` would mean ~2-3hours ago depending on what minute the repeater started.

## 3. Making Sense of the Numbers
**tx, rx and busy don't add up.** They overlap:

- **rx and busy overlap only partly.** A strong packet (SNR above about +5 dB) counts in both. A weak
  one counts in rx only: LoRa decodes it, but it doesn't lift the signal 6 dB over the noise floor.
  Strong traffic that wasn't decoded (collisions, LoRa on other settings, interference) counts in busy
  only. On a mesh of weak links rx can be higher than busy (one repeater read rx 17.0 %, busy 11.0 %).
- **tx is never inside busy.** Busy is only sampled while the radio is listening, so the repeater's own
  transmissions are never counted as busy, and **busy is a share of *listening* time, not of all time**.

The time the channel was occupied, as this repeater experiences it, is about:

```
occupied ≈ tx + max(busy, rx) × (1 − tx)
```

For the `1m` line: 3.1 + 16.7 × (1 − 0.031) ≈ **19.3 %**. Not 3.1 + 9.8 + 16.7 = 29.6 %, which would
count the decoded packets twice.

It is a lower bound: A channel counts as busy when a signal lifts the RSSI by 6dB above the noise floor.
Therefore, signals under the 6 dB threshold, which LoRa can still decode, aren't counted as busy. At SF7
the SX1262 can decode down to an SNR of about −7.5 dB. To count as busy, a signal has to lift the RSSI
6 dB over the noise floor, which needs an SNR of about +4.75 dB. The difference is a band of about 12 dB
in which packets decode but aren't counted as busy.

**busy − rx is not the traffic it couldn't decode.** It is the strong traffic it didn't decode *minus*
the weak traffic it did, so it can come out positive, near zero or negative. What does say something:

- **busy well above rx for a long time, with little rx:** interference, or LoRa traffic on other
  settings, that this repeater can't decode.
- **rxfail (over USB, and in the load answer to PCES servers):** the airtime of packets it started to
  receive that failed their check: collisions and packets damaged on the way. With it,
  tx + rx + rxfail is the share of the window taken by LoRa packets this repeater sent or started to
  receive, decoded or not. It's a lower bound too: a packet whose header was damaged has no known
  length and isn't counted.
- **err (over USB):** how many packets failed, damaged header or not.

**What busy means for packets getting through.** LoRa behaves roughly like ALOHA: the share of packets
that get through without a collision falls as the channel fills (about e<sup>−2G</sup>, G the offered
load). A busy channel loses packets to collisions even over strong links.

**The queue.** An average near 0 and a maximum of 1 or 2 is normal: packets leave as fast as they arrive.
An average that stays above 1, or a maximum that keeps climbing, means the repeater can't send as fast as
it is asked to: its duty cycle limit or a busy channel holds packets back.

## 4. More Detail over USB

Typed at the USB serial console, `load` prints a fuller line per window, plus a header. For example (the
numbers here are illustrative):

```
load: noise floor -112 dBm, busy above +6 dB, 19 min / 0 h kept, queue 0, pool 32 (31 free)
1m       tx 3.1% rx 9.8% rxfail 0.4% busy 16.7% held 0.0% q 0.1/1 rx 14 tx 4 flood 11 dup 6 err 1 pool used 3 nobuf 0 qfull 0 (1 min)
```

| Field | Meaning |
|---|---|
| `noise floor` | the radio's measured noise floor; busy means more than `+6 dB` above it |
| `N min / N h kept` | how much history is kept so far |
| `queue`, `pool (free)` | packets waiting to be sent now; packet buffers in all, and free now |
| `rxfail` | % of the window spent receiving packets that then failed their check (length from their LoRa header) |
| `held` | % of the window a packet was ready but the duty cycle limit held it back |
| `rx`, `tx` | packets decoded and sent in the window |
| `flood`, `dup` | flood packets received, and how many of them were copies already seen |
| `err` | packets received that failed their check (damaged on the way) |
| `pool used` | the most packet buffers in use at once; equal to the pool size means it ran out |
| `nobuf` | times a buffer was needed and none was free (mostly a received packet dropped) |
| `qfull` | packets dropped because the send or receive queue was full |
| `(N min)` | the minutes this window covers |

## 5. Troubleshooting

| You see | What it means / what to do |
|---|---|
| `load off (set pces.load on)` | channel load is off: `set pces.load on` |
| `(first minute not complete)` | just restarted, or the history was just cleared: wait a minute |
| busy shows `-` | busy isn't being sampled: power saving is on (`powersaving on`: the readings would be biased, so none are taken), or the noise floor isn't calibrated yet. tx, rx and the queue are still exact |
| busy far above rx for long periods | traffic it can't decode, or interference: check the antenna and what else uses the frequency |
| queue average above 1, or `held` high (USB) | the repeater is asked to send more than its airtime budget allows |
| `nobuf` or `qfull` above 0 (USB) | received packets were dropped for lack of buffers: a busy hub may need a build with a larger packet pool (`-D PACKET_POOL_SIZE=64`) |

To start the history again, for example before a test: `load clear`.

## CLI

| Command | |
|---|---|
| `get pces.load` / `set pces.load on\|off` | channel load on or off. Default **on**; off also empties the history |
| `load` | the history: tx / rx / busy % and the queue, per window (more detail over USB) |
| `load clear` | empty the history |

Related: `get pces.reserve.load` shows the airtime reserve's own one-minute figures, own TX and
own TX plus decoded packets ([`airtime-reserve_using.md`](airtime-reserve_using.md)). It doesn't use
busy, so it doesn't count traffic the repeater couldn't decode.

<!-- translations -->
<!-- Machine translations of the English above, last run at 70545825 by tools/release/translate_docs.py. Edit the English, not these. -->

---

<a id="translations"></a>

## Translations

<a id="translation-es"></a>

<details>
<summary><b>Español (traducción automática)</b></summary>

<a id="es-understanding-channel-load-on-a-repeater"></a>

# Cómo entender la carga del canal en un repetidor

<a id="es-overview"></a>

## Descripción general

Un repetidor con firmware PCES guarda un historial de lo ocupados que están él y su canal de radio: cuánto
transmite, cuánto decodifica, con qué frecuencia el canal está ocupado y qué tan llena está su cola de transmisión. 
Además, guarda estas estadísticas como promedios sobre varias ventanas de tiempo, p. ej., 1 min, 15 min, 1 h, 24 h.
El comando de la CLI de administración `load` muestra ese historial. No envía nada al aire: solo lee contadores que el
repetidor lleva de todos modos.

La especificación completa está aquí: [`load_protocol_spec.md`](load_protocol_spec.md).

<a id="es-1-check-it-is-on"></a>

## 1. Comprueba que esté activado

La carga del canal está **activada por defecto**.

```
get pces.load
> on
```

Para desactivarla (sin muestreo, sin respuestas a los servidores PCES, y su bit de marcador en el advert se borra a partir del siguiente
advert): `set pces.load off`. Desactivarla también vacía el historial.

<a id="es-2-example-output"></a>

## 2. Ejemplo de salida

Inicia sesión como administrador (de forma remota o por USB) y envía el comando de la CLI `load`. Un ejemplo de un repetidor que llevaba
19 minutos funcionando:

```
load % tx/rx/busy q
1m 3.1/9.8/16.7 0.1/1
15m 3.2/6.6/19.2 0.1/2
1h(19) 2.8/5.8/17.6 0.1/2
```

La primera línea es la leyenda. Cada línea siguiente es una **ventana de tiempo**, seguida de cuatro cifras:

| Campo | Ejemplo | Significado |
|---|---|---|
| ventana | `1m` | el período que cubre la línea, que termina en el último minuto (u hora) completo |
| tx | `3.1` | % de la ventana que este repetidor pasó **transmitiendo** |
| rx | `9.8` | % de la ventana que pasó **recibiendo paquetes que decodificó** |
| busy | `16.7` | % del tiempo que estuvo escuchando en que el **canal estuvo ocupado** por cualquier cosa (señal más de 6 dB por encima del piso de ruido) |
| q | `0.1/2` | su **cola de transmisión**: el promedio / el máximo de paquetes en espera a la vez, leído cada segundo |

Los porcentajes de tx y rx son porcentajes de la ventana de tiempo. Busy es el porcentaje del tiempo en el aire tanto decodificado 
como no decodificado mientras recibe. Por lo tanto, lo no decodificado (por colisiones, señal débil o
interferencia; ruido) es busy − rx. Con tx bajo la diferencia es pequeña: el tiempo de escucha es aproximadamente (1 − tx)
de la ventana. Para poner busy en la misma escala que tx y rx, multiplícalo por (1 − tx). Por ejemplo, para la
línea de 1m eso da 16.7 % × 0.969 ≈ 16.2 % de la ventana, y la ocupación total del canal es tx (3.1) + eso ≈ 19.3 % (consulta la Sección 3 más abajo).

En resumen, la primera línea dice: en el último minuto este repetidor transmitió el 3.1 % del tiempo, decodificó
paquetes el 9.8 % del tiempo, oyó el canal ocupado el 16.7 % del tiempo, y su cola estuvo casi
siempre vacía (promedio 0.1, como máximo 1 en espera). Y ~6.9% del tiempo en el aire se debió a ruido.

<a id="es-the-windows"></a>

### Las ventanas

| Etiqueta | Cubre |
|---|---|
| `1m` | el último minuto completo |
| `15m` | los últimos 15 minutos completos |
| `1h` | los últimos 60 minutos completos |
| `24h` | las últimas 24 horas completas |
| `peak-Nh` | la hora completa más ocupada del último día (mayor proporción de busy), N horas antes de la última completa |

- **Solo cuentan los minutos y las horas completos.** El minuto en curso se deja fuera, así que cada cifra cubre
  un período completo.
- **Después de un reinicio el historial empieza vacío.** Una ventana con menos datos de los que indica su nombre lo dice entre
  paréntesis: `1h(19)` son 19 minutos, `24h(3h)` son 3 horas.
- **Se omite una ventana que repetiría la anterior.** En el ejemplo, `24h` no se muestra: después de
  19 minutos serían los mismos 19 minutos que `1h(19)`. `peak` aparece cuando ya se guardan dos horas completas.
- En el primer minuto después de un reinicio todavía no hay nada: la respuesta termina con
  `(first minute not complete)`.
- Las estadísticas empiezan en el arranque. Por lo tanto, `peak-2h` significaría hace ~2-3 horas, según el minuto en que arrancó el repetidor.

<a id="es-3-making-sense-of-the-numbers"></a>

## 3. Cómo interpretar los números
**tx, rx y busy no suman.** Se solapan:

- **rx está casi siempre dentro de busy.** Un paquete que se está decodificando eleva el nivel de señal, así que ese tiempo también
  cuenta como busy. (Solo los paquetes débiles, con un SNR por debajo de unos +5 dB, se decodifican sin contar como busy).
- **tx nunca está dentro de busy.** Busy solo se muestrea mientras la radio está escuchando, así que las propias
  transmisiones del repetidor nunca cuentan como busy, y **busy es una proporción del tiempo de *escucha*, no de todo el tiempo**.

El tiempo que el canal estuvo ocupado, tal como lo percibe este repetidor, es aproximadamente:

```
occupied ≈ tx + max(busy, rx) × (1 − tx)
```

Para la línea `1m`: 3.1 + 16.7 × (1 − 0.031) ≈ **19.3 %**. No 3.1 + 9.8 + 16.7 = 29.6 %, que
contaría dos veces los paquetes decodificados.

Es un límite inferior: un canal cuenta como ocupado cuando una señal eleva el RSSI 6 dB por encima del piso de ruido.
Por lo tanto, las señales por debajo del umbral de 6 dB, que LoRa aún puede decodificar, no cuentan como busy. A SF7
el SX1262 puede decodificar hasta un SNR de unos −7.5 dB. Para contar como busy, una señal tiene que elevar el RSSI
6 dB por encima del piso de ruido, lo que requiere un SNR de unos +4.75 dB. La diferencia es una banda de unos 12 dB
en la que los paquetes se decodifican pero no cuentan como busy.

**busy − rx es tráfico que no pudo decodificar.** En el ejemplo, en 16.7 − 9.8 ≈ 7 % del tiempo de escucha hubo
algo en el canal que este repetidor no decodificó: colisiones, paquetes demasiado débiles o dañados para
decodificarlos, tráfico LoRa con otros ajustes o interferencia de otro sistema. La interferencia se ve como busy
con poco rx.

**Qué significa busy para que los paquetes lleguen.** LoRa se comporta aproximadamente como ALOHA: la proporción de paquetes
que pasan sin colisión cae a medida que el canal se llena (aproximadamente e<sup>−2G</sup>, siendo G la carga
ofrecida). Un canal ocupado pierde paquetes por colisiones incluso en enlaces fuertes.

**La cola.** Un promedio cercano a 0 y un máximo de 1 o 2 es normal: los paquetes salen tan rápido como llegan.
Un promedio que se mantiene por encima de 1, o un máximo que no deja de subir, significa que el repetidor no puede enviar tan rápido como
se le pide: su límite de ciclo de trabajo o un canal ocupado retiene los paquetes.

<a id="es-4-more-detail-over-usb"></a>

## 4. Más detalle por USB

Escrito en la consola serie USB, `load` imprime una línea más completa por ventana, más un encabezado. Por ejemplo (los
números aquí son ilustrativos):

```
load: noise floor -112 dBm, busy above +6 dB, 19 min / 0 h kept, queue 0, pool 32 (31 free)
1m       tx 3.1% rx 9.8% busy 16.7% held 0.0% q 0.1/1 rx 14 tx 4 flood 11 dup 6 err 1 pool used 3 nobuf 0 qfull 0 (1 min)
```

| Campo | Significado |
|---|---|
| `noise floor` | el piso de ruido medido por la radio; busy significa más de `+6 dB` por encima de él |
| `N min / N h kept` | cuánto historial se ha guardado hasta ahora |
| `queue`, `pool (free)` | paquetes en espera de envío ahora; búferes de paquetes en total, y libres ahora |
| `held` | % de la ventana en que un paquete estaba listo pero el límite de ciclo de trabajo lo retuvo |
| `rx`, `tx` | paquetes decodificados y enviados en la ventana |
| `flood`, `dup` | paquetes flood recibidos, y cuántos de ellos eran copias ya vistas |
| `err` | paquetes recibidos que no pasaron su verificación (dañados por el camino) |
| `pool used` | el máximo de búferes de paquetes en uso a la vez; si es igual al tamaño del pool, significa que se agotó |
| `nobuf` | veces que se necesitó un búfer y no había ninguno libre (casi siempre se descartó un paquete recibido) |
| `qfull` | paquetes descartados porque la cola de envío o de recepción estaba llena |
| `(N min)` | los minutos que cubre esta ventana |

<a id="es-5-troubleshooting"></a>

## 5. Solución de problemas

| Ves | Qué significa / qué hacer |
|---|---|
| `load off (set pces.load on)` | la carga del canal está desactivada: `set pces.load on` |
| `(first minute not complete)` | se acaba de reiniciar, o el historial se acaba de borrar: espera un minuto |
| busy muestra `-` | busy no se está muestreando: el ahorro de energía está activado (`powersaving on`: las lecturas estarían sesgadas, así que no se toma ninguna), o el piso de ruido aún no está calibrado. tx, rx y la cola siguen siendo exactos |
| busy muy por encima de rx durante períodos largos | tráfico que no puede decodificar, o interferencia: revisa la antena y qué más usa la frecuencia |
| promedio de la cola por encima de 1, o `held` alto (USB) | se le pide al repetidor enviar más de lo que permite su presupuesto de tiempo en el aire |
| `nobuf` o `qfull` por encima de 0 (USB) | se descartaron paquetes recibidos por falta de búferes: un nodo central muy ocupado puede necesitar una compilación con un pool de paquetes más grande (`-D PACKET_POOL_SIZE=64`) |

Para reiniciar el historial, por ejemplo antes de una prueba: `load clear`.

<a id="es-cli"></a>

## CLI

| Comando | |
|---|---|
| `get pces.load` / `set pces.load on\|off` | carga del canal activada o desactivada. Por defecto **activada**; desactivarla también vacía el historial |
| `load` | el historial: % de tx / rx / busy y la cola, por ventana (más detalle por USB) |
| `load clear` | vacía el historial |

Relacionado: `get pces.reserve.load` muestra las cifras propias de un minuto de la reserva de tiempo en el aire: TX propia y
TX propia más paquetes decodificados ([`airtime-reserve_using.md`](airtime-reserve_using.md)). No usa
busy, así que no cuenta el tráfico que el repetidor no pudo decodificar.

</details>

<a id="translation-fr"></a>

<details>
<summary><b>Français (traduction automatique)</b></summary>

<a id="fr-understanding-channel-load-on-a-repeater"></a>

# Comprendre la charge du canal sur un répéteur

<a id="fr-overview"></a>

## Vue d'ensemble

Un répéteur doté du firmware PCES conserve un historique de son activité et de celle de son canal radio : combien il
émet, combien il décode, à quelle fréquence le canal est occupé et à quel point sa file d'émission est remplie. 
De plus, il conserve ces statistiques sous forme de moyennes sur différentes fenêtres de temps, par ex. 1 min, 15 min, 1 h, 24 h.
La commande CLI d'administration `load` affiche cet historique. Elle n'émet rien sur l'air : elle se contente de lire des compteurs que le
répéteur tient de toute façon.

La spécification complète se trouve ici : [`load_protocol_spec.md`](load_protocol_spec.md).

<a id="fr-1-check-it-is-on"></a>

## 1. Vérifier qu'elle est activée

La charge du canal est **activée par défaut**.

```
get pces.load
> on
```

Pour la désactiver (aucun échantillonnage, aucune réponse aux serveurs PCES, son bit de marqueur d'advert effacé à partir du prochain
advert) : `set pces.load off`. La désactiver vide aussi l'historique.

<a id="fr-2-example-output"></a>

## 2. Exemple de sortie

Connectez-vous en tant qu'administrateur (à distance ou par USB) et envoyez la commande CLI `load`. Un exemple provenant d'un répéteur qui fonctionnait
depuis 19 minutes :

```
load % tx/rx/busy q
1m 3.1/9.8/16.7 0.1/1
15m 3.2/6.6/19.2 0.1/2
1h(19) 2.8/5.8/17.6 0.1/2
```

La première ligne est la légende. Chaque ligne suivante correspond à une **fenêtre de temps**, suivie de quatre valeurs :

| Champ | Exemple | Signification |
|---|---|---|
| window | `1m` | la période couverte par la ligne, se terminant à la dernière minute (ou heure) complète |
| tx | `3.1` | % de la fenêtre que ce répéteur a passé à **émettre** |
| rx | `9.8` | % de la fenêtre passé à **recevoir des paquets qu'il a décodés** |
| busy | `16.7` | % du temps d'écoute pendant lequel le **canal était occupé** par quoi que ce soit (signal à plus de 6 dB au-dessus du plancher de bruit) |
| q | `0.1/2` | sa **file d'émission** : la moyenne / le plus grand nombre de paquets en attente simultanément, relevés chaque seconde |

Les pourcentages tx et rx sont des pourcentages de la fenêtre de temps. Busy est le pourcentage du temps d'antenne décodé 
et non décodé pendant la réception. Par conséquent, la part non décodée (due aux collisions, à un signal faible ou à des
interférences ; du bruit) vaut busy − rx. Lorsque tx est faible, la différence est petite : le temps d'écoute représente environ (1 − tx)
de la fenêtre. Pour ramener busy à la même échelle que tx et rx, multipliez-le par (1 − tx). Par exemple, pour la
ligne 1m, cela donne 16.7 % × 0.969 ≈ 16.2 % de la fenêtre, et l'occupation totale du canal vaut tx (3.1) + cette valeur ≈ 19.3 % (voir la section 3 ci-dessous).

En résumé, la première ligne indique : au cours de la dernière minute, ce répéteur a émis 3.1 % du temps, décodé
des paquets 9.8 % du temps, entendu le canal occupé 16.7 % du temps, et sa file était presque
toujours vide (moyenne 0.1, au plus 1 en attente). Et ~6.9% du temps d'antenne était dû au bruit.

<a id="fr-the-windows"></a>

### Les fenêtres

| Étiquette | Couvre |
|---|---|
| `1m` | la dernière minute complète |
| `15m` | les 15 dernières minutes complètes |
| `1h` | les 60 dernières minutes complètes |
| `24h` | les 24 dernières heures complètes |
| `peak-Nh` | l'heure complète la plus chargée du dernier jour (part busy la plus élevée), N heures avant la dernière heure complète |

- **Seules les minutes et les heures complètes comptent.** La minute en cours est exclue, de sorte que chaque valeur couvre
  une période entière.
- **Après un redémarrage, l'historique repart vide.** Une fenêtre disposant de moins de données que ce qu'indique son nom le précise entre
  parenthèses : `1h(19)` correspond à 19 minutes, `24h(3h)` à 3 heures.
- **Une fenêtre qui répéterait la précédente est omise.** Dans l'exemple, `24h` n'est pas affichée : après
  19 minutes, elle couvrirait les mêmes 19 minutes que `1h(19)`. `peak` apparaît dès que deux heures complètes sont conservées.
- Pendant la première minute après un redémarrage, il n'y a encore rien : la réponse se termine par
  `(first minute not complete)`.
- Les statistiques démarrent au moment du boot. Par conséquent, `peak-2h` signifierait il y a ~2-3 heures, selon la minute à laquelle le répéteur a démarré.

<a id="fr-3-making-sense-of-the-numbers"></a>

## 3. Interpréter les chiffres
**tx, rx et busy ne s'additionnent pas.** Ils se chevauchent :

- **rx est en grande partie inclus dans busy.** Un paquet en cours de décodage élève le niveau du signal, si bien que ce temps est aussi
  compté comme busy. (Seuls les paquets faibles, à un SNR inférieur à environ +5 dB, sont décodés sans être comptés comme busy.)
- **tx n'est jamais inclus dans busy.** Busy n'est échantillonné que pendant que la radio écoute, donc les propres
  émissions du répéteur ne sont jamais comptées comme busy, et **busy est une part du temps *d'écoute*, et non du temps total**.

Le temps pendant lequel le canal était occupé, tel que ce répéteur le perçoit, vaut environ :

```
occupied ≈ tx + max(busy, rx) × (1 − tx)
```

Pour la ligne `1m` : 3.1 + 16.7 × (1 − 0.031) ≈ **19.3 %**. Et non 3.1 + 9.8 + 16.7 = 29.6 %, ce qui
compterait deux fois les paquets décodés.

Il s'agit d'une borne inférieure : un canal est compté comme busy lorsqu'un signal élève le RSSI de 6dB au-dessus du plancher de bruit.
Par conséquent, les signaux sous le seuil de 6 dB, que LoRa peut pourtant décoder, ne sont pas comptés comme busy. En SF7,
le SX1262 peut décoder jusqu'à un SNR d'environ −7.5 dB. Pour être compté comme busy, un signal doit élever le RSSI
de 6 dB au-dessus du plancher de bruit, ce qui exige un SNR d'environ +4.75 dB. L'écart forme une bande d'environ 12 dB
dans laquelle les paquets sont décodés sans être comptés comme busy.

**busy − rx correspond au trafic qu'il n'a pas pu décoder.** Dans l'exemple, 16.7 − 9.8 ≈ 7 % du temps d'écoute ont vu
quelque chose sur le canal que ce répéteur n'a pas décodé : collisions, paquets trop faibles ou trop endommagés pour être
décodés, trafic LoRa avec d'autres réglages, ou interférences d'un autre système. Les interférences se traduisent par un busy élevé
avec peu de rx.

**Ce que busy signifie pour l'acheminement des paquets.** LoRa se comporte à peu près comme ALOHA : la part des paquets
qui passent sans collision diminue à mesure que le canal se remplit (environ e<sup>−2G</sup>, G étant la charge
offerte). Un canal chargé perd des paquets par collision, même sur des liaisons fortes.

**La file.** Une moyenne proche de 0 et un maximum de 1 ou 2 sont normaux : les paquets partent aussi vite qu'ils arrivent.
Une moyenne qui reste au-dessus de 1, ou un maximum qui ne cesse de grimper, signifie que le répéteur ne peut pas émettre aussi vite
qu'on le lui demande : sa limite de rapport cyclique ou un canal chargé retient les paquets.

<a id="fr-4-more-detail-over-usb"></a>

## 4. Plus de détails par USB

Saisie sur la console série USB, `load` affiche une ligne plus complète par fenêtre, ainsi qu'un en-tête. Par exemple (les
chiffres sont ici donnés à titre d'illustration) :

```
load: noise floor -112 dBm, busy above +6 dB, 19 min / 0 h kept, queue 0, pool 32 (31 free)
1m       tx 3.1% rx 9.8% busy 16.7% held 0.0% q 0.1/1 rx 14 tx 4 flood 11 dup 6 err 1 pool used 3 nobuf 0 qfull 0 (1 min)
```

| Champ | Signification |
|---|---|
| `noise floor` | le plancher de bruit mesuré par la radio ; busy signifie plus de `+6 dB` au-dessus de celui-ci |
| `N min / N h kept` | la quantité d'historique conservée jusqu'ici |
| `queue`, `pool (free)` | les paquets en attente d'émission à cet instant ; les tampons de paquets au total, et ceux libres à cet instant |
| `held` | % de la fenêtre pendant lequel un paquet était prêt mais retenu par la limite de rapport cyclique |
| `rx`, `tx` | les paquets décodés et émis dans la fenêtre |
| `flood`, `dup` | les paquets flood reçus, et combien d'entre eux étaient des copies déjà vues |
| `err` | les paquets reçus dont la vérification a échoué (endommagés en route) |
| `pool used` | le plus grand nombre de tampons de paquets utilisés simultanément ; s'il est égal à la taille du pool, celui-ci a été épuisé |
| `nobuf` | le nombre de fois où un tampon était nécessaire sans qu'aucun soit libre (le plus souvent, un paquet reçu abandonné) |
| `qfull` | les paquets abandonnés parce que la file d'émission ou de réception était pleine |
| `(N min)` | les minutes couvertes par cette fenêtre |

<a id="fr-5-troubleshooting"></a>

## 5. Dépannage

| Vous voyez | Ce que cela signifie / que faire |
|---|---|
| `load off (set pces.load on)` | la charge du canal est désactivée : `set pces.load on` |
| `(first minute not complete)` | redémarrage récent, ou l'historique vient d'être effacé : attendez une minute |
| busy affiche `-` | busy n'est pas échantillonné : l'économie d'énergie est activée (`powersaving on` : les mesures seraient biaisées, donc aucune n'est prise), ou le plancher de bruit n'est pas encore calibré. tx, rx et la file restent exacts |
| busy bien au-dessus de rx pendant de longues périodes | du trafic qu'il ne peut pas décoder, ou des interférences : vérifiez l'antenne et ce qui utilise par ailleurs la fréquence |
| moyenne de la file au-dessus de 1, ou `held` élevé (USB) | on demande au répéteur d'émettre plus que son budget de temps d'antenne ne le permet |
| `nobuf` ou `qfull` au-dessus de 0 (USB) | des paquets reçus ont été abandonnés faute de tampons : un nœud central chargé peut nécessiter une compilation avec un pool de paquets plus grand (`-D PACKET_POOL_SIZE=64`) |

Pour redémarrer l'historique, par exemple avant un test : `load clear`.

<a id="fr-cli"></a>

## CLI

| Commande | |
|---|---|
| `get pces.load` / `set pces.load on\|off` | charge du canal activée ou désactivée. Par défaut **activée** ; la désactiver vide aussi l'historique |
| `load` | l'historique : % tx / rx / busy et la file, par fenêtre (plus de détails par USB) |
| `load clear` | vider l'historique |

Voir aussi : `get pces.reserve.load` affiche les valeurs sur une minute propres à la réserve de temps d'antenne, l'émission propre (TX) et
l'émission propre plus les paquets décodés ([`airtime-reserve_using.md`](airtime-reserve_using.md)). Elle n'utilise pas
busy, et ne compte donc pas le trafic que le répéteur n'a pas pu décoder.

</details>

<a id="translation-de"></a>

<details>
<summary><b>Deutsch (maschinelle Übersetzung)</b></summary>

<a id="de-understanding-channel-load-on-a-repeater"></a>

# Die Kanalauslastung eines Repeaters verstehen

<a id="de-overview"></a>

## Überblick

Ein Repeater mit PCES-Firmware führt eine Historie darüber, wie ausgelastet er und sein Funkkanal sind: wie viel er
sendet, wie viel er dekodiert, wie oft der Kanal belegt ist und wie voll seine Sendewarteschlange ist. 
Außerdem führt er diese Statistiken als Mittelwerte über verschiedene Zeitfenster, z. B. 1 min, 15 min, 1 h, 24 h.
Der Admin-CLI-Befehl `load` zeigt diese Historie. Er sendet nichts über die Luft: Er liest nur Zähler, die der
Repeater ohnehin führt.

Die vollständige Spezifikation findest du hier: [`load_protocol_spec.md`](load_protocol_spec.md).

<a id="de-1-check-it-is-on"></a>

## 1. Prüfen, ob es eingeschaltet ist

Die Kanalauslastung ist **standardmäßig eingeschaltet**.

```
get pces.load
> on
```

Zum Ausschalten (keine Messung, keine Antworten an PCES-Server, sein advert-Markerbit ab dem nächsten
advert gelöscht): `set pces.load off`. Das Ausschalten leert auch die Historie.

<a id="de-2-example-output"></a>

## 2. Beispielausgabe

Melde dich als Admin an (aus der Ferne oder über USB) und sende den CLI-Befehl `load`. Ein Beispiel von einem Repeater, der seit
19 Minuten lief:

```
load % tx/rx/busy q
1m 3.1/9.8/16.7 0.1/1
15m 3.2/6.6/19.2 0.1/2
1h(19) 2.8/5.8/17.6 0.1/2
```

Die erste Zeile ist die Legende. Jede Zeile danach ist ein **Zeitfenster**, gefolgt von vier Werten:

| Feld | Beispiel | Bedeutung |
|---|---|---|
| window | `1m` | der Zeitraum, den die Zeile abdeckt, endend mit der letzten vollständigen Minute (oder Stunde) |
| tx | `3.1` | % des Fensters, die dieser Repeater mit **Senden** verbracht hat |
| rx | `9.8` | % des Fensters, die er mit dem **Empfang von Paketen verbracht hat, die er dekodiert hat** |
| busy | `16.7` | % der Zeit, in der er zuhörte, während der **Kanal von irgendetwas belegt war** (Signal mehr als 6 dB über dem Grundrauschen) |
| q | `0.1/2` | seine **Sendewarteschlange**: der Durchschnitt / die meisten gleichzeitig wartenden Pakete, jede Sekunde gelesen |

Die Prozentwerte für Tx und Rx sind Prozente des Zeitfensters. Busy ist der Prozentsatz sowohl der dekodierten 
als auch der nicht dekodierten Sendezeit während des Empfangs. Der nicht dekodierte Anteil (durch Kollisionen, schwache Signale oder
Störungen; Rauschen) ist daher busy − rx. Bei niedrigem tx ist der Unterschied klein: Die Zuhörzeit beträgt etwa (1 − tx)
des Fensters. Um busy auf dieselbe Skala wie tx und rx zu bringen, multipliziere es mit (1 − tx). Für die
Zeile 1m sind das zum Beispiel 16.7 % × 0.969 ≈ 16.2 % des Fensters, und die gesamte Kanalbelegung ist tx (3.1) + das ≈ 19.3 % (siehe Abschnitt 3 unten).

Zusammengefasst sagt die erste Zeile: In der letzten Minute hat dieser Repeater 3.1 % der Zeit gesendet, 9.8 % der Zeit
Pakete dekodiert, den Kanal 16.7 % der Zeit belegt gehört, und seine Warteschlange war fast
immer leer (Durchschnitt 0.1, höchstens 1 wartend). Und ~6.9% der Sendezeit gingen auf Rauschen zurück.

<a id="de-the-windows"></a>

### Die Fenster

| Bezeichnung | Deckt ab |
|---|---|
| `1m` | die letzte vollständige Minute |
| `15m` | die letzten 15 vollständigen Minuten |
| `1h` | die letzten 60 vollständigen Minuten |
| `24h` | die letzten 24 vollständigen Stunden |
| `peak-Nh` | die am stärksten ausgelastete vollständige Stunde des letzten Tages (höchster busy-Anteil), N Stunden vor der letzten vollständigen |

- **Nur vollständige Minuten und Stunden zählen.** Die laufende Minute bleibt außen vor, damit jeder Wert
  einen vollen Zeitraum abdeckt.
- **Nach einem Neustart beginnt die Historie leer.** Ein Fenster mit weniger Daten, als sein Name angibt, sagt das in
  Klammern: `1h(19)` sind 19 Minuten, `24h(3h)` sind 3 Stunden.
- **Ein Fenster, das das vorherige wiederholen würde, wird weggelassen.** Im Beispiel wird `24h` nicht angezeigt: Nach
  19 Minuten wären das dieselben 19 Minuten wie `1h(19)`. `peak` erscheint, sobald zwei vollständige Stunden vorliegen.
- In der ersten Minute nach einem Neustart gibt es noch nichts: Die Antwort endet mit
  `(first minute not complete)`.
- Die Statistik beginnt beim Booten. Daher bedeutet `peak-2h` je nachdem, in welcher Minute der Repeater gestartet ist, vor ~2-3 Stunden.

<a id="de-3-making-sense-of-the-numbers"></a>

## 3. Die Zahlen deuten
**tx, rx und busy ergeben zusammen keine Summe.** Sie überlappen sich:

- **rx liegt größtenteils in busy.** Ein Paket, das gerade dekodiert wird, hebt den Signalpegel an, daher wird diese Zeit auch
  als busy gezählt. (Nur schwache Pakete mit einem SNR unter etwa +5 dB werden dekodiert, ohne als busy zu zählen.)
- **tx liegt nie in busy.** Busy wird nur gemessen, während das Funkmodul zuhört, daher werden die eigenen
  Sendungen des Repeaters nie als busy gezählt, und **busy ist ein Anteil der *Zuhörzeit*, nicht der gesamten Zeit**.

Die Zeit, in der der Kanal belegt war, so wie dieser Repeater es erlebt, beträgt etwa:

```
occupied ≈ tx + max(busy, rx) × (1 − tx)
```

Für die Zeile `1m`: 3.1 + 16.7 × (1 − 0.031) ≈ **19.3 %**. Nicht 3.1 + 9.8 + 16.7 = 29.6 %, was
die dekodierten Pakete doppelt zählen würde.

Es ist eine Untergrenze: Ein Kanal zählt als busy, wenn ein Signal den RSSI um 6dB über das Grundrauschen hebt.
Signale unter der 6-dB-Schwelle, die LoRa noch dekodieren kann, werden daher nicht als busy gezählt. Bei SF7
kann der SX1262 bis zu einem SNR von etwa −7.5 dB dekodieren. Um als busy zu zählen, muss ein Signal den RSSI
6 dB über das Grundrauschen heben, was ein SNR von etwa +4.75 dB erfordert. Der Unterschied ist ein Band von etwa 12 dB,
in dem Pakete dekodiert, aber nicht als busy gezählt werden.

**busy − rx ist Verkehr, den er nicht dekodieren konnte.** Im Beispiel war während 16.7 − 9.8 ≈ 7 % der Zuhörzeit
etwas auf dem Kanal, das dieser Repeater nicht dekodiert hat: Kollisionen, Pakete, die zu schwach oder zu beschädigt zum
Dekodieren waren, LoRa-Verkehr mit anderen Einstellungen oder Störungen durch ein anderes System. Störungen zeigen sich als hohes busy
bei wenig rx.

**Was busy für das Durchkommen von Paketen bedeutet.** LoRa verhält sich ungefähr wie ALOHA: Der Anteil der Pakete,
die ohne Kollision durchkommen, sinkt, je voller der Kanal wird (etwa e<sup>−2G</sup>, G die angebotene
Last). Ein ausgelasteter Kanal verliert Pakete durch Kollisionen, selbst über starke Verbindungen.

**Die Warteschlange.** Ein Durchschnitt nahe 0 und ein Maximum von 1 oder 2 ist normal: Pakete gehen so schnell hinaus, wie sie ankommen.
Ein Durchschnitt, der über 1 bleibt, oder ein Maximum, das immer weiter steigt, bedeutet, dass der Repeater nicht so schnell senden kann, wie
von ihm verlangt wird: Sein Duty-Cycle-Limit oder ein ausgelasteter Kanal hält Pakete zurück.

<a id="de-4-more-detail-over-usb"></a>

## 4. Mehr Details über USB

An der seriellen USB-Konsole eingegeben, gibt `load` pro Fenster eine ausführlichere Zeile aus, dazu eine Kopfzeile. Zum Beispiel (die
Zahlen hier dienen nur zur Veranschaulichung):

```
load: noise floor -112 dBm, busy above +6 dB, 19 min / 0 h kept, queue 0, pool 32 (31 free)
1m       tx 3.1% rx 9.8% busy 16.7% held 0.0% q 0.1/1 rx 14 tx 4 flood 11 dup 6 err 1 pool used 3 nobuf 0 qfull 0 (1 min)
```

| Feld | Bedeutung |
|---|---|
| `noise floor` | das gemessene Grundrauschen des Funkmoduls; busy bedeutet mehr als `+6 dB` darüber |
| `N min / N h kept` | wie viel Historie bisher vorliegt |
| `queue`, `pool (free)` | Pakete, die gerade auf das Senden warten; Paketpuffer insgesamt und aktuell frei |
| `held` | % des Fensters, in denen ein Paket bereit war, aber das Duty-Cycle-Limit es zurückhielt |
| `rx`, `tx` | im Fenster dekodierte und gesendete Pakete |
| `flood`, `dup` | empfangene flood-Pakete und wie viele davon bereits gesehene Kopien waren |
| `err` | empfangene Pakete, deren Prüfung fehlschlug (unterwegs beschädigt) |
| `pool used` | die meisten gleichzeitig belegten Paketpuffer; gleich der Pool-Größe bedeutet, dass er ausgeschöpft war |
| `nobuf` | wie oft ein Puffer gebraucht wurde und keiner frei war (meist ein verworfenes empfangenes Paket) |
| `qfull` | Pakete, die verworfen wurden, weil die Sende- oder Empfangswarteschlange voll war |
| `(N min)` | die Minuten, die dieses Fenster abdeckt |

<a id="de-5-troubleshooting"></a>

## 5. Fehlerbehebung

| Du siehst | Was es bedeutet / was zu tun ist |
|---|---|
| `load off (set pces.load on)` | die Kanalauslastung ist ausgeschaltet: `set pces.load on` |
| `(first minute not complete)` | gerade neu gestartet, oder die Historie wurde gerade gelöscht: warte eine Minute |
| busy zeigt `-` | busy wird nicht gemessen: Der Energiesparmodus ist an (`powersaving on`: die Messwerte wären verzerrt, daher werden keine erfasst), oder das Grundrauschen ist noch nicht kalibriert. tx, rx und die Warteschlange sind weiterhin exakt |
| busy über lange Zeit weit über rx | Verkehr, den er nicht dekodieren kann, oder Störungen: prüfe die Antenne und was die Frequenz sonst noch nutzt |
| Warteschlangen-Durchschnitt über 1 oder `held` hoch (USB) | vom Repeater wird verlangt, mehr zu senden, als sein Sendezeitbudget erlaubt |
| `nobuf` oder `qfull` über 0 (USB) | empfangene Pakete wurden mangels Puffern verworfen: Ein stark ausgelasteter Knoten braucht eventuell einen Build mit einem größeren Paketpool (`-D PACKET_POOL_SIZE=64`) |

Um die Historie neu zu beginnen, zum Beispiel vor einem Test: `load clear`.

<a id="de-cli"></a>

## CLI

| Befehl | |
|---|---|
| `get pces.load` / `set pces.load on\|off` | Kanalauslastung ein oder aus. Standard **ein**; aus leert auch die Historie |
| `load` | die Historie: tx / rx / busy % und die Warteschlange, pro Fenster (mehr Details über USB) |
| `load clear` | die Historie leeren |

Siehe auch: `get pces.reserve.load` zeigt die eigenen Ein-Minuten-Werte der Sendezeitreserve, eigenes TX und
eigenes TX plus dekodierte Pakete ([`airtime-reserve_using.md`](airtime-reserve_using.md)). Es verwendet
busy nicht und zählt daher keinen Verkehr, den der Repeater nicht dekodieren konnte.

</details>

<a id="translation-ja"></a>

<details>
<summary><b>日本語（機械翻訳）</b></summary>

<a id="ja-understanding-channel-load-on-a-repeater"></a>

# リピーターのチャネル負荷を理解する

<a id="ja-overview"></a>

## 概要

PCES ファームウェアを実行しているリピーターは、自身とその無線チャネルがどれだけ混雑しているかの履歴を保持します。すなわち、どれだけ送信しているか、どれだけ復号しているか、チャネルがどれだけの頻度で占有されているか、そして送信キューがどれだけ埋まっているかです。
さらに、これらの統計を 1 分、15 分、1 時間、24 時間など、さまざまな時間ウィンドウの平均として保持します。
管理者 CLI コマンド `load` はその履歴を表示します。このコマンドは何も電波に送信しません。リピーターがもともと
保持しているカウンターを読み取るだけです。

完全な仕様はこちらにあります: [`load_protocol_spec.md`](load_protocol_spec.md)。

<a id="ja-1-check-it-is-on"></a>

## 1. 有効になっているか確認する

チャネル負荷は**デフォルトで有効**です。

```
get pces.load
> on
```

無効にするには (サンプリングなし、PCES サーバーへの応答なし、次の advert からその advert マーカービットがクリアされます)
`set pces.load off` を実行します。無効にすると履歴も空になります。

<a id="ja-2-example-output"></a>

## 2. 出力例

管理者として (リモートまたは USB 経由で) ログインし、CLI コマンド `load` を送信します。19 分間稼働していた
リピーターの例です:

```
load % tx/rx/busy q
1m 3.1/9.8/16.7 0.1/1
15m 3.2/6.6/19.2 0.1/2
1h(19) 2.8/5.8/17.6 0.1/2
```

1 行目は凡例です。それ以降の各行は 1 つの**時間ウィンドウ**で、その後に 4 つの数値が続きます:

| フィールド | 例 | 意味 |
|---|---|---|
| window | `1m` | その行が対象とする期間。最後に完了した分 (または時間) で終わります |
| tx | `3.1` | このリピーターが**送信**に費やした時間のウィンドウに対する % |
| rx | `9.8` | **復号したパケットの受信**に費やした時間のウィンドウに対する % |
| busy | `16.7` | 受信待機していた時間のうち、何らかの信号 (ノイズフロアより 6 dB 以上強い信号) で**チャネルが占有されていた** % |
| q | `0.1/2` | **送信キュー**: 毎秒読み取った、待機中パケット数の平均 / 同時最大数 |

tx と rx のパーセンテージは時間ウィンドウに対するパーセンテージです。busy は受信中の、復号されたものと
復号されなかったものの両方のエアタイムのパーセンテージです。したがって、復号されなかったもの (衝突、弱い信号、
干渉、ノイズによる) は busy − rx です。tx が低いときはその差は小さく、受信待機時間はウィンドウのおよそ (1 − tx)
です。busy を tx や rx と同じ尺度にするには、(1 − tx) を掛けます。たとえば
1m の行では 16.7 % × 0.969 ≈ 16.2 % がウィンドウに対する値で、チャネル全体の占有率は tx (3.1) + それ ≈ 19.3 % です (下記セクション 3 を参照)。

まとめると、1 行目は次のことを示しています: 直近 1 分間に、このリピーターは時間の 3.1 % で送信し、時間の 9.8 % で
パケットを復号し、時間の 16.7 % でチャネルが占有されているのを聞き、キューはほぼ
常に空でした (平均 0.1、待機は最大 1)。そしてエアタイムの約 6.9% はノイズによるものでした。

<a id="ja-the-windows"></a>

### ウィンドウ

| ラベル | 対象 |
|---|---|
| `1m` | 最後に完了した 1 分 |
| `15m` | 最後に完了した 15 分 |
| `1h` | 最後に完了した 60 分 |
| `24h` | 最後に完了した 24 時間 |
| `peak-Nh` | 直近 1 日で最も混雑していた完了済みの 1 時間 (busy の割合が最大)。最後に完了した時間の N 時間前 |

- **完了した分と時間だけが数えられます。** 進行中の分は除外されるため、すべての数値は
  完全な期間を対象とします。
- **再起動後、履歴は空から始まります。** 名前が示すよりもデータが少ないウィンドウは、その旨を
  括弧内に示します: `1h(19)` は 19 分、`24h(3h)` は 3 時間です。
- **直前のウィンドウと同じになるウィンドウは省略されます。** この例では `24h` は表示されていません。
  19 分後の時点では、それは `1h(19)` と同じ 19 分になるからです。`peak` は完了した 2 時間分が保持されると表示されます。
- 再起動後の最初の 1 分間はまだ何もありません。応答は
  `(first minute not complete)` で終わります。
- 統計は起動時から始まります。したがって、`peak-2h` はリピーターが何分に起動したかによって約 2〜3 時間前を意味します。

<a id="ja-3-making-sense-of-the-numbers"></a>

## 3. 数値の読み方
**tx、rx、busy は足し合わせても意味がありません。** これらは重なり合っています:

- **rx はほぼ busy の中に含まれます。** 復号中のパケットは信号レベルを上げるため、その時間は
  busy としても数えられます。(SNR が約 +5 dB 未満の弱いパケットだけは、busy として数えられずに復号されます。)
- **tx は決して busy の中に含まれません。** busy は無線が受信待機している間だけサンプリングされるため、リピーター自身の
  送信は busy として数えられることはなく、**busy は全時間ではなく*受信待機*時間に対する割合です**。

このリピーターが体感するチャネルの占有時間は、おおよそ次のとおりです:

```
occupied ≈ tx + max(busy, rx) × (1 − tx)
```

`1m` の行では: 3.1 + 16.7 × (1 − 0.031) ≈ **19.3 %**。3.1 + 9.8 + 16.7 = 29.6 % ではありません。それでは
復号したパケットを二重に数えることになります。

これは下限値です: 信号が RSSI をノイズフロアより 6dB 上に引き上げたとき、チャネルは busy として数えられます。
したがって、LoRa がまだ復号できる 6 dB しきい値未満の信号は busy として数えられません。SF7 では
SX1262 は SNR 約 −7.5 dB まで復号できます。busy として数えられるには、信号が RSSI を
ノイズフロアより 6 dB 上に引き上げる必要があり、それには SNR 約 +4.75 dB が必要です。その差である約 12 dB の帯域では、
パケットは復号されますが busy としては数えられません。

**busy − rx は復号できなかったトラフィックです。** この例では、受信待機時間の 16.7 − 9.8 ≈ 7 % に、
このリピーターが復号しなかった何かがチャネル上にありました: 衝突、弱すぎるか損傷していて
復号できないパケット、別の設定の LoRa トラフィック、または他のシステムからの干渉です。干渉は rx が少ないのに
busy が高い形で現れます。

**busy がパケットの到達にとって意味すること。** LoRa はおおよそ ALOHA のように振る舞います: 衝突せずに到達するパケットの
割合は、チャネルが埋まるにつれて低下します (約 e<sup>−2G</sup>、G は提供
負荷)。混雑したチャネルでは、強いリンクであっても衝突によってパケットが失われます。

**キュー。** 平均が 0 に近く最大が 1 または 2 であれば正常です: パケットは到着するのと同じ速さで出ていきます。
平均が 1 を上回り続ける、または最大が上がり続ける場合は、リピーターが求められる速さで送信できていないことを意味します:
デューティサイクル制限または混雑したチャネルがパケットを引き留めています。

<a id="ja-4-more-detail-over-usb"></a>

## 4. USB 経由でのより詳細な情報

USB シリアルコンソールで入力すると、`load` はヘッダーに加えて、ウィンドウごとにより詳しい行を出力します。たとえば (ここでの
数値は説明用です):

```
load: noise floor -112 dBm, busy above +6 dB, 19 min / 0 h kept, queue 0, pool 32 (31 free)
1m       tx 3.1% rx 9.8% busy 16.7% held 0.0% q 0.1/1 rx 14 tx 4 flood 11 dup 6 err 1 pool used 3 nobuf 0 qfull 0 (1 min)
```

| フィールド | 意味 |
|---|---|
| `noise floor` | 無線が測定したノイズフロア。busy はそれより `+6 dB` 以上上であることを意味します |
| `N min / N h kept` | これまでに保持されている履歴の量 |
| `queue`, `pool (free)` | 現在送信待ちのパケット。パケットバッファの総数と、現在空いている数 |
| `held` | パケットの準備ができていたのにデューティサイクル制限によって引き留められた時間のウィンドウに対する % |
| `rx`, `tx` | ウィンドウ内で復号したパケット数と送信したパケット数 |
| `flood`, `dup` | 受信した flood パケット数と、そのうちすでに見たコピーの数 |
| `err` | チェックに失敗した受信パケット (途中で損傷したもの) |
| `pool used` | 同時に使用されたパケットバッファの最大数。プールサイズと等しければ不足したことを意味します |
| `nobuf` | バッファが必要なのに空きがなかった回数 (ほとんどは受信パケットの破棄) |
| `qfull` | 送信または受信キューが満杯だったために破棄されたパケット |
| `(N min)` | このウィンドウが対象とする分数 |

<a id="ja-5-troubleshooting"></a>

## 5. トラブルシューティング

| 表示 | 意味 / 対処 |
|---|---|
| `load off (set pces.load on)` | チャネル負荷が無効です: `set pces.load on` |
| `(first minute not complete)` | 再起動した直後、または履歴がクリアされた直後です: 1 分待ってください |
| busy が `-` と表示される | busy がサンプリングされていません: 省電力が有効になっている (`powersaving on`: 読み取り値に偏りが生じるため、取得されません) か、ノイズフロアがまだ較正されていません。tx、rx、キューは引き続き正確です |
| busy が長時間 rx を大きく上回る | 復号できないトラフィック、または干渉です: アンテナと、その周波数を他に何が使っているかを確認してください |
| キューの平均が 1 を超える、または `held` が高い (USB) | リピーターがエアタイムの予算で許される以上の送信を求められています |
| `nobuf` または `qfull` が 0 を超える (USB) | バッファ不足で受信パケットが破棄されました: 混雑したハブでは、より大きなパケットプールを持つビルド (`-D PACKET_POOL_SIZE=64`) が必要な場合があります |

たとえばテストの前などに履歴を最初からやり直すには: `load clear`。

<a id="ja-cli"></a>

## CLI

| コマンド | |
|---|---|
| `get pces.load` / `set pces.load on\|off` | チャネル負荷の有効 / 無効。デフォルトは**有効**。無効にすると履歴も空になります |
| `load` | 履歴: ウィンドウごとの tx / rx / busy % とキュー (USB 経由ではより詳細) |
| `load clear` | 履歴を空にする |

関連: `get pces.reserve.load` はエアタイムリザーブ自身の 1 分間の数値、すなわち自身の TX と、
自身の TX に復号したパケットを加えたものを表示します ([`airtime-reserve_using.md`](airtime-reserve_using.md))。これは
busy を使用しないため、リピーターが復号できなかったトラフィックは数えません。

</details>

<a id="translation-zh"></a>

<details>
<summary><b>简体中文（机器翻译）</b></summary>

<a id="zh-understanding-channel-load-on-a-repeater"></a>

# 了解中继器的信道负载

<a id="zh-overview"></a>

## 概述

运行 PCES 固件的中继器会记录自身及其无线信道的繁忙程度：它发射了多少、解码了多少、信道被占用的频率，以及其发射队列有多满。
此外，它会把这些统计数据按不同时间窗口取平均值保存，例如 1 分钟、15 分钟、1 小时、24 小时。
管理员 CLI 命令 `load` 显示这些历史数据。它不在空中发送任何内容：只读取中继器本来就在维护的计数器。

完整规范见此处：[`load_protocol_spec.md`](load_protocol_spec.md)。

<a id="zh-1-check-it-is-on"></a>

## 1. 检查是否已开启

信道负载**默认开启**。

```
get pces.load
> on
```

要关闭它（不采样、不回答 PCES 服务器，并从下一次 advert 起清除其 advert 标记位）：`set pces.load off`。关闭还会清空历史数据。

<a id="zh-2-example-output"></a>

## 2. 输出示例

以管理员身份登录（远程或通过 USB），然后发送 CLI 命令 `load`。以下示例来自一台已运行 19 分钟的中继器：

```
load % tx/rx/busy q
1m 3.1/9.8/16.7 0.1/1
15m 3.2/6.6/19.2 0.1/2
1h(19) 2.8/5.8/17.6 0.1/2
```

第一行是图例。之后每一行是一个**时间窗口**，后跟四个数值：

| 字段 | 示例 | 含义 |
|---|---|---|
| 窗口 | `1m` | 该行覆盖的时段，截止于最后一个完整的分钟（或小时） |
| tx | `3.1` | 该中继器在窗口内用于**发射**的时间百分比 |
| rx | `9.8` | 窗口内用于**接收并解码数据包**的时间百分比 |
| busy | `16.7` | 在其监听时间中，**信道被任何信号占用**（信号高出底噪 6 dB 以上）的百分比 |
| q | `0.1/2` | 其**发射队列**：每秒读取一次，平均值 / 同时等待的最多数据包数 |

Tx 和 Rx 百分比是相对于时间窗口的百分比。Busy 是接收期间已解码和未解码的空中时间所占的百分比。因此，未解码部分（由于碰撞、信号过弱或干扰；噪声）为 busy − rx。tx 较低时差别很小：监听时间约为窗口的 (1 − tx)。要把 busy 换算到与 tx 和 rx 相同的尺度，将其乘以 (1 − tx)。例如，对于 1m 这一行，即 16.7 % × 0.969 ≈ 16.2 % 的窗口时间，而整个信道占用率为 tx (3.1) + 该值 ≈ 19.3 %（见下文第 3 节）。

概括来说，第一行表示：在最近一分钟内，该中继器有 3.1 % 的时间在发射，有 9.8 % 的时间在解码数据包，听到信道被占用的时间为 16.7 %，且其队列几乎一直为空（平均 0.1，最多 1 个在等待）。另有约 6.9% 的空中时间来自噪声。

<a id="zh-the-windows"></a>

### 窗口

| 标签 | 覆盖范围 |
|---|---|
| `1m` | 最近一个完整的分钟 |
| `15m` | 最近 15 个完整的分钟 |
| `1h` | 最近 60 个完整的分钟 |
| `24h` | 最近 24 个完整的小时 |
| `peak-Nh` | 过去一天中最繁忙的完整小时（busy 占比最高），位于最后一个完整小时之前 N 小时 |

- **只计入完整的分钟和小时。**正在进行的分钟不计入，因此每个数值都覆盖一个完整的时段。
- **重启后历史数据从空开始。**数据少于其名称所示时长的窗口会在括号中注明：`1h(19)` 为 19 分钟，`24h(3h)` 为 3 小时。
- **会与前一个窗口重复的窗口不显示。**在示例中，`24h` 未显示：运行 19 分钟后，它与 `1h(19)` 是同样的 19 分钟。保存了两个完整小时后才会出现 `peak`。
- 重启后的第一分钟内还没有任何数据：回复以 `(first minute not complete)` 结尾。
- 统计从启动时开始。因此，`peak-2h` 表示约 2–3 小时前，具体取决于中继器在哪一分钟启动。

<a id="zh-3-making-sense-of-the-numbers"></a>

## 3. 理解这些数字
**tx、rx 和 busy 加起来并不等于总和。**它们彼此重叠：

- **rx 大部分包含在 busy 之内。**正在解码的数据包会抬高信号电平，因此这段时间也被计为 busy。（只有 SNR 低于约 +5 dB 的弱数据包被解码时不计为 busy。）
- **tx 从不包含在 busy 之内。**busy 只在无线电监听时采样，因此中继器自身的发射从不计为 busy，并且 **busy 是*监听*时间的占比，而不是全部时间的占比**。

从该中继器的角度看，信道被占用的时间约为：

```
occupied ≈ tx + max(busy, rx) × (1 − tx)
```

对于 `1m` 这一行：3.1 + 16.7 × (1 − 0.031) ≈ **19.3 %**。而不是 3.1 + 9.8 + 16.7 = 29.6 %，那样会把已解码的数据包计算两次。

这是一个下限：当信号使 RSSI 高出底噪 6dB 时，信道才计为 busy。因此，低于 6 dB 阈值但 LoRa 仍能解码的信号不计为 busy。在 SF7 下，SX1262 可解码低至约 −7.5 dB 的 SNR。要计为 busy，信号必须使 RSSI 高出底噪 6 dB，这需要约 +4.75 dB 的 SNR。两者之差约为 12 dB 的区间，在此区间内数据包可以解码，却不计为 busy。

**busy − rx 是它无法解码的流量。**在示例中，16.7 − 9.8 ≈ 7 % 的监听时间里信道上有该中继器未能解码的内容：碰撞、过弱或受损而无法解码的数据包、其他参数设置下的 LoRa 流量，或来自其他系统的干扰。干扰表现为 busy 高而 rx 很少。

**busy 对数据包能否送达意味着什么。**LoRa 的行为大致类似 ALOHA：无碰撞送达的数据包比例随信道变满而下降（约为 e<sup>−2G</sup>，G 为提供负载）。繁忙的信道即使在强链路上也会因碰撞而丢包。

**队列。**平均值接近 0、最大值为 1 或 2 属于正常：数据包到达多快就离开多快。平均值持续高于 1，或最大值不断攀升，表示中继器发送的速度跟不上要求：其占空比限制或繁忙的信道使数据包被扣住。

<a id="zh-4-more-detail-over-usb"></a>

## 4. 通过 USB 查看更多细节

在 USB 串口控制台中输入时，`load` 会为每个窗口打印更完整的一行，并附加一个标题行。例如（此处数字仅作示意）：

```
load: noise floor -112 dBm, busy above +6 dB, 19 min / 0 h kept, queue 0, pool 32 (31 free)
1m       tx 3.1% rx 9.8% busy 16.7% held 0.0% q 0.1/1 rx 14 tx 4 flood 11 dup 6 err 1 pool used 3 nobuf 0 qfull 0 (1 min)
```

| 字段 | 含义 |
|---|---|
| `noise floor` | 无线电测得的底噪；busy 表示高出它 `+6 dB` 以上 |
| `N min / N h kept` | 目前已保存的历史数据量 |
| `queue`, `pool (free)` | 当前等待发送的数据包；数据包缓冲区总数，以及当前空闲数 |
| `held` | 窗口内数据包已就绪但被占空比限制扣住的时间百分比 |
| `rx`, `tx` | 窗口内解码和发送的数据包数 |
| `flood`, `dup` | 收到的 flood 数据包，以及其中已见过的副本数 |
| `err` | 收到但校验失败的数据包（途中受损） |
| `pool used` | 同时使用的最多数据包缓冲区数；等于缓冲池大小表示已耗尽 |
| `nobuf` | 需要缓冲区但没有空闲缓冲区的次数（多数情况是收到的数据包被丢弃） |
| `qfull` | 因发送或接收队列已满而丢弃的数据包数 |
| `(N min)` | 该窗口覆盖的分钟数 |

<a id="zh-5-troubleshooting"></a>

## 5. 故障排除

| 你看到 | 含义 / 应对方法 |
|---|---|
| `load off (set pces.load on)` | 信道负载已关闭：`set pces.load on` |
| `(first minute not complete)` | 刚刚重启，或历史数据刚被清除：等待一分钟 |
| busy 显示 `-` | busy 未在采样：省电模式已开启（`powersaving on`：读数会有偏差，因此不采样），或底噪尚未校准。tx、rx 和队列仍然准确 |
| busy 长时间远高于 rx | 存在它无法解码的流量或干扰：检查天线，以及还有什么在使用该频率 |
| 队列平均值高于 1，或 `held` 偏高（USB） | 要求中继器发送的量超出了其空中时间预算 |
| `nobuf` 或 `qfull` 大于 0（USB） | 收到的数据包因缺少缓冲区而被丢弃：繁忙的枢纽节点可能需要使用更大数据包缓冲池的构建（`-D PACKET_POOL_SIZE=64`） |

要重新开始记录历史数据，例如在测试之前：`load clear`。

<a id="zh-cli"></a>

## CLI

| 命令 | |
|---|---|
| `get pces.load` / `set pces.load on\|off` | 开启或关闭信道负载。默认**开启**；关闭还会清空历史数据 |
| `load` | 历史数据：每个窗口的 tx / rx / busy % 以及队列（通过 USB 可查看更多细节） |
| `load clear` | 清空历史数据 |

相关：`get pces.reserve.load` 显示空中时间预留自己的一分钟数据，即自身 TX 以及自身 TX 加已解码数据包（[`airtime-reserve_using.md`](airtime-reserve_using.md)）。它不使用 busy，因此不计入中继器无法解码的流量。

</details>
