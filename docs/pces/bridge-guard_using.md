# Stopping Bridged Floods on a Repeater (Bridge Guard)

🌐 [Español](#translation-es) · [Français](#translation-fr) · [Deutsch](#translation-de) · [日本語](#translation-ja) · [简体中文](#translation-zh) (machine translations, at the end of this page)

## Overview

An Internet bridge hears packets in one place and transmits them somewhere else. When it plays a
far-away mesh onto your air, the first repeater that hears those packets floods them into your mesh,
and every repeater after it does the same. On 2026-12-26 a bridge brought a Florida mesh into the New
Hampshire Seacoast this way: hundreds of floods a day, and nearby repeaters that stopped answering.

With the bridge guard on, a repeater stops relaying that traffic. It uses two rules:

1. **Far adverts.** A flood advert carries its origin's position and the number of hops it travelled.
   One that came farther than radio can carry it in that many hops is not relayed.
2. **Hops that carry far adverts.** The hops those adverts came through are learned. Once far adverts
   from two different nodes have come through a hop, and no local advert has, floods through that hop
   are not relayed for a day: chat, messages, requests, anything.

It sends nothing on air and never touches direct packets. It is **off by default**.

The full specification, with the data behind the limits: [`bridge-guard_protocol_spec.md`](bridge-guard_protocol_spec.md).

## 1. Before You Turn It On

**The repeater needs its own position.** Without one the guard can't measure distances and does nothing.
Check it with `get lat` and `get lon`; set it with `set lat <degrees>` and `set lon <degrees>`.
It doesn't have to be exact: the limits are hundreds of kilometres.

**Rule 2 needs paths with 2-byte hops (or wider).** A 1-byte hop is shared by hundreds of nodes, so the
guard never learns one. On a mesh where nodes use 1-byte path hashes only rule 1 works. That still
stops a bridge's adverts, so your nodes don't learn far-away contacts and start messaging them.

**What it costs:** about 3.8 KB of RAM and a little work per flood. Nothing is transmitted.

## 2. Turn It On

```
set pces.bridge on
OK
```

The setting is saved and survives a reboot. `set pces.bridge off` turns it off again.

## 3. Check It Is Working

```
get pces.bridge
> on reach=400 link=150 far_adverts=10 dropped=759 marked=6
```

(Illustrative figures.)

| Field | Meaning |
|---|---|
| `on` / `off` | the switch |
| `reach`, `link` | the distance limits in km (section 4) |
| `far_adverts` | adverts not relayed because they came from too far for their path (rule 1) |
| `dropped` | floods not relayed because their path had a marked hop (rule 2) |
| `marked` | hops marked now |

The counts are kept since the restart or `pces.bridge.clear`. A note at the end means the guard isn't
fully working:

- `(no position set: inactive)`: set the repeater's position (section 1).
- `(local table full: not marking)`: the repeater has heard more local hops in a day than it can
  remember, so it doesn't mark new ones (it could mark a local one by mistake). Marks already made stay.

On a quiet mesh with no bridge, every count stays at 0. That is normal.

**The marked hops:**

```
pces.bridge.list
> FBC9 o=2 d=412 3h
6B03 o=2 d=198 3h
```

(Illustrative.) Each line is a hop (the first 2 bytes of a relay's key), newest first: `o` far
origins seen through it, `d` floods dropped through it, then hours since the last far advert through it.
`> none marked` when there are none.

A mark lasts 24 hours after the last far advert through that hop. A local advert through it unmarks it at once.

## 4. Choosing reach and link

An advert is **far** when its origin is farther than `reach` + (links − 1) × `link` km, where links is
its hop count + 1. The defaults are `reach` 400 km and `link` 150 km: one long link of up to 400 km,
then 150 km for each further link.

These defaults were checked against four days of adverts heard near Manchester NH: no local advert was
far, and every bridged one was. Real single links there reach about 175 km. Local adverts average 11 km
per link.

Change them only if your mesh has longer links than that, for example mountain-top or airborne nodes:

```
set pces.bridge.reach 500
set pces.bridge.link 200
```

Each takes 1 to 5000 km and is saved. Higher limits stop fewer bridges; a bridge from a few
hundred kilometres away looks like a long radio path and can't be told apart this way.

## 5. Troubleshooting

**A local node's adverts aren't getting through.** Its advert may give a wrong position (a typo, or a
position copied from somewhere else). The guard then sees it as far and doesn't relay its adverts beyond
this repeater. Its other traffic still passes: rule 2 needs two different far origins, and a local node's
neighbours relay local adverts too. Fix the node's position.

**A hop you know is local is in `pces.bridge.list`.** That shouldn't happen, because any local advert
through it unmarks it. `pces.bridge.clear` forgets every mark at once. Please report it, with the
`pces.bridge.list` line, the time, and what that node is.

**Bridged floods still get through.** Learning waits for the bridge's adverts, which come every few
hours: in the Florida case the first marks came 7 hours after the first bridged flood. A bridge that
passes no adverts, or rewrites paths, isn't caught.

**The counts reset.** The marks and counts are kept in RAM: a reboot forgets them, and the guard learns
again from the next adverts. The settings themselves are saved.

## CLI

| Command | |
|---|---|
| `get pces.bridge` | the switch, the limits, the counts and the number of marked hops |
| `set pces.bridge on\|off` | the bridge guard on or off. Default **off** |
| `set pces.bridge.reach <km>` | the one long link allowed (default 400) |
| `set pces.bridge.link <km>` | each further link (default 150) |
| `pces.bridge.list` | the marked hops, newest first |
| `pces.bridge.clear` | forget every marked hop and the counts |

<!-- translations -->
<!-- Machine translations of the English above, last run at 29c51525 by tools/release/translate_docs.py. Edit the English, not these. -->

---

<a id="translations"></a>

## Translations

<a id="translation-es"></a>

<details>
<summary><b>Español (traducción automática)</b></summary>

<a id="es-stopping-bridged-floods-on-a-repeater-bridge-guard"></a>

# Detener floods puenteados en un repetidor (Bridge Guard)

<a id="es-overview"></a>

## Descripción general

Un puente por Internet escucha paquetes en un lugar y los transmite en otro. Cuando reproduce una
malla lejana en tu aire, el primer repetidor que oye esos paquetes los retransmite como flood en tu
malla, y cada repetidor siguiente hace lo mismo. El 2026-12-26 un puente trajo así una malla de Florida
a la costa de New Hampshire: cientos de floods al día, y repetidores cercanos que dejaron de responder.

Con el bridge guard activado, un repetidor deja de retransmitir ese tráfico. Usa dos reglas:

1. **Adverts lejanos.** Un advert de flood lleva la posición de su origen y el número de saltos que
   recorrió. Uno que llegó desde más lejos de lo que la radio puede cubrir en esos saltos no se retransmite.
2. **Saltos que llevan adverts lejanos.** Se aprenden los saltos por los que llegaron esos adverts. Cuando
   han pasado por un salto adverts lejanos de dos nodos distintos, y ningún advert local, los floods a través
   de ese salto no se retransmiten durante un día: chat, mensajes, solicitudes, cualquier cosa.

No envía nada al aire y nunca toca los paquetes directos. Está **desactivado por defecto**.

La especificación completa, con los datos detrás de los límites: [`bridge-guard_protocol_spec.md`](bridge-guard_protocol_spec.md).

<a id="es-1-before-you-turn-it-on"></a>

## 1. Antes de activarlo

**El repetidor necesita su propia posición.** Sin ella el guard no puede medir distancias y no hace nada.
Compruébala con `get lat` y `get lon`; configúrala con `set lat <degrees>` y `set lon <degrees>`.
No tiene que ser exacta: los límites son de cientos de kilómetros.

**La regla 2 necesita rutas con saltos de 2 bytes (o más).** Un salto de 1 byte lo comparten cientos de nodos,
así que el guard nunca aprende uno. En una malla donde los nodos usan hashes de ruta de 1 byte solo funciona la
regla 1. Aun así detiene los adverts de un puente, de modo que tus nodos no aprenden contactos lejanos ni
empiezan a enviarles mensajes.

**Lo que cuesta:** unos 3.8 KB de RAM y un poco de trabajo por flood. No se transmite nada.

<a id="es-2-turn-it-on"></a>

## 2. Actívalo

```
set pces.bridge on
OK
```

El ajuste se guarda y sobrevive a un reinicio. `set pces.bridge off` lo desactiva de nuevo.

<a id="es-3-check-it-is-working"></a>

## 3. Comprueba que funciona

```
get pces.bridge
> on reach=400 link=150 far_adverts=10 dropped=759 marked=6
```

(Cifras ilustrativas.)

| Campo | Significado |
|---|---|
| `on` / `off` | el interruptor |
| `reach`, `link` | los límites de distancia en km (sección 4) |
| `far_adverts` | adverts no retransmitidos porque venían de demasiado lejos para su ruta (regla 1) |
| `dropped` | floods no retransmitidos porque su ruta tenía un salto marcado (regla 2) |
| `marked` | saltos marcados ahora |

Los contadores cuentan desde el reinicio o `pces.bridge.clear`. Una nota al final significa que el guard no
funciona del todo:

- `(no position set: inactive)`: configura la posición del repetidor (sección 1).
- `(local table full: not marking)`: el repetidor ha oído en un día más saltos locales de los que puede
  recordar, así que no marca saltos nuevos (podría marcar uno local por error). Las marcas ya hechas se mantienen.

En una malla tranquila sin puente, todos los contadores se quedan en 0. Es normal.

**Los saltos marcados:**

```
pces.bridge.list
> FBC9 o=2 d=412 3h
6B03 o=2 d=198 3h
```

(Ilustrativo.) Cada línea es un salto (los 2 primeros bytes de la clave de un relé), el más reciente primero:
`o` orígenes lejanos vistos a través de él, `d` floods descartados a través de él, y luego las horas desde el
último advert lejano a través de él. `> none marked` cuando no hay ninguno.

Una marca dura 24 horas después del último advert lejano a través de ese salto. Un advert local a través de él
la quita de inmediato.

<a id="es-4-choosing-reach-and-link"></a>

## 4. Elegir reach y link

Un advert es **lejano** cuando su origen está a más de `reach` + (enlaces − 1) × `link` km, donde enlaces es
su número de saltos + 1. Los valores por defecto son `reach` 400 km y `link` 150 km: un enlace largo de hasta
400 km, y luego 150 km por cada enlace adicional.

Estos valores por defecto se comprobaron con cuatro días de adverts oídos cerca de Manchester NH: ningún advert
local fue lejano, y todos los puenteados sí. Los enlaces individuales reales allí llegan a unos 175 km. Los
adverts locales promedian 11 km por enlace.

Cámbialos solo si tu malla tiene enlaces más largos que eso, por ejemplo nodos en cimas de montaña o en el aire:

```
set pces.bridge.reach 500
set pces.bridge.link 200
```

Cada uno acepta de 1 a 5000 km y se guarda. Límites más altos detienen menos puentes; un puente desde unos pocos
cientos de kilómetros parece una ruta de radio larga y no se puede distinguir de esta manera.

<a id="es-5-troubleshooting"></a>

## 5. Solución de problemas

**Los adverts de un nodo local no pasan.** Puede que su advert dé una posición incorrecta (un error tipográfico,
o una posición copiada de otro sitio). El guard lo ve entonces como lejano y no retransmite sus adverts más allá
de este repetidor. El resto de su tráfico sigue pasando: la regla 2 necesita dos orígenes lejanos distintos, y los
vecinos de un nodo local también retransmiten adverts locales. Corrige la posición del nodo.

**Un salto que sabes que es local aparece en `pces.bridge.list`.** No debería ocurrir, porque cualquier advert
local a través de él lo desmarca. `pces.bridge.clear` olvida todas las marcas a la vez. Por favor, infórmalo, con
la línea de `pces.bridge.list`, la hora y qué nodo es.

**Los floods puenteados siguen pasando.** El aprendizaje espera a los adverts del puente, que llegan cada pocas
horas: en el caso de Florida las primeras marcas llegaron 7 horas después del primer flood puenteado. Un puente
que no pasa adverts, o que reescribe las rutas, no se detecta.

**Los contadores se reinician.** Las marcas y los contadores se guardan en RAM: un reinicio los olvida, y el guard
vuelve a aprender de los siguientes adverts. Los ajustes en sí se guardan.

<a id="es-cli"></a>

## CLI

| Comando | |
|---|---|
| `get pces.bridge` | el interruptor, los límites, los contadores y el número de saltos marcados |
| `set pces.bridge on\|off` | el bridge guard activado o desactivado. Por defecto **off** |
| `set pces.bridge.reach <km>` | el único enlace largo permitido (por defecto 400) |
| `set pces.bridge.link <km>` | cada enlace adicional (por defecto 150) |
| `pces.bridge.list` | los saltos marcados, el más reciente primero |
| `pces.bridge.clear` | olvida todos los saltos marcados y los contadores |

</details>

<a id="translation-fr"></a>

<details>
<summary><b>Français (traduction automatique)</b></summary>

<a id="fr-stopping-bridged-floods-on-a-repeater-bridge-guard"></a>

# Arrêter les floods pontés sur un répéteur (Bridge Guard)

<a id="fr-overview"></a>

## Vue d'ensemble

Un pont Internet capte des paquets à un endroit et les transmet ailleurs. Quand il diffuse un maillage
lointain sur vos ondes, le premier répéteur qui entend ces paquets les relaie en flood dans votre
maillage, et chaque répéteur suivant fait de même. Le 2026-12-26, un pont a ainsi amené un maillage de
Floride sur la côte du New Hampshire : des centaines de floods par jour, et des répéteurs voisins qui ne
répondaient plus.

Avec le bridge guard activé, un répéteur cesse de relayer ce trafic. Il applique deux règles :

1. **Adverts lointains.** Un advert en flood porte la position de son origine et le nombre de sauts
   parcourus. Un advert venu de plus loin que la radio ne peut le porter en autant de sauts n'est pas relayé.
2. **Sauts qui portent des adverts lointains.** Les sauts par lesquels ces adverts sont passés sont appris.
   Dès que des adverts lointains de deux nœuds différents sont passés par un saut, et aucun advert local,
   les floods passant par ce saut ne sont plus relayés pendant un jour : chat, messages, requêtes, tout.

Il n'émet rien et ne touche jamais aux paquets directs. Il est **désactivé par défaut**.

La spécification complète, avec les données derrière les limites : [`bridge-guard_protocol_spec.md`](bridge-guard_protocol_spec.md).

<a id="fr-1-before-you-turn-it-on"></a>

## 1. Avant de l'activer

**Le répéteur a besoin de sa propre position.** Sans elle, le guard ne peut pas mesurer de distances et ne fait rien.
Vérifiez-la avec `get lat` et `get lon` ; définissez-la avec `set lat <degrees>` et `set lon <degrees>`.
Elle n'a pas besoin d'être exacte : les limites se comptent en centaines de kilomètres.

**La règle 2 a besoin de chemins à sauts de 2 octets (ou plus).** Un saut de 1 octet est partagé par des centaines
de nœuds, donc le guard n'en apprend jamais. Sur un maillage où les nœuds utilisent des hachages de chemin de 1 octet,
seule la règle 1 fonctionne. Elle arrête quand même les adverts d'un pont, si bien que vos nœuds n'apprennent pas de
contacts lointains et ne commencent pas à leur envoyer des messages.

**Ce que ça coûte :** environ 3.8 KB de RAM et un peu de travail par flood. Rien n'est transmis.

<a id="fr-2-turn-it-on"></a>

## 2. L'activer

```
set pces.bridge on
OK
```

Le réglage est enregistré et survit à un redémarrage. `set pces.bridge off` le désactive à nouveau.

<a id="fr-3-check-it-is-working"></a>

## 3. Vérifier qu'il fonctionne

```
get pces.bridge
> on reach=400 link=150 far_adverts=10 dropped=759 marked=6
```

(Chiffres illustratifs.)

| Champ | Signification |
|---|---|
| `on` / `off` | l'interrupteur |
| `reach`, `link` | les limites de distance en km (section 4) |
| `far_adverts` | adverts non relayés car venus de trop loin pour leur chemin (règle 1) |
| `dropped` | floods non relayés car leur chemin avait un saut marqué (règle 2) |
| `marked` | sauts marqués en ce moment |

Les compteurs courent depuis le redémarrage ou `pces.bridge.clear`. Une note à la fin signifie que le guard ne
fonctionne pas pleinement :

- `(no position set: inactive)` : définissez la position du répéteur (section 1).
- `(local table full: not marking)` : le répéteur a entendu en un jour plus de sauts locaux qu'il ne peut en
  retenir, donc il ne marque pas de nouveaux sauts (il pourrait en marquer un local par erreur). Les marques déjà
  posées restent.

Sur un maillage calme sans pont, tous les compteurs restent à 0. C'est normal.

**Les sauts marqués :**

```
pces.bridge.list
> FBC9 o=2 d=412 3h
6B03 o=2 d=198 3h
```

(Illustratif.) Chaque ligne est un saut (les 2 premiers octets de la clé d'un relais), le plus récent d'abord :
`o` origines lointaines vues par lui, `d` floods rejetés par lui, puis les heures depuis le dernier advert lointain
passé par lui. `> none marked` quand il n'y en a aucun.

Une marque dure 24 heures après le dernier advert lointain passé par ce saut. Un advert local passant par lui la
lève aussitôt.

<a id="fr-4-choosing-reach-and-link"></a>

## 4. Choisir reach et link

Un advert est **lointain** quand son origine est à plus de `reach` + (liens − 1) × `link` km, où liens vaut son
nombre de sauts + 1. Les valeurs par défaut sont `reach` 400 km et `link` 150 km : un long lien jusqu'à 400 km,
puis 150 km par lien supplémentaire.

Ces valeurs par défaut ont été vérifiées sur quatre jours d'adverts entendus près de Manchester NH : aucun advert
local n'était lointain, et tous les adverts pontés l'étaient. Les vrais liens simples y atteignent environ 175 km.
Les adverts locaux font en moyenne 11 km par lien.

Ne les changez que si votre maillage a des liens plus longs que cela, par exemple des nœuds au sommet d'une
montagne ou en vol :

```
set pces.bridge.reach 500
set pces.bridge.link 200
```

Chacun accepte de 1 à 5000 km et est enregistré. Des limites plus hautes arrêtent moins de ponts ; un pont venant
de quelques centaines de kilomètres ressemble à un long chemin radio et ne peut pas être distingué de cette façon.

<a id="fr-5-troubleshooting"></a>

## 5. Dépannage

**Les adverts d'un nœud local ne passent pas.** Son advert donne peut-être une position fausse (une faute de frappe,
ou une position copiée d'ailleurs). Le guard le voit alors comme lointain et ne relaie pas ses adverts au-delà de ce
répéteur. Le reste de son trafic passe toujours : la règle 2 exige deux origines lointaines différentes, et les
voisins d'un nœud local relaient aussi des adverts locaux. Corrigez la position du nœud.

**Un saut que vous savez local figure dans `pces.bridge.list`.** Cela ne devrait pas arriver, car tout advert local
passant par lui le démarque. `pces.bridge.clear` oublie toutes les marques d'un coup. Merci de le signaler, avec la
ligne de `pces.bridge.list`, l'heure et ce qu'est ce nœud.

**Des floods pontés passent encore.** L'apprentissage attend les adverts du pont, qui arrivent toutes les quelques
heures : dans le cas de la Floride, les premières marques sont venues 7 heures après le premier flood ponté. Un pont
qui ne laisse passer aucun advert, ou qui réécrit les chemins, n'est pas détecté.

**Les compteurs se remettent à zéro.** Les marques et les compteurs sont gardés en RAM : un redémarrage les oublie, et
le guard réapprend à partir des adverts suivants. Les réglages eux-mêmes sont enregistrés.

<a id="fr-cli"></a>

## CLI

| Commande | |
|---|---|
| `get pces.bridge` | l'interrupteur, les limites, les compteurs et le nombre de sauts marqués |
| `set pces.bridge on\|off` | le bridge guard activé ou désactivé. Par défaut **off** |
| `set pces.bridge.reach <km>` | le seul long lien autorisé (par défaut 400) |
| `set pces.bridge.link <km>` | chaque lien supplémentaire (par défaut 150) |
| `pces.bridge.list` | les sauts marqués, le plus récent d'abord |
| `pces.bridge.clear` | oublie tous les sauts marqués et les compteurs |

</details>

<a id="translation-de"></a>

<details>
<summary><b>Deutsch (maschinelle Übersetzung)</b></summary>

<a id="de-stopping-bridged-floods-on-a-repeater-bridge-guard"></a>

# Gebridgte Floods auf einem Repeater stoppen (Bridge Guard)

<a id="de-overview"></a>

## Überblick

Eine Internet-Bridge empfängt Pakete an einem Ort und sendet sie an einem anderen aus. Spielt sie ein
fernes Mesh in Ihre Funkumgebung ein, flutet der erste Repeater, der diese Pakete hört, sie in Ihr Mesh,
und jeder weitere Repeater tut dasselbe. Am 2026-12-26 brachte eine Bridge auf diese Weise ein Mesh aus
Florida an die Küste von New Hampshire: Hunderte Floods pro Tag, und Repeater in der Nähe, die nicht mehr
antworteten.

Mit eingeschaltetem Bridge Guard leitet ein Repeater diesen Verkehr nicht mehr weiter. Er nutzt zwei Regeln:

1. **Ferne Adverts.** Ein Flood-Advert trägt die Position seines Ursprungs und die Zahl der Hops, die es
   zurückgelegt hat. Eines, das von weiter her kam, als Funk es in so vielen Hops tragen kann, wird nicht weitergeleitet.
2. **Hops, die ferne Adverts tragen.** Die Hops, über die solche Adverts kamen, werden gelernt. Sobald ferne
   Adverts von zwei verschiedenen Knoten über einen Hop kamen und kein lokales Advert, werden Floods über
   diesen Hop einen Tag lang nicht weitergeleitet: Chat, Nachrichten, Anfragen, alles.

Er sendet nichts aus und rührt Direktpakete nie an. Er ist **standardmäßig aus**.

Die vollständige Spezifikation mit den Daten hinter den Grenzwerten: [`bridge-guard_protocol_spec.md`](bridge-guard_protocol_spec.md).

<a id="de-1-before-you-turn-it-on"></a>

## 1. Bevor Sie ihn einschalten

**Der Repeater braucht seine eigene Position.** Ohne sie kann der Guard keine Entfernungen messen und tut nichts.
Prüfen Sie sie mit `get lat` und `get lon`; setzen Sie sie mit `set lat <degrees>` und `set lon <degrees>`.
Sie muss nicht genau sein: Die Grenzwerte liegen bei Hunderten Kilometern.

**Regel 2 braucht Pfade mit 2-Byte-Hops (oder breiter).** Einen 1-Byte-Hop teilen sich Hunderte Knoten, daher
lernt der Guard nie einen. In einem Mesh, dessen Knoten 1-Byte-Pfad-Hashes verwenden, wirkt nur Regel 1. Sie stoppt
trotzdem die Adverts einer Bridge, sodass Ihre Knoten keine fernen Kontakte lernen und ihnen keine Nachrichten senden.

**Was es kostet:** etwa 3.8 KB RAM und etwas Arbeit pro Flood. Es wird nichts gesendet.

<a id="de-2-turn-it-on"></a>

## 2. Einschalten

```
set pces.bridge on
OK
```

Die Einstellung wird gespeichert und übersteht einen Neustart. `set pces.bridge off` schaltet ihn wieder aus.

<a id="de-3-check-it-is-working"></a>

## 3. Prüfen, ob er arbeitet

```
get pces.bridge
> on reach=400 link=150 far_adverts=10 dropped=759 marked=6
```

(Beispielwerte.)

| Feld | Bedeutung |
|---|---|
| `on` / `off` | der Schalter |
| `reach`, `link` | die Entfernungsgrenzen in km (Abschnitt 4) |
| `far_adverts` | Adverts, die nicht weitergeleitet wurden, weil sie für ihren Pfad von zu weit her kamen (Regel 1) |
| `dropped` | Floods, die nicht weitergeleitet wurden, weil ihr Pfad einen markierten Hop hatte (Regel 2) |
| `marked` | derzeit markierte Hops |

Die Zähler laufen seit dem Neustart oder `pces.bridge.clear`. Ein Hinweis am Ende bedeutet, dass der Guard nicht
vollständig arbeitet:

- `(no position set: inactive)`: Setzen Sie die Position des Repeaters (Abschnitt 1).
- `(local table full: not marking)`: Der Repeater hat an einem Tag mehr lokale Hops gehört, als er sich merken
  kann, daher markiert er keine neuen (er könnte versehentlich einen lokalen markieren). Bereits gesetzte Markierungen bleiben.

In einem ruhigen Mesh ohne Bridge bleiben alle Zähler bei 0. Das ist normal.

**Die markierten Hops:**

```
pces.bridge.list
> FBC9 o=2 d=412 3h
6B03 o=2 d=198 3h
```

(Beispiel.) Jede Zeile ist ein Hop (die ersten 2 Bytes des Schlüssels eines Relays), der neueste zuerst: `o` ferne
Ursprünge, die über ihn gesehen wurden, `d` über ihn verworfene Floods, dann die Stunden seit dem letzten fernen
Advert über ihn. `> none marked`, wenn es keine gibt.

Eine Markierung hält 24 Stunden nach dem letzten fernen Advert über diesen Hop. Ein lokales Advert über ihn hebt sie
sofort auf.

<a id="de-4-choosing-reach-and-link"></a>

## 4. reach und link wählen

Ein Advert ist **fern**, wenn sein Ursprung weiter entfernt ist als `reach` + (Links − 1) × `link` km, wobei Links
seine Hop-Zahl + 1 ist. Die Standardwerte sind `reach` 400 km und `link` 150 km: ein langer Link bis 400 km,
dann 150 km für jeden weiteren Link.

Diese Standardwerte wurden an vier Tagen von Adverts geprüft, die bei Manchester NH gehört wurden: Kein lokales
Advert war fern, und jedes gebridgte war es. Echte Einzellinks reichen dort bis etwa 175 km. Lokale Adverts kommen
im Mittel auf 11 km pro Link.

Ändern Sie sie nur, wenn Ihr Mesh längere Links hat, zum Beispiel Knoten auf Berggipfeln oder in der Luft:

```
set pces.bridge.reach 500
set pces.bridge.link 200
```

Jeder Wert nimmt 1 bis 5000 km an und wird gespeichert. Höhere Grenzen stoppen weniger Bridges; eine Bridge aus
wenigen hundert Kilometern Entfernung sieht wie ein langer Funkpfad aus und lässt sich so nicht unterscheiden.

<a id="de-5-troubleshooting"></a>

## 5. Fehlerbehebung

**Die Adverts eines lokalen Knotens kommen nicht durch.** Sein Advert gibt vielleicht eine falsche Position an (ein
Tippfehler oder eine von anderswo kopierte Position). Der Guard hält ihn dann für fern und leitet seine Adverts nicht
über diesen Repeater hinaus weiter. Sein übriger Verkehr kommt weiter durch: Regel 2 braucht zwei verschiedene ferne
Ursprünge, und die Nachbarn eines lokalen Knotens leiten auch lokale Adverts weiter. Korrigieren Sie die Position des Knotens.

**Ein Hop, von dem Sie wissen, dass er lokal ist, steht in `pces.bridge.list`.** Das sollte nicht vorkommen, denn jedes
lokale Advert über ihn hebt die Markierung auf. `pces.bridge.clear` vergisst alle Markierungen auf einmal. Bitte melden
Sie es, mit der Zeile aus `pces.bridge.list`, der Uhrzeit und welcher Knoten das ist.

**Gebridgte Floods kommen noch durch.** Das Lernen wartet auf die Adverts der Bridge, die alle paar Stunden kommen: Im
Fall Florida kamen die ersten Markierungen 7 Stunden nach dem ersten gebridgten Flood. Eine Bridge, die keine Adverts
durchlässt oder Pfade umschreibt, wird nicht erkannt.

**Die Zähler werden zurückgesetzt.** Markierungen und Zähler liegen im RAM: Ein Neustart vergisst sie, und der Guard
lernt aus den nächsten Adverts neu. Die Einstellungen selbst sind gespeichert.

<a id="de-cli"></a>

## CLI

| Befehl | |
|---|---|
| `get pces.bridge` | der Schalter, die Grenzen, die Zähler und die Zahl der markierten Hops |
| `set pces.bridge on\|off` | Bridge Guard ein oder aus. Standard **off** |
| `set pces.bridge.reach <km>` | der eine erlaubte lange Link (Standard 400) |
| `set pces.bridge.link <km>` | jeder weitere Link (Standard 150) |
| `pces.bridge.list` | die markierten Hops, der neueste zuerst |
| `pces.bridge.clear` | alle markierten Hops und die Zähler vergessen |

</details>

<a id="translation-ja"></a>

<details>
<summary><b>日本語（機械翻訳）</b></summary>

<a id="ja-stopping-bridged-floods-on-a-repeater-bridge-guard"></a>

# リピーターでブリッジされた flood を止める（Bridge Guard）

<a id="ja-overview"></a>

## 概要

インターネットブリッジは、ある場所でパケットを受信し、別の場所で送信します。遠く離れたメッシュを
あなたの地域の電波に流すと、それを最初に受信したリピーターがそのパケットをあなたのメッシュに flood し、
その後のリピーターもすべて同じことをします。2026-12-26、あるブリッジがこうしてフロリダのメッシュを
ニューハンプシャー州の沿岸部に持ち込みました。1 日に数百の flood が流れ、近くのリピーターが応答しなくなりました。

bridge guard を有効にすると、リピーターはそのトラフィックを中継しなくなります。2 つのルールを使います。

1. **遠方の advert。** flood の advert には、送信元の位置と通過したホップ数が含まれます。その
   ホップ数で無線が届く距離よりも遠くから来たものは中継しません。
2. **遠方の advert を運ぶホップ。** そうした advert が通ってきたホップを学習します。あるホップを 2 つの
   異なるノードからの遠方の advert が通り、ローカルの advert が 1 つも通っていない場合、そのホップを通る
   flood は 1 日のあいだ中継しません。チャット、メッセージ、リクエストなど、すべてです。

電波には何も送信せず、ダイレクトパケットには一切触れません。**デフォルトでは無効**です。

制限値の根拠となるデータを含む完全な仕様: [`bridge-guard_protocol_spec.md`](bridge-guard_protocol_spec.md)。

<a id="ja-1-before-you-turn-it-on"></a>

## 1. 有効にする前に

**リピーターには自身の位置が必要です。** 位置がないと guard は距離を測れず、何もしません。
`get lat` と `get lon` で確認し、`set lat <degrees>` と `set lon <degrees>` で設定します。
正確である必要はありません。制限は数百キロメートル単位です。

**ルール 2 には 2 バイト（またはそれ以上）のホップを持つパスが必要です。** 1 バイトのホップは数百のノードで
共有されるため、guard はそれを学習しません。ノードが 1 バイトのパスハッシュを使うメッシュでは、ルール 1 だけが
機能します。それでもブリッジの advert は止まるので、あなたのノードが遠方の連絡先を覚えてメッセージを送り始める
ことはありません。

**コスト:** 約 3.8 KB の RAM と、flood ごとのわずかな処理。何も送信しません。

<a id="ja-2-turn-it-on"></a>

## 2. 有効にする

```
set pces.bridge on
OK
```

設定は保存され、再起動後も残ります。`set pces.bridge off` で再び無効にします。

<a id="ja-3-check-it-is-working"></a>

## 3. 動作を確認する

```
get pces.bridge
> on reach=400 link=150 far_adverts=10 dropped=759 marked=6
```

（数値は例です。）

| 項目 | 意味 |
|---|---|
| `on` / `off` | スイッチ |
| `reach`、`link` | 距離の制限（km、セクション 4） |
| `far_adverts` | パスに対して遠すぎる場所から来たため中継しなかった advert（ルール 1） |
| `dropped` | パスにマークされたホップがあったため中継しなかった flood（ルール 2） |
| `marked` | 現在マークされているホップ |

カウントは再起動または `pces.bridge.clear` 以降のものです。末尾に注記がある場合、guard は完全には動作していません。

- `(no position set: inactive)`: リピーターの位置を設定してください（セクション 1）。
- `(local table full: not marking)`: リピーターが 1 日に覚えられる以上のローカルホップを受信したため、新しい
  ホップをマークしません（ローカルのものを誤ってマークするおそれがあるため）。すでに付いたマークは残ります。

ブリッジのない静かなメッシュでは、すべてのカウントが 0 のままです。これは正常です。

**マークされたホップ:**

```
pces.bridge.list
> FBC9 o=2 d=412 3h
6B03 o=2 d=198 3h
```

（例です。）各行は 1 つのホップ（中継ノードの鍵の最初の 2 バイト）で、新しい順に並びます。`o` はそこを通って
見えた遠方の送信元の数、`d` はそこを通ったため破棄した flood の数、最後はそこを通った最後の遠方 advert からの
時間です。何もない場合は `> none marked` です。

マークは、そのホップを通った最後の遠方 advert から 24 時間続きます。そこを通るローカルの advert があれば、
すぐに解除されます。

<a id="ja-4-choosing-reach-and-link"></a>

## 4. reach と link の選び方

advert の送信元が `reach` + (リンク数 − 1) × `link` km より遠いとき、その advert は**遠方**です。リンク数は
ホップ数 + 1 です。デフォルトは `reach` 400 km、`link` 150 km で、最大 400 km の長いリンクを 1 つ、その後の
リンクごとに 150 km を許します。

これらのデフォルトは、Manchester NH 付近で受信した 4 日分の advert で確認しました。ローカルの advert で遠方と
判定されたものはなく、ブリッジされたものはすべて遠方と判定されました。そこでの実際の単一リンクは約 175 km まで
です。ローカルの advert はリンクあたり平均 11 km です。

メッシュにそれより長いリンクがある場合（山頂や空中のノードなど）にのみ変更してください。

```
set pces.bridge.reach 500
set pces.bridge.link 200
```

それぞれ 1 から 5000 km を受け付け、保存されます。制限を高くすると止められるブリッジは減ります。数百
キロメートル離れたところからのブリッジは長い無線パスのように見え、この方法では区別できません。

<a id="ja-5-troubleshooting"></a>

## 5. トラブルシューティング

**ローカルノードの advert が届かない。** その advert が間違った位置を示しているのかもしれません（入力ミスや、
別の場所からコピーした位置など）。その場合 guard はそれを遠方と見なし、このリピーターより先へはその advert を
中継しません。そのノードのほかのトラフィックは通ります。ルール 2 には 2 つの異なる遠方の送信元が必要で、
ローカルノードの近隣はローカルの advert も中継するからです。ノードの位置を修正してください。

**ローカルだとわかっているホップが `pces.bridge.list` に出ている。** そこを通るローカルの advert があれば
マークは解除されるので、本来起きないはずです。`pces.bridge.clear` ですべてのマークを一度に消せます。
`pces.bridge.list` の行、時刻、そのノードが何かを添えて報告してください。

**ブリッジされた flood がまだ通る。** 学習はブリッジの advert を待ちます。advert は数時間ごとにしか来ません。
フロリダの例では、最初のマークは最初のブリッジされた flood の 7 時間後でした。advert を通さないブリッジや、
パスを書き換えるブリッジは検出されません。

**カウントがリセットされる。** マークとカウントは RAM に保持されるため、再起動で消え、guard は次の advert から
学習し直します。設定そのものは保存されています。

<a id="ja-cli"></a>

## CLI

| コマンド | |
|---|---|
| `get pces.bridge` | スイッチ、制限、カウント、マークされたホップの数 |
| `set pces.bridge on\|off` | bridge guard の有効・無効。デフォルトは **off** |
| `set pces.bridge.reach <km>` | 許される 1 つの長いリンク（デフォルト 400） |
| `set pces.bridge.link <km>` | それ以降の各リンク（デフォルト 150） |
| `pces.bridge.list` | マークされたホップ（新しい順） |
| `pces.bridge.clear` | マークされたホップとカウントをすべて消す |

</details>

<a id="translation-zh"></a>

<details>
<summary><b>简体中文（机器翻译）</b></summary>

<a id="zh-stopping-bridged-floods-on-a-repeater-bridge-guard"></a>

# 在中继器上阻止桥接进来的 flood（Bridge Guard）

<a id="zh-overview"></a>

## 概述

互联网桥接在一个地方接收数据包，再在另一个地方发送出去。当它把远方的网状网络播放到你所在的空中时，
第一个听到这些数据包的中继器会把它们 flood 到你的网络中，之后的每个中继器也会这样做。2026-12-26，
一个桥接就这样把佛罗里达州的网状网络带到了新罕布什尔州沿海：每天数百个 flood，附近的中继器不再响应。

开启 bridge guard 后，中继器不再转发这些流量。它使用两条规则：

1. **远方的 advert。** flood advert 带有其来源的位置和经过的跳数。若它来自比无线电在这么多跳内
   所能到达的更远的地方，就不转发。
2. **承载远方 advert 的跳。** 学习这些 advert 经过的跳。一旦来自两个不同节点的远方 advert 经过了某一跳，
   且没有本地 advert 经过它，那么经过该跳的 flood 在一天内都不转发：聊天、消息、请求，任何内容。

它不会在空中发送任何东西，也从不影响直接数据包。它**默认关闭**。

完整规范，包括限值背后的数据：[`bridge-guard_protocol_spec.md`](bridge-guard_protocol_spec.md)。

<a id="zh-1-before-you-turn-it-on"></a>

## 1. 开启之前

**中继器需要自己的位置。** 没有位置，guard 无法测量距离，也就什么都不做。
用 `get lat` 和 `get lon` 查看；用 `set lat <degrees>` 和 `set lon <degrees>` 设置。
不必精确：限值以数百公里计。

**规则 2 需要带 2 字节（或更宽）跳的路径。** 一个 1 字节的跳由数百个节点共用，所以 guard 从不学习它。
在节点使用 1 字节路径哈希的网络上，只有规则 1 起作用。它仍能阻止桥接的 advert，这样你的节点就不会学到
远方的联系人并开始给它们发消息。

**代价：** 约 3.8 KB 内存，以及每个 flood 少量的处理。不发送任何东西。

<a id="zh-2-turn-it-on"></a>

## 2. 开启

```
set pces.bridge on
OK
```

该设置会被保存，重启后依然有效。`set pces.bridge off` 可再次关闭。

<a id="zh-3-check-it-is-working"></a>

## 3. 检查是否在工作

```
get pces.bridge
> on reach=400 link=150 far_adverts=10 dropped=759 marked=6
```

（示例数字。）

| 字段 | 含义 |
|---|---|
| `on` / `off` | 开关 |
| `reach`、`link` | 距离限值，单位 km（第 4 节） |
| `far_adverts` | 因来源相对其路径过远而未转发的 advert（规则 1） |
| `dropped` | 因路径中有被标记的跳而未转发的 flood（规则 2） |
| `marked` | 当前被标记的跳 |

计数从重启或 `pces.bridge.clear` 起算。末尾若有说明，表示 guard 没有完全工作：

- `(no position set: inactive)`：设置中继器的位置（第 1 节）。
- `(local table full: not marking)`：中继器一天内听到的本地跳超过了它能记住的数量，所以不再标记新的跳
  （否则可能误标记本地跳）。已有的标记保留。

在没有桥接的安静网络上，所有计数都保持为 0。这是正常的。

**被标记的跳：**

```
pces.bridge.list
> FBC9 o=2 d=412 3h
6B03 o=2 d=198 3h
```

（示例。）每行是一个跳（某个中继节点密钥的前 2 个字节），最新的在前：`o` 是经过它看到的远方来源数，
`d` 是经过它而丢弃的 flood 数，最后是距最后一个经过它的远方 advert 的小时数。没有时显示 `> none marked`。

标记在最后一个经过该跳的远方 advert 之后保持 24 小时。经过它的本地 advert 会立即取消标记。

<a id="zh-4-choosing-reach-and-link"></a>

## 4. 选择 reach 和 link

当 advert 的来源远于 `reach` + (链路数 − 1) × `link` km 时，它就是**远方**的，其中链路数为其跳数 + 1。
默认值为 `reach` 400 km、`link` 150 km：允许一条最长 400 km 的长链路，之后每增加一条链路允许 150 km。

这些默认值用在 Manchester NH 附近听到的四天 advert 检验过：没有本地 advert 被判为远方，而所有桥接的
advert 都被判为远方。那里真实的单条链路最远约 175 km。本地 advert 平均每条链路 11 km。

只有当你的网络有比这更长的链路时才修改它们，例如山顶或空中的节点：

```
set pces.bridge.reach 500
set pces.bridge.link 200
```

每个值接受 1 到 5000 km，并会被保存。限值越高，能阻止的桥接越少；来自几百公里外的桥接看起来就像一条
长无线路径，用这种方法无法区分。

<a id="zh-5-troubleshooting"></a>

## 5. 故障排除

**某个本地节点的 advert 传不出去。** 它的 advert 可能给出了错误的位置（输错，或从别处复制的位置）。
这时 guard 会把它当作远方节点，不在本中继器之外转发它的 advert。它的其他流量仍然能通过：规则 2 需要
两个不同的远方来源，而本地节点的邻居也会转发本地 advert。请修正该节点的位置。

**一个你确定是本地的跳出现在 `pces.bridge.list` 中。** 这本不应发生，因为任何经过它的本地 advert 都会
取消标记。`pces.bridge.clear` 会一次清除所有标记。请报告此情况，附上 `pces.bridge.list` 的那一行、时间，
以及那个节点是什么。

**桥接的 flood 仍然通过。** 学习要等待桥接的 advert，而 advert 每隔几个小时才来一次：在佛罗里达的例子中，
第一批标记出现在第一个桥接 flood 之后 7 小时。不传递 advert 或改写路径的桥接无法被识别。

**计数被重置。** 标记和计数保存在内存中：重启会清除它们，guard 会从之后的 advert 重新学习。设置本身是保存的。

<a id="zh-cli"></a>

## CLI

| 命令 | |
|---|---|
| `get pces.bridge` | 开关、限值、计数以及被标记的跳数 |
| `set pces.bridge on\|off` | 开启或关闭 bridge guard。默认 **off** |
| `set pces.bridge.reach <km>` | 允许的那一条长链路（默认 400） |
| `set pces.bridge.link <km>` | 之后的每条链路（默认 150） |
| `pces.bridge.list` | 被标记的跳，最新的在前 |
| `pces.bridge.clear` | 清除所有被标记的跳和计数 |

</details>
