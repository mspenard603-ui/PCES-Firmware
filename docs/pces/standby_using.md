# Keeping a Backup Repeater on Standby

🌐 [Español](#translation-es) · [Français](#translation-fr) · [Deutsch](#translation-de) · [日本語](#translation-ja) · [简体中文](#translation-zh) (machine translations, at the end of this page)

## Overview

A second repeater next to an important one is a good backup, but two repeaters relaying the same floods
from the same place send every flood twice: twice the airtime, and copies that collide with each other.

With standby on, the backup listens all the time and relays no floods while its **primary** is working.
It takes over by itself when the primary stops relaying, its signal fades, or (if you choose) its adverts
stop. It stands down again once the primary has worked for a while.

- The primary needs no change and can run any firmware. Only the standby is set up.
- The standby sends nothing to check on the primary. It decides from what it hears.
- Direct packets (routed through the standby by name) are always relayed.
- It is **off by default**.

The full specification, with the replays behind the defaults: [`standby_protocol_spec.md`](standby_protocol_spec.md).

## 1. Is a Repeater a Suitable Standby?

**The standby must hear the primary well and serve the same area.** The best place is the same site, or
close by. A repeater that covers ground the primary doesn't reach is coverage, not a standby: holding
back its floods leaves a hole that the standby can't see.

**It must hear the same senders as the primary.** The standby watches whether the primary relays the
floods it hears. If the standby hears the mesh only through the primary, a dead primary leaves it with
almost nothing to judge, and it takes hours to notice. Replayed on a station that hears 99 % of its
floods through one repeater, a 6-hour outage was caught after almost 3 hours. At a real standby site it
takes minutes.

**2-byte path hashes help.** The primary is recognised by its path hash. With 1-byte hashes another
repeater can share it and be taken for the primary.

**Turn link stats on** (`set pces.linkstats on`, the default) if you want the margin signal (section 4).

**What it costs:** under 1 KB of RAM. Nothing is transmitted.

## 2. Turn It On

On the standby, find the primary's key: `neighbors` lists the repeaters it hears directly, each with the
first 8 hex digits of its key. Then:

```
set pces.standby F7C3A1B2
OK - active until the primary is proven healthy; its key is pinned from its first advert heard directly
```

(Illustrative key.) The setting is saved and survives a reboot. `set pces.standby off` turns it off.

8 hex digits name the primary, but another key could start with the same 8. So the standby pins the
primary's full key from the first advert it hears directly from a repeater with that start, saves it,
and from then on counts adverts from that key only. `get pces.standby.key` shows the key it pinned;
check it against the primary's own key. If you'd rather not rely on the first advert, give all 64 hex
digits of the key: it is pinned at once. Setting the primary again forgets the pinned key.

The standby starts **active**, relaying as before. It stands down only after the primary has relayed
normally for 2 hours (`recover`). After every reboot it starts active again. If it is unsure, it relays:
a backup wrongly active only costs duplicate relays, while a backup wrongly quiet leaves a hole.

To hold back only unscoped floods (no region), and keep relaying scoped ones:

```
set pces.standby.floods unscoped
```

## 3. Check It Is Working

```
get pces.standby
> standby 184m (healthy) primary=F7C3A1B2 ratio=0.75/0.81 margin=+9.5dB advert=1.2h relayed=2036 missed=899 held=2011 changes=3
```

(Illustrative figures.)

| Field | Meaning |
|---|---|
| `standby` / `active` | standing by (relaying no floods) or relaying. `standby(taking over)`: a failure was seen, and it takes over within a minute if it lasts |
| `184m (healthy)` | minutes in this state, and why: `start`, `healthy`, `ratio`, `margin` or `advert` |
| `ratio=0.75/0.81` | the share of floods the primary was heard relaying lately / its usual share (the baseline) |
| `margin` | the primary's signal over the decode limit (section 4); `-` without link stats |
| `advert` | hours since the primary's last advert; `-` when none was heard |
| `relayed`, `missed` | floods the primary relayed or didn't, as heard here |
| `held` | floods this standby didn't relay while standing by |
| `changes` | changes of state |

The counts are kept since the restart or `clear stats`. `get pces.standby.cfg` shows the settings.

While standing by, its adverts carry a marker that Commsol and other PCES tools can show.

## 4. How It Decides

**Relay ratio (the main signal).** For each flood the standby hears, it waits up to `window` seconds
(default 4) for the primary's copy. No primary relays every flood, so the standby learns the primary's
usual share, its baseline. It takes over when the primary relays so few that even a primary relaying
at half its baseline (`ratio` 0.5) would do that badly less than once in 10,000 tries. A quiet night,
with nothing to relay, is not a failure.

Replayed on a week of real traffic, a co-sited standby caught a dead primary in 5 to 27 minutes, and
never took over with nothing wrong.

**Link margin.** With link stats on, the primary's signal is its average SNR less its spread, over the
decode limit of your spreading factor. When it stays under `margin` dB (default 0) for 15 minutes, the
standby takes over. This catches a fading antenna or cable before the primary goes silent.

**Advert silence (off by default).** `set pces.standby.advert 6` makes the standby take over when no new
advert from the primary has come for 6 hours. Set it above the primary's advert interval. Adverts are
signed, so this is the hardest signal to fake, with three limits on what counts:

- only adverts from the pinned key (above);
- only adverts heard directly: a relayed copy could come from anywhere, through a bridge to another mesh
  included;
- only adverts newer than the last one counted. After a reboot the standby has no last one, so the first
  must be recent by its own clock (no older than `advert` hours, or 24 h with `advert` off), unless its
  clock isn't set. A replayed old advert doesn't count. A primary whose clock is far behind isn't
  counted either; the standby then stays active (it fails open).

Taking over waits a random 0 to 60 seconds, so two standbys of one primary don't switch at the same moment.

## 5. Tuning

Change these only if the defaults don't suit the site:

```
set pces.standby.ratio 0.7
set pces.standby.recover 60
```

- `ratio` (0.1 to 0.9): higher catches a partly failed primary sooner (one relaying a third of its
  usual share: 10 to 40 minutes at 0.7, against 30 minutes to 3 hours at 0.5). It needs a steady
  baseline: safe from a baseline of 0.5 up, not at 0.3, where it took over by mistake.
- `recover` (10 to 1440 minutes): how long the primary must work before the standby stands down.
- `window` (1 to 15 s), `floods_n` (10 to 100): how long a flood waits for the primary's copy, and the
  fewest floods the ratio is judged over.

## 6. Troubleshooting

**It never stands down.** The primary must relay some floods the standby hears, for 2 hours. Check
`ratio` in `get pces.standby`: `-/-` means it has heard no floods yet; a baseline of `0.00` means it never
heard the primary relay. Check the key, and that the standby hears the primary (`neighbors`). With
`advert` set, it also waits for an advert from the primary.

**It takes over while the primary is fine.** See the reason in `get pces.standby`. `margin`: the link
is weaker than `margin` allows; lower it, or check the antennas. `ratio`: the standby may hear many
senders the primary doesn't, so the baseline is low and unsteady; move the standby closer, or keep
`ratio` at 0.5.

**It is slow to take over.** It needs floods to judge. On a quiet mesh, or a site that hears the mesh
through the primary, set `advert` as well.

## CLI

A guest login (no admin password) may run the three `get pces.standby…` commands and gets the same replies; the `set` commands need admin.

| Command | |
|---|---|
| `get pces.standby` | the state, why, the ratio, margin, advert age and the counts |
| `get pces.standby.cfg` | the settings |
| `get pces.standby.key` | the primary's full key once pinned, or its 8 hex digits and "not pinned yet" |
| `set pces.standby <key>\|off` | the primary (8 hex digits or more of its key; all 64 pin it at once), or off. Default **off** |
| `set pces.standby.floods all\|unscoped` | what it holds back while standing by (default all) |
| `set pces.standby.ratio <0.1-0.9>` | the share of its baseline a failed primary is taken to relay at (default 0.5) |
| `set pces.standby.margin <dB>` | the link margin under which the primary is failing (default 0) |
| `set pces.standby.advert <hours>` | advert silence after which the primary is failing (default 0, off) |
| `set pces.standby.recover <minutes>` | healthy time before standing down (default 120) |
| `set pces.standby.window <s>` | how long a flood waits for the primary's copy (default 4) |
| `set pces.standby.floods_n <n>` | the fewest floods the ratio is judged over (default 20) |

<!-- translations -->
<!-- Machine translations of the English above, last run at c809f3c1 by tools/release/translate_docs.py. Edit the English, not these. -->

---

<a id="translations"></a>

## Translations

<a id="translation-es"></a>

<details>
<summary><b>Español (traducción automática)</b></summary>

<a id="es-keeping-a-backup-repeater-on-standby"></a>

# Mantener un repetidor de respaldo en espera

<a id="es-overview"></a>

## Descripción general

Un segundo repetidor junto a uno importante es un buen respaldo, pero dos repetidores que retransmiten los
mismos floods desde el mismo lugar envían cada flood dos veces: el doble de tiempo de aire, y copias que
chocan entre sí.

Con el modo de espera activado, el respaldo escucha todo el tiempo y no retransmite ningún flood mientras su
**primario** funciona. Toma el relevo por sí solo cuando el primario deja de retransmitir, su señal se
debilita o (si lo eliges) dejan de llegar sus adverts. Vuelve a la espera cuando el primario lleva un rato
funcionando.

- El primario no necesita ningún cambio y puede usar cualquier firmware. Solo se configura el repetidor en espera.
- El repetidor en espera no envía nada para comprobar el primario. Decide a partir de lo que oye.
- Los paquetes directos (enrutados por su nombre a través del repetidor en espera) siempre se retransmiten.
- Está **desactivado por defecto**.

La especificación completa, con las reproducciones que respaldan los valores por defecto: [`standby_protocol_spec.md`](standby_protocol_spec.md).

<a id="es-1-is-this-a-standby-site"></a>

## 1. ¿Es este un buen sitio para un repetidor en espera?

**El repetidor en espera debe oír bien al primario y cubrir la misma zona.** El mejor lugar es el mismo
sitio, o muy cerca. Un repetidor que cubre terreno al que el primario no llega es cobertura, no un
respaldo: retener sus floods deja un hueco que el repetidor en espera no puede ver.

**Debe oír a los mismos emisores que el primario.** El repetidor en espera observa si el primario
retransmite los floods que él oye. Si solo oye la red a través del primario, un primario caído lo deja casi
sin nada que juzgar, y tarda horas en darse cuenta. Reproducido en una estación que oye el 99 % de sus floods
a través de un solo repetidor, un corte de 6 horas se detectó tras casi 3 horas. En un sitio de respaldo
real tarda minutos.

**Los hashes de ruta de 2 bytes ayudan.** El primario se reconoce por su hash de ruta. Con hashes de 1 byte,
otro repetidor puede compartirlo y confundirse con el primario.

**Activa las estadísticas de enlace** (`set pces.linkstats on`, el valor por defecto) si quieres la señal de margen (sección 4).

**Lo que cuesta:** menos de 1 KB de RAM. No se transmite nada.

<a id="es-2-turn-it-on"></a>

## 2. Actívalo

En el repetidor en espera, busca la clave del primario: `neighbors` lista los repetidores que oye
directamente, cada uno con los primeros 8 dígitos hexadecimales de su clave. Después:

```
set pces.standby F7C3A1B2
OK - active until the primary is proven healthy
```

(Clave de ejemplo.) El ajuste se guarda y se mantiene tras un reinicio. `set pces.standby off` lo desactiva.

El repetidor en espera empieza **activo**, retransmitiendo como antes. Solo pasa a la espera después de que el
primario haya retransmitido con normalidad durante 2 horas (`recover`). Tras cada reinicio vuelve a empezar
activo. Si tiene dudas, retransmite: un respaldo activo por error solo cuesta retransmisiones duplicadas,
mientras que un respaldo callado por error deja un hueco.

Para retener solo los floods sin ámbito (sin región) y seguir retransmitiendo los que tienen ámbito:

```
set pces.standby.floods unscoped
```

<a id="es-3-check-it-is-working"></a>

## 3. Comprueba que funciona

```
get pces.standby
> standby 184m (healthy) primary=F7C3A1B2 ratio=0.75/0.81 margin=+9.5dB advert=1.2h relayed=2036 missed=899 held=2011 changes=3
```

(Cifras de ejemplo.)

| Campo | Significado |
|---|---|
| `standby` / `active` | en espera (sin retransmitir floods) o retransmitiendo. `standby(taking over)`: se ha visto un fallo, y toma el relevo en menos de un minuto si persiste |
| `184m (healthy)` | minutos en este estado, y por qué: `start`, `healthy`, `ratio`, `margin` o `advert` |
| `ratio=0.75/0.81` | la proporción de floods que se ha oído retransmitir al primario últimamente / su proporción habitual (la línea base) |
| `margin` | la señal del primario por encima del límite de decodificación (sección 4); `-` sin estadísticas de enlace |
| `advert` | horas desde el último advert del primario; `-` si no se ha oído ninguno |
| `relayed`, `missed` | floods que el primario retransmitió o no, según se oye aquí |
| `held` | floods que este repetidor no retransmitió mientras estaba en espera |
| `changes` | cambios de estado |

Los contadores se cuentan desde el reinicio o desde `clear stats`. `get pces.standby.cfg` muestra los ajustes.

Mientras está en espera, sus adverts llevan una marca que Commsol y otras herramientas PCES pueden mostrar.

<a id="es-4-how-it-decides"></a>

## 4. Cómo decide

**Proporción de retransmisión (la señal principal).** Por cada flood que oye, el repetidor en espera espera
hasta `window` segundos (4 por defecto) la copia del primario. Ningún primario retransmite todos los floods,
así que el repetidor en espera aprende la proporción habitual del primario, su línea base. Toma el relevo
cuando el primario retransmite tan pocos que incluso un primario que retransmitiera a la mitad de su línea
base (`ratio` 0.5) lo haría tan mal menos de una vez en 10 000 intentos. Una noche tranquila, sin nada que
retransmitir, no es un fallo.

Reproducido sobre una semana de tráfico real, un repetidor en espera en el mismo sitio detectó un primario
caído en 5 a 27 minutos, y nunca tomó el relevo sin que hubiera un fallo.

**Margen del enlace.** Con las estadísticas de enlace activadas, la señal del primario es su SNR media menos
su dispersión, por encima del límite de decodificación de tu factor de dispersión. Cuando se queda por debajo
de `margin` dB (0 por defecto) durante 15 minutos, el repetidor en espera toma el relevo. Así se detecta una
antena o un cable que se degrada antes de que el primario se calle.

**Silencio de adverts (desactivado por defecto).** `set pces.standby.advert 6` hace que el repetidor en espera
tome el relevo cuando no ha llegado ningún advert nuevo del primario en 6 horas. Los adverts van firmados,
así que es la única señal que nadie puede falsificar. Ponlo por encima del intervalo de adverts del primario.

La toma de relevo espera entre 0 y 60 segundos al azar, para que dos repetidores en espera de un mismo
primario no cambien en el mismo instante.

<a id="es-5-tuning"></a>

## 5. Ajuste

Cámbialos solo si los valores por defecto no se adaptan al sitio:

```
set pces.standby.ratio 0.7
set pces.standby.recover 60
```

- `ratio` (0.1 a 0.9): un valor más alto detecta antes un primario que falla en parte (uno que retransmite un
  tercio de su proporción habitual: de 10 a 40 minutos con 0.7, frente a de 30 minutos a 3 horas con 0.5).
  Necesita una línea base estable: es seguro a partir de una línea base de 0.5, no con 0.3, donde tomó el
  relevo por error.
- `recover` (10 a 1440 minutos): cuánto tiempo debe funcionar el primario antes de que el repetidor vuelva a la espera.
- `window` (1 a 15 s), `floods_n` (10 a 100): cuánto espera un flood la copia del primario, y el mínimo de
  floods sobre el que se juzga la proporción.

<a id="es-6-troubleshooting"></a>

## 6. Solución de problemas

**Nunca pasa a la espera.** El primario debe retransmitir algunos floods que oye el repetidor en espera,
durante 2 horas. Mira `ratio` en `get pces.standby`: `-/-` significa que aún no ha oído ningún flood; una
línea base de `0.00` significa que nunca oyó retransmitir al primario. Comprueba la clave, y que el
repetidor en espera oye al primario (`neighbors`). Con `advert` configurado, también espera un advert del primario.

**Toma el relevo aunque el primario está bien.** Mira el motivo en `get pces.standby`. `margin`: el enlace es
más débil de lo que permite `margin`; bájalo, o revisa las antenas. `ratio`: puede que el repetidor en espera
oiga muchos emisores que el primario no oye, de modo que la línea base es baja e inestable; acerca el
repetidor en espera, o deja `ratio` en 0.5.

**Tarda en tomar el relevo.** Necesita floods para juzgar. En una red tranquila, o en un sitio que oye la red
a través del primario, configura también `advert`.

<a id="es-cli"></a>

## CLI

| Comando | |
|---|---|
| `get pces.standby` | el estado, el motivo, la proporción, el margen, la antigüedad del advert y los contadores |
| `get pces.standby.cfg` | los ajustes |
| `set pces.standby <key>\|off` | el primario (8 o más dígitos hexadecimales de su clave), o desactivado. Por defecto **desactivado** |
| `set pces.standby.floods all\|unscoped` | lo que retiene mientras está en espera (por defecto all) |
| `set pces.standby.ratio <0.1-0.9>` | la proporción de su línea base a la que se considera que retransmite un primario que falla (por defecto 0.5) |
| `set pces.standby.margin <dB>` | el margen del enlace por debajo del cual el primario falla (por defecto 0) |
| `set pces.standby.advert <hours>` | silencio de adverts tras el cual el primario falla (por defecto 0, desactivado) |
| `set pces.standby.recover <minutes>` | tiempo con el primario sano antes de volver a la espera (por defecto 120) |
| `set pces.standby.window <s>` | cuánto espera un flood la copia del primario (por defecto 4) |
| `set pces.standby.floods_n <n>` | el mínimo de floods sobre el que se juzga la proporción (por defecto 20) |

</details>

<a id="translation-fr"></a>

<details>
<summary><b>Français (traduction automatique)</b></summary>

<a id="fr-keeping-a-backup-repeater-on-standby"></a>

# Garder un répéteur de secours en veille

<a id="fr-overview"></a>

## Vue d'ensemble

Un deuxième répéteur à côté d'un répéteur important est un bon secours, mais deux répéteurs qui relaient
les mêmes floods depuis le même endroit envoient chaque flood deux fois : deux fois le temps d'antenne, et
des copies qui se percutent.

Avec la veille activée, le secours écoute en permanence et ne relaie aucun flood tant que son **primaire**
fonctionne. Il prend le relais de lui-même quand le primaire cesse de relayer, que son signal faiblit ou
(si vous le choisissez) que ses adverts s'arrêtent. Il se remet en veille une fois que le primaire
fonctionne depuis un moment.

- Le primaire ne demande aucune modification et peut utiliser n'importe quel firmware. Seul le répéteur de veille est configuré.
- Le répéteur de veille n'envoie rien pour vérifier le primaire. Il décide d'après ce qu'il entend.
- Les paquets directs (routés nommément par le répéteur de veille) sont toujours relayés.
- Il est **désactivé par défaut**.

La spécification complète, avec les rejeux qui justifient les valeurs par défaut : [`standby_protocol_spec.md`](standby_protocol_spec.md).

<a id="fr-1-is-this-a-standby-site"></a>

## 1. Est-ce un bon site pour un répéteur de veille ?

**Le répéteur de veille doit bien entendre le primaire et desservir la même zone.** Le meilleur endroit est
le même site, ou tout près. Un répéteur qui couvre un terrain que le primaire n'atteint pas est de la
couverture, pas un secours : retenir ses floods laisse un trou que le répéteur de veille ne peut pas voir.

**Il doit entendre les mêmes émetteurs que le primaire.** Le répéteur de veille observe si le primaire
relaie les floods qu'il entend. S'il n'entend le réseau qu'à travers le primaire, un primaire en panne ne lui
laisse presque rien à juger, et il lui faut des heures pour s'en apercevoir. Rejouée sur une station qui
entend 99 % de ses floods à travers un seul répéteur, une panne de 6 heures a été détectée après presque
3 heures. Sur un vrai site de secours, il faut quelques minutes.

**Les hashes de chemin de 2 octets aident.** Le primaire est reconnu à son hash de chemin. Avec des hashes de
1 octet, un autre répéteur peut le partager et être pris pour le primaire.

**Activez les statistiques de lien** (`set pces.linkstats on`, la valeur par défaut) si vous voulez le signal de marge (section 4).

**Ce que ça coûte :** moins de 1 Ko de RAM. Rien n'est émis.

<a id="fr-2-turn-it-on"></a>

## 2. Activez-le

Sur le répéteur de veille, trouvez la clé du primaire : `neighbors` liste les répéteurs qu'il entend
directement, chacun avec les 8 premiers chiffres hexadécimaux de sa clé. Puis :

```
set pces.standby F7C3A1B2
OK - active until the primary is proven healthy
```

(Clé d'exemple.) Le réglage est enregistré et survit à un redémarrage. `set pces.standby off` le désactive.

Le répéteur de veille démarre **actif**, et relaie comme avant. Il ne se met en veille qu'après que le primaire
a relayé normalement pendant 2 heures (`recover`). Après chaque redémarrage, il redémarre actif. En cas de
doute, il relaie : un secours actif à tort ne coûte que des relais en double, alors qu'un secours muet à tort
laisse un trou.

Pour ne retenir que les floods sans portée (sans région) et continuer à relayer ceux qui en ont une :

```
set pces.standby.floods unscoped
```

<a id="fr-3-check-it-is-working"></a>

## 3. Vérifiez qu'il fonctionne

```
get pces.standby
> standby 184m (healthy) primary=F7C3A1B2 ratio=0.75/0.81 margin=+9.5dB advert=1.2h relayed=2036 missed=899 held=2011 changes=3
```

(Chiffres d'exemple.)

| Champ | Signification |
|---|---|
| `standby` / `active` | en veille (ne relaie aucun flood) ou en train de relayer. `standby(taking over)` : une panne a été vue, et il prend le relais en moins d'une minute si elle dure |
| `184m (healthy)` | minutes dans cet état, et pourquoi : `start`, `healthy`, `ratio`, `margin` ou `advert` |
| `ratio=0.75/0.81` | la part des floods que le primaire a été entendu relayer récemment / sa part habituelle (la référence) |
| `margin` | le signal du primaire au-dessus de la limite de décodage (section 4) ; `-` sans statistiques de lien |
| `advert` | heures depuis le dernier advert du primaire ; `-` si aucun n'a été entendu |
| `relayed`, `missed` | floods que le primaire a relayés ou non, tels qu'entendus ici |
| `held` | floods que ce répéteur n'a pas relayés pendant sa veille |
| `changes` | changements d'état |

Les compteurs courent depuis le redémarrage ou `clear stats`. `get pces.standby.cfg` affiche les réglages.

Pendant la veille, ses adverts portent une marque que Commsol et d'autres outils PCES peuvent afficher.

<a id="fr-4-how-it-decides"></a>

## 4. Comment il décide

**Taux de relais (le signal principal).** Pour chaque flood qu'il entend, le répéteur de veille attend jusqu'à
`window` secondes (4 par défaut) la copie du primaire. Aucun primaire ne relaie tous les floods, donc le
répéteur de veille apprend la part habituelle du primaire, sa référence. Il prend le relais quand le primaire
en relaie si peu que même un primaire relayant à la moitié de sa référence (`ratio` 0.5) ferait aussi mal
moins d'une fois sur 10 000. Une nuit calme, sans rien à relayer, n'est pas une panne.

Rejoué sur une semaine de trafic réel, un répéteur de veille installé sur le même site a détecté un primaire
en panne en 5 à 27 minutes, et n'a jamais pris le relais sans raison.

**Marge du lien.** Avec les statistiques de lien activées, le signal du primaire est son SNR moyen moins sa
dispersion, au-dessus de la limite de décodage de votre facteur d'étalement. Quand il reste sous `margin` dB
(0 par défaut) pendant 15 minutes, le répéteur de veille prend le relais. Cela détecte une antenne ou un
câble qui se dégrade avant que le primaire ne se taise.

**Silence des adverts (désactivé par défaut).** `set pces.standby.advert 6` fait prendre le relais au
répéteur de veille quand aucun nouvel advert du primaire n'est arrivé depuis 6 heures. Les adverts sont
signés : c'est le seul signal que personne ne peut falsifier. Réglez-le au-dessus de l'intervalle d'adverts
du primaire.

La prise de relais attend de 0 à 60 secondes au hasard, pour que deux répéteurs de veille d'un même primaire
ne basculent pas au même instant.

<a id="fr-5-tuning"></a>

## 5. Réglages

Ne les changez que si les valeurs par défaut ne conviennent pas au site :

```
set pces.standby.ratio 0.7
set pces.standby.recover 60
```

- `ratio` (0.1 à 0.9) : plus haut, il détecte plus tôt un primaire en panne partielle (qui relaie un tiers de
  sa part habituelle : 10 à 40 minutes à 0.7, contre 30 minutes à 3 heures à 0.5). Il faut une référence
  stable : sûr à partir d'une référence de 0.5, pas à 0.3, où il a pris le relais par erreur.
- `recover` (10 à 1440 minutes) : combien de temps le primaire doit fonctionner avant que le répéteur se remette en veille.
- `window` (1 à 15 s), `floods_n` (10 à 100) : combien de temps un flood attend la copie du primaire, et le
  nombre minimal de floods sur lequel le taux est jugé.

<a id="fr-6-troubleshooting"></a>

## 6. Dépannage

**Il ne se met jamais en veille.** Le primaire doit relayer des floods que le répéteur de veille entend,
pendant 2 heures. Regardez `ratio` dans `get pces.standby` : `-/-` signifie qu'il n'a encore entendu aucun
flood ; une référence de `0.00` signifie qu'il n'a jamais entendu le primaire relayer. Vérifiez la clé, et que
le répéteur de veille entend le primaire (`neighbors`). Avec `advert` réglé, il attend aussi un advert du primaire.

**Il prend le relais alors que le primaire va bien.** Regardez la raison dans `get pces.standby`. `margin` :
le lien est plus faible que ce que `margin` permet ; baissez-le, ou vérifiez les antennes. `ratio` : le
répéteur de veille entend peut-être beaucoup d'émetteurs que le primaire n'entend pas, si bien que la
référence est basse et instable ; rapprochez le répéteur de veille, ou gardez `ratio` à 0.5.

**Il tarde à prendre le relais.** Il lui faut des floods pour juger. Sur un réseau calme, ou sur un site qui
entend le réseau à travers le primaire, réglez aussi `advert`.

<a id="fr-cli"></a>

## CLI

| Commande | |
|---|---|
| `get pces.standby` | l'état, la raison, le taux, la marge, l'âge de l'advert et les compteurs |
| `get pces.standby.cfg` | les réglages |
| `set pces.standby <key>\|off` | le primaire (8 chiffres hexadécimaux ou plus de sa clé), ou désactivé. Par défaut **désactivé** |
| `set pces.standby.floods all\|unscoped` | ce qu'il retient pendant la veille (par défaut all) |
| `set pces.standby.ratio <0.1-0.9>` | la part de sa référence à laquelle un primaire en panne est censé relayer (par défaut 0.5) |
| `set pces.standby.margin <dB>` | la marge du lien sous laquelle le primaire est en panne (par défaut 0) |
| `set pces.standby.advert <hours>` | silence des adverts après lequel le primaire est en panne (par défaut 0, désactivé) |
| `set pces.standby.recover <minutes>` | temps de bon fonctionnement avant de se remettre en veille (par défaut 120) |
| `set pces.standby.window <s>` | combien de temps un flood attend la copie du primaire (par défaut 4) |
| `set pces.standby.floods_n <n>` | le nombre minimal de floods sur lequel le taux est jugé (par défaut 20) |

</details>

<a id="translation-de"></a>

<details>
<summary><b>Deutsch (maschinelle Übersetzung)</b></summary>

<a id="de-keeping-a-backup-repeater-on-standby"></a>

# Einen Backup-Repeater in Bereitschaft halten

<a id="de-overview"></a>

## Überblick

Ein zweiter Repeater neben einem wichtigen ist ein gutes Backup, aber zwei Repeater, die dieselben Floods
vom selben Ort aus weiterleiten, senden jeden Flood zweimal: doppelte Sendezeit und Kopien, die
miteinander kollidieren.

Mit eingeschalteter Bereitschaft hört das Backup ständig mit und leitet keine Floods weiter, solange sein
**Primär-Repeater** arbeitet. Es übernimmt von selbst, wenn der Primär-Repeater nicht mehr weiterleitet,
sein Signal schwächer wird oder (wenn Sie es wählen) seine Adverts ausbleiben. Es geht wieder in
Bereitschaft, sobald der Primär-Repeater eine Weile gearbeitet hat.

- Der Primär-Repeater braucht keine Änderung und kann jede Firmware haben. Nur der Bereitschafts-Repeater wird eingerichtet.
- Der Bereitschafts-Repeater sendet nichts, um den Primär-Repeater zu prüfen. Er entscheidet nach dem, was er hört.
- Direkte Pakete (namentlich über den Bereitschafts-Repeater geroutet) werden immer weitergeleitet.
- Sie ist **standardmäßig aus**.

Die vollständige Spezifikation mit den Wiedergaben hinter den Standardwerten: [`standby_protocol_spec.md`](standby_protocol_spec.md).

<a id="de-1-is-this-a-standby-site"></a>

## 1. Ist das ein Standort für Bereitschaft?

**Der Bereitschafts-Repeater muss den Primär-Repeater gut hören und dasselbe Gebiet versorgen.** Am besten
steht er am selben Standort oder ganz in der Nähe. Ein Repeater, der Gelände abdeckt, das der
Primär-Repeater nicht erreicht, ist Abdeckung, kein Backup: Hält er seine Floods zurück, entsteht ein Loch,
das er nicht sehen kann.

**Er muss dieselben Sender hören wie der Primär-Repeater.** Der Bereitschafts-Repeater beobachtet, ob der
Primär-Repeater die Floods weiterleitet, die er selbst hört. Hört er das Netz nur über den Primär-Repeater,
bleibt ihm bei dessen Ausfall fast nichts zu beurteilen, und er braucht Stunden, um es zu merken. Wiedergegeben
an einer Station, die 99 % ihrer Floods über einen einzigen Repeater hört, wurde ein 6-stündiger Ausfall nach
fast 3 Stunden erkannt. An einem echten Backup-Standort dauert es Minuten.

**2-Byte-Pfad-Hashes helfen.** Der Primär-Repeater wird an seinem Pfad-Hash erkannt. Bei 1-Byte-Hashes kann
ein anderer Repeater denselben haben und für den Primär-Repeater gehalten werden.

**Schalten Sie die Link-Statistik ein** (`set pces.linkstats on`, die Voreinstellung), wenn Sie das Margen-Signal wollen (Abschnitt 4).

**Was es kostet:** unter 1 KB RAM. Es wird nichts gesendet.

<a id="de-2-turn-it-on"></a>

## 2. Einschalten

Suchen Sie auf dem Bereitschafts-Repeater den Schlüssel des Primär-Repeaters: `neighbors` listet die
Repeater, die er direkt hört, jeweils mit den ersten 8 Hex-Ziffern ihres Schlüssels. Dann:

```
set pces.standby F7C3A1B2
OK - active until the primary is proven healthy
```

(Beispielschlüssel.) Die Einstellung wird gespeichert und übersteht einen Neustart. `set pces.standby off` schaltet sie aus.

Der Bereitschafts-Repeater startet **aktiv** und leitet weiter wie bisher. Er geht erst in Bereitschaft,
wenn der Primär-Repeater 2 Stunden lang normal weitergeleitet hat (`recover`). Nach jedem Neustart beginnt er
wieder aktiv. Im Zweifel leitet er weiter: Ein irrtümlich aktives Backup kostet nur doppelte Weiterleitungen,
ein irrtümlich stummes hinterlässt ein Loch.

Um nur Floods ohne Bereich (ohne Region) zurückzuhalten und solche mit Bereich weiter zu senden:

```
set pces.standby.floods unscoped
```

<a id="de-3-check-it-is-working"></a>

## 3. Prüfen, ob es funktioniert

```
get pces.standby
> standby 184m (healthy) primary=F7C3A1B2 ratio=0.75/0.81 margin=+9.5dB advert=1.2h relayed=2036 missed=899 held=2011 changes=3
```

(Beispielwerte.)

| Feld | Bedeutung |
|---|---|
| `standby` / `active` | in Bereitschaft (leitet keine Floods weiter) oder leitet weiter. `standby(taking over)`: ein Ausfall wurde gesehen, und er übernimmt innerhalb einer Minute, wenn er anhält |
| `184m (healthy)` | Minuten in diesem Zustand und warum: `start`, `healthy`, `ratio`, `margin` oder `advert` |
| `ratio=0.75/0.81` | der Anteil der Floods, die der Primär-Repeater zuletzt hörbar weitergeleitet hat / sein üblicher Anteil (die Basislinie) |
| `margin` | das Signal des Primär-Repeaters über der Dekodiergrenze (Abschnitt 4); `-` ohne Link-Statistik |
| `advert` | Stunden seit dem letzten Advert des Primär-Repeaters; `-`, wenn keiner gehört wurde |
| `relayed`, `missed` | Floods, die der Primär-Repeater weitergeleitet hat oder nicht, wie hier gehört |
| `held` | Floods, die dieser Repeater in Bereitschaft nicht weitergeleitet hat |
| `changes` | Zustandswechsel |

Die Zähler laufen seit dem Neustart oder `clear stats`. `get pces.standby.cfg` zeigt die Einstellungen.

In Bereitschaft tragen seine Adverts eine Markierung, die Commsol und andere PCES-Werkzeuge anzeigen können.

<a id="de-4-how-it-decides"></a>

## 4. Wie er entscheidet

**Weiterleitungsquote (das Hauptsignal).** Für jeden Flood, den er hört, wartet der Bereitschafts-Repeater bis
zu `window` Sekunden (Standard 4) auf die Kopie des Primär-Repeaters. Kein Primär-Repeater leitet jeden Flood
weiter, also lernt der Bereitschafts-Repeater dessen üblichen Anteil, seine Basislinie. Er übernimmt, wenn
der Primär-Repeater so wenige weiterleitet, dass selbst einer, der mit der halben Basislinie weiterleitet
(`ratio` 0.5), so schlecht seltener als einmal in 10.000 Versuchen abschneiden würde. Eine ruhige Nacht ohne
etwas weiterzuleiten ist kein Ausfall.

Mit einer Woche echtem Verkehr wiedergegeben, erkannte ein Bereitschafts-Repeater am selben Standort einen
ausgefallenen Primär-Repeater in 5 bis 27 Minuten und übernahm nie ohne Grund.

**Link-Marge.** Mit eingeschalteter Link-Statistik ist das Signal des Primär-Repeaters sein mittleres SNR
abzüglich seiner Streuung, über der Dekodiergrenze Ihres Spreizfaktors. Bleibt es 15 Minuten lang unter
`margin` dB (Standard 0), übernimmt der Bereitschafts-Repeater. So wird eine nachlassende Antenne oder ein
Kabel erkannt, bevor der Primär-Repeater verstummt.

**Advert-Stille (standardmäßig aus).** `set pces.standby.advert 6` lässt den Bereitschafts-Repeater
übernehmen, wenn 6 Stunden lang kein neuer Advert vom Primär-Repeater gekommen ist. Adverts sind signiert;
das ist das einzige Signal, das niemand fälschen kann. Stellen Sie es über das Advert-Intervall des
Primär-Repeaters.

Die Übernahme wartet zufällig 0 bis 60 Sekunden, damit zwei Bereitschafts-Repeater desselben Primär-Repeaters
nicht im selben Moment umschalten.

<a id="de-5-tuning"></a>

## 5. Feineinstellung

Ändern Sie diese nur, wenn die Standardwerte nicht zum Standort passen:

```
set pces.standby.ratio 0.7
set pces.standby.recover 60
```

- `ratio` (0.1 bis 0.9): höher erkennt einen teilweise ausgefallenen Primär-Repeater früher (einen, der ein
  Drittel seines üblichen Anteils weiterleitet: 10 bis 40 Minuten bei 0.7, gegenüber 30 Minuten bis
  3 Stunden bei 0.5). Es braucht eine stabile Basislinie: sicher ab einer Basislinie von 0.5, nicht bei 0.3,
  wo er irrtümlich übernahm.
- `recover` (10 bis 1440 Minuten): wie lange der Primär-Repeater arbeiten muss, bevor der Bereitschafts-Repeater zurücktritt.
- `window` (1 bis 15 s), `floods_n` (10 bis 100): wie lange ein Flood auf die Kopie des Primär-Repeaters
  wartet, und die wenigsten Floods, über die die Quote beurteilt wird.

<a id="de-6-troubleshooting"></a>

## 6. Fehlerbehebung

**Er geht nie in Bereitschaft.** Der Primär-Repeater muss 2 Stunden lang einige Floods weiterleiten, die der
Bereitschafts-Repeater hört. Prüfen Sie `ratio` in `get pces.standby`: `-/-` bedeutet, dass er noch keine Floods
gehört hat; eine Basislinie von `0.00` bedeutet, dass er den Primär-Repeater nie weiterleiten hörte. Prüfen Sie
den Schlüssel und ob der Bereitschafts-Repeater den Primär-Repeater hört (`neighbors`). Mit gesetztem
`advert` wartet er auch auf einen Advert des Primär-Repeaters.

**Er übernimmt, obwohl der Primär-Repeater in Ordnung ist.** Sehen Sie den Grund in `get pces.standby` nach.
`margin`: der Link ist schwächer, als `margin` erlaubt; senken Sie es oder prüfen Sie die Antennen. `ratio`:
der Bereitschafts-Repeater hört vielleicht viele Sender, die der Primär-Repeater nicht hört, sodass die
Basislinie niedrig und unruhig ist; stellen Sie ihn näher auf, oder lassen Sie `ratio` bei 0.5.

**Er übernimmt nur langsam.** Er braucht Floods zum Urteilen. In einem ruhigen Netz oder an einem Standort,
der das Netz über den Primär-Repeater hört, setzen Sie zusätzlich `advert`.

<a id="de-cli"></a>

## CLI

| Befehl | |
|---|---|
| `get pces.standby` | der Zustand, der Grund, die Quote, die Marge, das Alter des Adverts und die Zähler |
| `get pces.standby.cfg` | die Einstellungen |
| `set pces.standby <key>\|off` | der Primär-Repeater (8 oder mehr Hex-Ziffern seines Schlüssels) oder aus. Standard **aus** |
| `set pces.standby.floods all\|unscoped` | was er in Bereitschaft zurückhält (Standard all) |
| `set pces.standby.ratio <0.1-0.9>` | der Anteil seiner Basislinie, mit dem ein ausgefallener Primär-Repeater angenommen wird (Standard 0.5) |
| `set pces.standby.margin <dB>` | die Link-Marge, unter der der Primär-Repeater als ausgefallen gilt (Standard 0) |
| `set pces.standby.advert <hours>` | Advert-Stille, nach der der Primär-Repeater als ausgefallen gilt (Standard 0, aus) |
| `set pces.standby.recover <minutes>` | Zeit im gesunden Zustand vor dem Zurücktreten (Standard 120) |
| `set pces.standby.window <s>` | wie lange ein Flood auf die Kopie des Primär-Repeaters wartet (Standard 4) |
| `set pces.standby.floods_n <n>` | die wenigsten Floods, über die die Quote beurteilt wird (Standard 20) |

</details>

<a id="translation-ja"></a>

<details>
<summary><b>日本語（機械翻訳）</b></summary>

<a id="ja-keeping-a-backup-repeater-on-standby"></a>

# バックアップ用リピーターを待機させる

<a id="ja-overview"></a>

## 概要

重要なリピーターの隣に2台目を置くのは良いバックアップですが、同じ場所から同じフラッドを中継する2台のリピーターは、すべてのフラッドを2回送ります。エアタイムは2倍になり、コピー同士が衝突します。

待機を有効にすると、バックアップは常に受信を続け、**プライマリ**が動作している間はフラッドを一切中継しません。プライマリが中継をやめたとき、信号が弱まったとき、または（設定すれば）advert が途絶えたときに、自動で引き継ぎます。プライマリがしばらく正常に動作すると、再び待機に戻ります。

- プライマリには変更が不要で、どのファームウェアでも構いません。設定するのは待機リピーターだけです。
- 待機リピーターはプライマリの確認のために何も送信しません。受信した内容から判断します。
- ダイレクトパケット（名指しで待機リピーター経由にルーティングされたもの）は常に中継されます。
- **デフォルトはオフ**です。

デフォルト値の根拠となったリプレイを含む完全な仕様: [`standby_protocol_spec.md`](standby_protocol_spec.md)。

<a id="ja-1-is-this-a-standby-site"></a>

## 1. 待機に適した場所か

**待機リピーターはプライマリをよく受信でき、同じエリアをカバーしている必要があります。** 最適なのは同じサイトか、そのすぐ近くです。プライマリが届かない地域をカバーするリピーターはカバレッジであってバックアップではありません。そのフラッドを止めると、待機リピーターには見えない穴ができます。

**プライマリと同じ送信元を受信できる必要があります。** 待機リピーターは、自分が受信したフラッドをプライマリが中継するかどうかを見ています。メッシュをプライマリ経由でしか受信できない場合、プライマリが停止すると判断材料がほとんど残らず、気付くまでに何時間もかかります。フラッドの 99 % を1台のリピーター経由で受信している局でリプレイしたところ、6時間の停止を検出するのにほぼ3時間かかりました。本来の待機サイトなら数分です。

**2バイトのパスハッシュが役立ちます。** プライマリはパスハッシュで識別されます。1バイトのハッシュでは、別のリピーターが同じ値を持ち、プライマリと取り違えられることがあります。

マージン信号（セクション4）を使う場合は、**リンク統計を有効に**してください（`set pces.linkstats on`、デフォルト）。

**コスト:** RAM 1 KB 未満。何も送信しません。

<a id="ja-2-turn-it-on"></a>

## 2. 有効にする

待機リピーターでプライマリのキーを調べます。`neighbors` は直接受信しているリピーターを、キーの先頭16進8桁付きで一覧表示します。次に:

```
set pces.standby F7C3A1B2
OK - active until the primary is proven healthy
```

（キーは例です。）設定は保存され、再起動後も保持されます。`set pces.standby off` でオフにします。

待機リピーターは**アクティブ**で起動し、これまでどおり中継します。プライマリが2時間正常に中継した後（`recover`）に初めて待機に入ります。再起動のたびにアクティブから始まります。迷ったときは中継します。誤ってアクティブなバックアップは中継が重複するだけですが、誤って沈黙したバックアップは穴を残します。

スコープなし（リージョンなし）のフラッドだけを止め、スコープ付きのフラッドは中継し続けるには:

```
set pces.standby.floods unscoped
```

<a id="ja-3-check-it-is-working"></a>

## 3. 動作を確認する

```
get pces.standby
> standby 184m (healthy) primary=F7C3A1B2 ratio=0.75/0.81 margin=+9.5dB advert=1.2h relayed=2036 missed=899 held=2011 changes=3
```

（数値は例です。）

| フィールド | 意味 |
|---|---|
| `standby` / `active` | 待機中（フラッドを中継しない）または中継中。`standby(taking over)`: 障害が見られ、続けば1分以内に引き継ぎます |
| `184m (healthy)` | この状態の継続分数とその理由: `start`、`healthy`、`ratio`、`margin`、`advert` |
| `ratio=0.75/0.81` | 最近プライマリが中継するのが聞こえたフラッドの割合 / 通常の割合（ベースライン） |
| `margin` | 復調限界に対するプライマリの信号の余裕（セクション4）。リンク統計がないと `-` |
| `advert` | プライマリの最後の advert からの時間（時間単位）。受信していなければ `-` |
| `relayed`、`missed` | ここで受信した範囲で、プライマリが中継した／しなかったフラッド |
| `held` | このリピーターが待機中に中継しなかったフラッド |
| `changes` | 状態の変化の回数 |

カウントは再起動または `clear stats` 以降のものです。`get pces.standby.cfg` で設定を表示します。

待機中の advert には、Commsol などの PCES ツールが表示できるマーカーが付きます。

<a id="ja-4-how-it-decides"></a>

## 4. 判断の仕組み

**中継率（主な信号）。** 待機リピーターは受信したフラッドごとに、プライマリのコピーを最大 `window` 秒（デフォルト4）待ちます。すべてのフラッドを中継するプライマリはないため、待機リピーターはプライマリの通常の割合、つまりベースラインを学習します。プライマリの中継があまりに少なく、ベースラインの半分（`ratio` 0.5）で中継するプライマリでさえそこまで悪くなる確率が1万回に1回未満になったときに引き継ぎます。中継するものがない静かな夜は障害ではありません。

実際のトラフィック1週間分でリプレイしたところ、同じサイトの待機リピーターは停止したプライマリを5～27分で検出し、何も問題がないのに引き継ぐことはありませんでした。

**リンクマージン。** リンク統計が有効な場合、プライマリの信号は平均 SNR からばらつきを引いた値で、拡散率の復調限界との差です。これが15分間 `margin` dB（デフォルト0）を下回ると、待機リピーターが引き継ぎます。プライマリが沈黙する前に、劣化したアンテナやケーブルを捉えられます。

**advert の沈黙（デフォルトはオフ）。** `set pces.standby.advert 6` とすると、プライマリから新しい advert が6時間届かないときに待機リピーターが引き継ぎます。advert は署名されているので、誰にも偽造できない唯一の信号です。プライマリの advert 間隔より長く設定してください。

引き継ぎは0～60秒のランダムな時間待つため、同じプライマリの待機リピーター2台が同時に切り替わることはありません。

<a id="ja-5-tuning"></a>

## 5. 調整

デフォルトがサイトに合わない場合だけ変更してください:

```
set pces.standby.ratio 0.7
set pces.standby.recover 60
```

- `ratio`（0.1～0.9）: 高いほど、一部だけ故障したプライマリ（通常の3分の1しか中継しないもの）を早く検出します（0.7 で10～40分、0.5 では30分～3時間）。安定したベースラインが必要です。ベースライン 0.5 以上なら安全ですが、0.3 では誤って引き継ぎました。
- `recover`（10～1440分）: 待機リピーターが待機に戻るまでに、プライマリが正常に動作すべき時間。
- `window`（1～15秒）、`floods_n`（10～100）: フラッドがプライマリのコピーを待つ時間と、中継率を判断する最小のフラッド数。

<a id="ja-6-troubleshooting"></a>

## 6. トラブルシューティング

**待機に入らない。** プライマリが、待機リピーターの受信するフラッドの一部を2時間中継する必要があります。`get pces.standby` の `ratio` を確認してください。`-/-` はまだフラッドを受信していないことを、ベースライン `0.00` はプライマリの中継を一度も受信していないことを意味します。キーと、待機リピーターがプライマリを受信できているか（`neighbors`）を確認してください。`advert` を設定している場合は、プライマリからの advert も待ちます。

**プライマリが正常なのに引き継ぐ。** `get pces.standby` で理由を確認してください。`margin`: リンクが `margin` の許容より弱いので、値を下げるかアンテナを確認します。`ratio`: 待機リピーターがプライマリの受信しない送信元を多く受信しているため、ベースラインが低く不安定かもしれません。待機リピーターを近づけるか、`ratio` を 0.5 のままにします。

**引き継ぎが遅い。** 判断にはフラッドが必要です。静かなメッシュや、メッシュをプライマリ経由で受信するサイトでは、`advert` も設定してください。

<a id="ja-cli"></a>

## CLI

| コマンド | |
|---|---|
| `get pces.standby` | 状態、理由、中継率、マージン、advert の経過時間、カウント |
| `get pces.standby.cfg` | 設定 |
| `set pces.standby <key>\|off` | プライマリ（キーの16進8桁以上）、またはオフ。デフォルト **オフ** |
| `set pces.standby.floods all\|unscoped` | 待機中に止めるもの（デフォルト all） |
| `set pces.standby.ratio <0.1-0.9>` | 故障したプライマリが中継するとみなすベースラインの割合（デフォルト 0.5） |
| `set pces.standby.margin <dB>` | これを下回るとプライマリが故障とみなされるリンクマージン（デフォルト 0） |
| `set pces.standby.advert <hours>` | プライマリが故障とみなされる advert の沈黙時間（デフォルト 0、オフ） |
| `set pces.standby.recover <minutes>` | 待機に戻るまでの正常な時間（デフォルト 120） |
| `set pces.standby.window <s>` | フラッドがプライマリのコピーを待つ時間（デフォルト 4） |
| `set pces.standby.floods_n <n>` | 中継率を判断する最小のフラッド数（デフォルト 20） |

</details>

<a id="translation-zh"></a>

<details>
<summary><b>简体中文（机器翻译）</b></summary>

<a id="zh-keeping-a-backup-repeater-on-standby"></a>

# 让备用中继器处于待机状态

<a id="zh-overview"></a>

## 概述

在重要中继器旁边放第二台中继器是很好的备份，但两台中继器在同一地点转发相同的泛洪，会把每个泛洪发送两次：占用两倍的空中时间，而且副本之间会相互冲突。

开启待机后，备用中继器始终在监听，只要它的**主中继器**在工作，它就不转发任何泛洪。当主中继器停止转发、信号减弱，或（如果你选择）其 advert 停止时，它会自动接替。主中继器正常工作一段时间后，它会重新回到待机。

- 主中继器无需任何改动，可以运行任何固件。只需设置待机中继器。
- 待机中继器不会为检查主中继器而发送任何内容。它根据听到的内容作出判断。
- 直连数据包（按名称经由待机中继器路由的）始终会被转发。
- **默认关闭**。

完整规范，以及支撑默认值的回放：[`standby_protocol_spec.md`](standby_protocol_spec.md)。

<a id="zh-1-is-this-a-standby-site"></a>

## 1. 这里适合做待机吗？

**待机中继器必须能清楚地听到主中继器，并覆盖同一区域。** 最好的位置是同一站点，或紧挨着它。覆盖主中继器到达不了的区域的中继器属于覆盖，而不是备份：扣下它的泛洪会留下一个待机中继器看不到的空洞。

**它必须听到与主中继器相同的发送者。** 待机中继器观察主中继器是否转发它自己听到的泛洪。如果它只能通过主中继器听到网络，主中继器宕机后它几乎没有可判断的依据，要过几个小时才能察觉。在一个 99 % 的泛洪都经由同一台中继器听到的站点上回放，一次 6 小时的中断在将近 3 小时后才被发现。在真正的备用站点，只需几分钟。

**2 字节路径哈希有帮助。** 主中继器通过其路径哈希来识别。使用 1 字节哈希时，另一台中继器可能具有相同的值，被误认为主中继器。

如果需要裕量信号（第 4 节），请**开启链路统计**（`set pces.linkstats on`，默认开启）。

**开销：** 不到 1 KB 内存。不发送任何内容。

<a id="zh-2-turn-it-on"></a>

## 2. 开启

在待机中继器上找到主中继器的密钥：`neighbors` 会列出它直接听到的中继器，每个都带有其密钥的前 8 位十六进制数字。然后：

```
set pces.standby F7C3A1B2
OK - active until the primary is proven healthy
```

（示例密钥。）该设置会被保存，重启后依然有效。`set pces.standby off` 可将其关闭。

待机中继器启动时处于**活动**状态，照常转发。只有在主中继器正常转发 2 小时（`recover`）之后，它才进入待机。每次重启后它都会重新从活动状态开始。拿不准时它就转发：误处于活动状态的备份只会带来重复转发，而误保持沉默的备份会留下空洞。

若只扣下无范围（无区域）的泛洪，继续转发有范围的泛洪：

```
set pces.standby.floods unscoped
```

<a id="zh-3-check-it-is-working"></a>

## 3. 检查是否在工作

```
get pces.standby
> standby 184m (healthy) primary=F7C3A1B2 ratio=0.75/0.81 margin=+9.5dB advert=1.2h relayed=2036 missed=899 held=2011 changes=3
```

（示例数值。）

| 字段 | 含义 |
|---|---|
| `standby` / `active` | 待机中（不转发泛洪）或正在转发。`standby(taking over)`：已发现故障，若持续则在一分钟内接替 |
| `184m (healthy)` | 处于此状态的分钟数及原因：`start`、`healthy`、`ratio`、`margin` 或 `advert` |
| `ratio=0.75/0.81` | 最近听到主中继器转发的泛洪比例 / 其通常比例（基线） |
| `margin` | 主中继器信号高出解调极限的裕量（第 4 节）；没有链路统计时为 `-` |
| `advert` | 距主中继器上一个 advert 的小时数；未听到任何 advert 时为 `-` |
| `relayed`、`missed` | 按此处所听到的，主中继器转发了或未转发的泛洪 |
| `held` | 本中继器在待机期间没有转发的泛洪 |
| `changes` | 状态变化次数 |

计数自重启或 `clear stats` 起累计。`get pces.standby.cfg` 显示设置。

待机期间，它的 advert 带有一个标记，Commsol 和其他 PCES 工具可以显示它。

<a id="zh-4-how-it-decides"></a>

## 4. 如何判断

**转发比例（主要信号）。** 对听到的每个泛洪，待机中继器最多等待 `window` 秒（默认 4）来接收主中继器的副本。没有哪个主中继器会转发所有泛洪，因此待机中继器会学习主中继器的通常比例，即基线。当主中继器转发得太少，以至于即使一个以其基线一半（`ratio` 0.5）转发的主中继器表现得这么差的概率也低于万分之一时，它就接替。没有任何东西可转发的安静夜晚不算故障。

用一周的真实流量回放，同一站点的待机中继器在 5 到 27 分钟内发现了宕机的主中继器，并且从未在没有故障的情况下接替。

**链路裕量。** 开启链路统计时，主中继器的信号取其平均 SNR 减去离散程度，相对于你的扩频因子的解调极限。当它连续 15 分钟低于 `margin` dB（默认 0）时，待机中继器接替。这能在主中继器沉默之前发现老化的天线或电缆。

**advert 沉默（默认关闭）。** `set pces.standby.advert 6` 会让待机中继器在 6 小时内没有收到主中继器新的 advert 时接替。advert 带有签名，因此这是唯一无人能伪造的信号。请将其设置得比主中继器的 advert 间隔更长。

接替前会随机等待 0 到 60 秒，这样同一主中继器的两台待机中继器不会在同一时刻切换。

<a id="zh-5-tuning"></a>

## 5. 调整

只有在默认值不适合站点时才修改：

```
set pces.standby.ratio 0.7
set pces.standby.recover 60
```

- `ratio`（0.1 到 0.9）：值越高，越早发现部分故障的主中继器（只转发通常三分之一的那种：0.7 时 10 到 40 分钟，0.5 时 30 分钟到 3 小时）。它需要稳定的基线：基线 0.5 及以上是安全的，0.3 时则会误接替。
- `recover`（10 到 1440 分钟）：待机中继器回到待机前，主中继器需要正常工作的时间。
- `window`（1 到 15 秒）、`floods_n`（10 到 100）：泛洪等待主中继器副本的时间，以及判断转发比例所用的最少泛洪数。

<a id="zh-6-troubleshooting"></a>

## 6. 故障排除

**它始终不进入待机。** 主中继器必须在 2 小时内转发一些待机中继器听到的泛洪。查看 `get pces.standby` 中的 `ratio`：`-/-` 表示还没有听到任何泛洪；基线为 `0.00` 表示从未听到主中继器转发。检查密钥，并确认待机中继器能听到主中继器（`neighbors`）。设置了 `advert` 时，它还会等待主中继器的一个 advert。

**主中继器正常它却接替了。** 在 `get pces.standby` 中查看原因。`margin`：链路比 `margin` 允许的更弱；调低它，或检查天线。`ratio`：待机中继器可能听到许多主中继器听不到的发送者，因此基线低且不稳定；把待机中继器移近一些，或将 `ratio` 保持在 0.5。

**接替很慢。** 它需要泛洪来判断。在安静的网络中，或在通过主中继器听到网络的站点，请同时设置 `advert`。

<a id="zh-cli"></a>

## CLI

| 命令 | |
|---|---|
| `get pces.standby` | 状态、原因、比例、裕量、advert 时长和计数 |
| `get pces.standby.cfg` | 设置 |
| `set pces.standby <key>\|off` | 主中继器（其密钥的 8 位或更多十六进制数字），或关闭。默认**关闭** |
| `set pces.standby.floods all\|unscoped` | 待机时扣下的内容（默认 all） |
| `set pces.standby.ratio <0.1-0.9>` | 认为故障主中继器所转发的基线比例（默认 0.5） |
| `set pces.standby.margin <dB>` | 低于此值即认为主中继器故障的链路裕量（默认 0） |
| `set pces.standby.advert <hours>` | 超过此时长没有 advert 即认为主中继器故障（默认 0，关闭） |
| `set pces.standby.recover <minutes>` | 回到待机前的正常时间（默认 120） |
| `set pces.standby.window <s>` | 泛洪等待主中继器副本的时间（默认 4） |
| `set pces.standby.floods_n <n>` | 判断转发比例所用的最少泛洪数（默认 20） |

</details>
