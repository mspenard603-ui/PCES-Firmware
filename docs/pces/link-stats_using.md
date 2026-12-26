# Understanding Link Statistics on a Repeater

🌐 [Español](#translation-es) · [Français](#translation-fr) · [Deutsch](#translation-de) · [日本語](#translation-ja) · [简体中文](#translation-zh) (machine translations, at the end of this page)

## Overview

A repeater running PCES firmware measures how well it hears each neighboring repeater, from the packets
it receives anyway: every relayed flood names the repeater that sent the copy, and the radio reports the
signal it came in with. It keeps a running average and spread of the SNR per neighbor, with older
measurements fading away. The admin CLI command `linkstats` shows that table. Measuring sends nothing on
air. A PCES server reads the same table over the mesh to find the best paths. 

The full specification is found here: [`link-stats_protocol_spec.md`](link-stats_protocol_spec.md).

## 1. Check It Is On

Link statistics are **on by default**.

```
get pces.linkstats
> on
```

To turn it off (no measuring, no answers to PCES servers, its advert marker bit cleared from the next
advert): `set pces.linkstats off`.

## 2. Example Output

Log in as admin (remotely or over USB) and send `linkstats`. An example (the numbers here are
illustrative):

```
6 links: key SNR/sd dB, w=weight, age, e=echoes
F7C3 +9.5/1.2 w41 3m e12
44FC +4.0/2.1 w17 12m
6E? -3.5/1.8 w6 1h
A855 +1.0/3.4 w2 9h
more: linkstats 4
```

The first line says how many neighbors are in the table and what the columns are. Each line after it is
one neighbor, most measured first:

| Field | Example | Meaning |
|---|---|---|
| key | `F7C3` | the neighbor: the first 2 bytes of its public key |
| key? | `6E?` | a neighbor known so far only by the hash in packet paths (see section 4) |
| SNR | `+9.5` | the average SNR its packets arrive with here, in dB |
| sd | `1.2` | the spread of that SNR (standard deviation), in dB |
| w | `w41` | the weight: about how many recent packets the average rests on |
| age | `3m` | time since the last packet from it (`m` minutes, `h` hours, `d` days) |
| e | `e12` | echoes: copies of floods this repeater had relayed, which the neighbor relayed back to it (left out when 0) |

A remote reply holds about 4 neighbors. When more are left, the last line gives the command for the
next ones: `linkstats 4` lists from the fifth on.

So the first line says: this repeater hears F7C3 at +9.5 dB on average, steadily (spread 1.2 dB), from
about 41 recent packets, the last one 3 minutes ago.

## 3. What the Numbers Tell You

**SNR against the decode limit.** What matters is how far the SNR is above the lowest SNR the radio can
still decode at your spreading factor:

| SF | Decodes down to |
|---|---|
| 5 | −2.5 dB |
| 6 | −5 dB |
| 7 | −7.5 dB |
| 8 | −10 dB |
| 9 | −12.5 dB |
| 10 | −15 dB |
| 11 | −17.5 dB |
| 12 | −20 dB |

At SF7, F7C3 at +9.5 dB has 17 dB to spare; 6E at −3.5 dB has 4 dB, so a small fade loses packets.

- **The spread.** A small sd (Standard Deviation) means a steady link. A large one means the signal swings (fading,
obstructions, a moving node), and the average alone overstates how often it gets through. Average minus
spread is a fairer figure for the weak moments: example node A855 at +1.0 ± 3.4 dB often drops to about −2.4 dB.

- **The weight.** Each packet adds 1, and the whole weight halves every 48 hours. A high weight means many
recent packets; a weight of 1 or 2 is one or two packets, too few to trust the average or the spread.

- **The age.** How long since it last heard that neighbor. A neighbor not heard for days fades in weight
and eventually gives its place to a new one.

- **Echoes.** A neighbor that relays this repeater's own copy of a flood sends it back here: the path
names this repeater just before the neighbor. Such a copy is a duplicate this repeater drops, but it
still costs receive airtime. A neighbor whose packets are mostly echoes, or duplicates of what another
neighbor already brought, adds little here. The count is since the last restart. With 1-byte path hashes
a node sharing this repeater's hash is counted as it.

- **One direction only.** The table measures the neighbor → this repeater direction. The other direction
is in the neighbor's own table, if it runs PCES firmware too; a PCES server combines the two.

## 4. Which Neighbors Appear

- **Repeaters and room servers only.** Companions and sensors are never listed: there is no public list
  of the phones a repeater hears.
- A neighbor is measured from **relayed floods** (the copy it sent on), from its **own adverts heard
  directly** (SNR only), and from **TRACE** packets passing through.
- **`key?` entries.** A packet path names a repeater only by a short hash (1 to 3 bytes). The repeater
  can turn that into the neighbor's key once it has heard the neighbor's own advert directly and no other
  neighbor shares the hash. Until then the entry shows the hash with `?`.
- **The same neighbor twice.** One neighbor can be heard under a 1-, 2- or 3-byte hash, as each sender
  chooses. Entries that clearly belong together are merged; a short hash that two neighbors share stays
  separate.
- **32 neighbors at most.** When the table is full, a new neighbor replaces the one with the lowest
  weight.

## 5. More Detail over USB

Typed at the USB serial console, `linkstats` lists every neighbor, with its RSSI and sample count. For
example (illustrative numbers):

```
link stats: 6 of 32, half-life 48h
F7C3    snr +9.5 sd 1.2 w 41 rssi -98 n 212 echo 12 age 3m
44FC    snr +4.0 sd 2.1 w 17 rssi -109 n 64 echo 0 age 12m
CF01    snr +6.0 sd 0.0 w 1 rssi 0 n 1 echo 0 age 2h advert
```

| Field | Meaning |
|---|---|
| `6 of 32` | neighbors in the table, of the most it keeps |
| `half-life 48h` | how fast old packets fade: their weight halves every 48 hours |
| `rssi` | the average signal level, in dBm (0: none yet; adverts carry no RSSI here) |
| `n` | packets ever counted from it (the weight fades, this doesn't) |
| `echo` | of those, this repeater's own floods relayed back by it |
| `advert` | measured from its adverts only so far |

## 6. Troubleshooting

| You see | What it means / what to do |
|---|---|
| `linkstats off (set pces.linkstats on)` | link statistics are off: `set pces.linkstats on` |
| `0 links` | just restarted, or the table was just cleared: neighbors appear as their packets are heard (relayed floods, their adverts) |
| a neighbor stays `key?` | its own advert hasn't been heard directly since the restart, or another neighbor shares its hash |
| every weight dropped at once | the clock was set (or jumped) forward after samples were taken, which ages the whole table. Set the clock first, or `linkstats clear` after |
| a neighbor you expect is missing | it isn't heard directly, or it isn't a repeater or room server, or the table is full of neighbors heard more often |

The table is kept in RAM only: a restart empties it. To start it again by hand: `linkstats clear`.

## CLI

| Command | |
|---|---|
| `get pces.linkstats` / `set pces.linkstats on\|off` | link statistics on or off. Default **on** |
| `linkstats [N]` | the table, most measured first, from entry N (more detail over USB) |
| `linkstats clear` | empty the table |

<!-- translations -->
<!-- Machine translations of the English above, last run at dcf4d166 by tools/release/translate_docs.py. Edit the English, not these. -->

---

<a id="translations"></a>

## Translations

<a id="translation-es"></a>

<details>
<summary><b>Español (traducción automática)</b></summary>

<a id="es-understanding-link-statistics-on-a-repeater"></a>

# Cómo entender las estadísticas de enlace en un repetidor

<a id="es-overview"></a>

## Descripción general

Un repetidor con firmware PCES mide lo bien que oye a cada repetidor vecino a partir de los paquetes
que recibe de todos modos: cada flood retransmitido nombra al repetidor que envió la copia, y la radio informa de la
señal con la que llegó. Mantiene un promedio móvil y la dispersión del SNR por vecino, y las mediciones más antiguas
van perdiendo peso. El comando de la CLI de administración `linkstats` muestra esa tabla. Medir no transmite nada
al aire. Un servidor PCES lee la misma tabla a través de la malla para encontrar los mejores caminos. 

La especificación completa está aquí: [`link-stats_protocol_spec.md`](link-stats_protocol_spec.md).

<a id="es-1-check-it-is-on"></a>

## 1. Comprueba que está activado

Las estadísticas de enlace están **activadas por defecto**.

```
get pces.linkstats
> on
```

Para desactivarlas (sin mediciones, sin respuestas a los servidores PCES, y el bit de marca del advert se borra a partir del siguiente
advert): `set pces.linkstats off`.

<a id="es-2-example-output"></a>

## 2. Ejemplo de salida

Inicia sesión como administrador (de forma remota o por USB) y envía `linkstats`. Un ejemplo (los números son
ilustrativos):

```
6 links: key SNR/sd dB, w=weight, age
F7C3 +9.5/1.2 w41 3m
44FC +4.0/2.1 w17 12m
6E? -3.5/1.8 w6 1h
A855 +1.0/3.4 w2 9h
more: linkstats 4
```

La primera línea indica cuántos vecinos hay en la tabla y qué son las columnas. Cada línea siguiente es
un vecino, empezando por el más medido:

| Campo | Ejemplo | Significado |
|---|---|---|
| clave | `F7C3` | el vecino: los primeros 2 bytes de su clave pública |
| clave? | `6E?` | un vecino conocido hasta ahora solo por el hash en las rutas de los paquetes (ver la sección 4) |
| SNR | `+9.5` | el SNR promedio con el que llegan aquí sus paquetes, en dB |
| sd | `1.2` | la dispersión de ese SNR (desviación estándar), en dB |
| w | `w41` | el peso: aproximadamente en cuántos paquetes recientes se basa el promedio |
| antigüedad | `3m` | tiempo desde su último paquete (`m` minutos, `h` horas, `d` días) |

Una respuesta remota contiene unos 4 vecinos. Cuando quedan más, la última línea da el comando para los
siguientes: `linkstats 4` los lista a partir del quinto.

Así, la primera línea dice: este repetidor oye a F7C3 a +9.5 dB de promedio, de forma estable (dispersión de 1.2 dB), a partir de
unos 41 paquetes recientes, el último hace 3 minutos.

<a id="es-3-what-the-numbers-tell-you"></a>

## 3. Qué te dicen los números

**El SNR frente al límite de decodificación.** Lo que importa es cuánto está el SNR por encima del SNR más bajo que la radio
todavía puede decodificar con tu factor de dispersión:

| SF | Decodifica hasta |
|---|---|
| 5 | −2.5 dB |
| 6 | −5 dB |
| 7 | −7.5 dB |
| 8 | −10 dB |
| 9 | −12.5 dB |
| 10 | −15 dB |
| 11 | −17.5 dB |
| 12 | −20 dB |

Con SF7, F7C3 a +9.5 dB tiene 17 dB de margen; 6E a −3.5 dB tiene 4 dB, así que un pequeño desvanecimiento hace perder paquetes.

- **La dispersión.** Una sd (desviación estándar) pequeña indica un enlace estable. Una grande indica que la señal oscila (desvanecimiento,
obstáculos, un nodo en movimiento), y el promedio por sí solo exagera la frecuencia con la que pasa. El promedio menos la
dispersión es una cifra más justa para los momentos débiles: el nodo de ejemplo A855, a +1.0 ± 3.4 dB, cae a menudo hasta unos −2.4 dB.

- **El peso.** Cada paquete suma 1, y el peso total se reduce a la mitad cada 48 horas. Un peso alto indica muchos
paquetes recientes; un peso de 1 o 2 son uno o dos paquetes, demasiado pocos para fiarse del promedio o de la dispersión.

- **La antigüedad.** Cuánto tiempo hace que oyó por última vez a ese vecino. Un vecino que no se oye durante días pierde peso
y acaba cediendo su lugar a uno nuevo.

- **Solo una dirección.** La tabla mide la dirección vecino → este repetidor. La otra dirección
está en la tabla del propio vecino, si también usa firmware PCES; un servidor PCES combina las dos.

<a id="es-4-which-neighbors-appear"></a>

## 4. Qué vecinos aparecen

- **Solo repetidores y servidores de sala.** Los companions y los sensores nunca aparecen: no hay una lista pública
  de los teléfonos que oye un repetidor.
- Un vecino se mide a partir de los **floods retransmitidos** (la copia que reenvió), de sus **propios adverts oídos
  directamente** (solo SNR) y de los paquetes **TRACE** que pasan por él.
- **Entradas `key?`.** La ruta de un paquete nombra a un repetidor solo mediante un hash corto (de 1 a 3 bytes). El repetidor
  puede convertirlo en la clave del vecino una vez que ha oído directamente el propio advert del vecino y ningún otro
  vecino comparte el hash. Hasta entonces, la entrada muestra el hash con `?`.
- **El mismo vecino dos veces.** Un vecino puede oírse con un hash de 1, 2 o 3 bytes, según lo elija cada emisor.
  Las entradas que claramente van juntas se fusionan; un hash corto que comparten dos vecinos se mantiene
  separado.
- **32 vecinos como máximo.** Cuando la tabla está llena, un vecino nuevo reemplaza al de menor
  peso.

<a id="es-5-more-detail-over-usb"></a>

## 5. Más detalle por USB

Escrito en la consola serie USB, `linkstats` lista todos los vecinos, con su RSSI y su número de muestras. Por
ejemplo (números ilustrativos):

```
link stats: 6 of 32, half-life 48h
F7C3    snr +9.5 sd 1.2 w 41 rssi -98 n 212 age 3m
44FC    snr +4.0 sd 2.1 w 17 rssi -109 n 64 age 12m
CF01    snr +6.0 sd 0.0 w 1 rssi 0 n 1 age 2h advert
```

| Campo | Significado |
|---|---|
| `6 of 32` | vecinos en la tabla, del máximo que guarda |
| `half-life 48h` | lo rápido que pierden peso los paquetes antiguos: su peso se reduce a la mitad cada 48 horas |
| `rssi` | el nivel de señal promedio, en dBm (0: ninguno todavía; los adverts no aportan RSSI aquí) |
| `n` | paquetes contados de él desde siempre (el peso se desvanece, esto no) |
| `advert` | medido solo a partir de sus adverts hasta ahora |

<a id="es-6-troubleshooting"></a>

## 6. Solución de problemas

| Ves | Qué significa / qué hacer |
|---|---|
| `linkstats off (set pces.linkstats on)` | las estadísticas de enlace están desactivadas: `set pces.linkstats on` |
| `0 links` | se acaba de reiniciar, o la tabla se acaba de vaciar: los vecinos aparecen a medida que se oyen sus paquetes (floods retransmitidos, sus adverts) |
| un vecino sigue como `key?` | su propio advert no se ha oído directamente desde el reinicio, u otro vecino comparte su hash |
| todos los pesos bajaron a la vez | el reloj se ajustó (o saltó) hacia adelante después de tomar muestras, lo que envejece toda la tabla. Ajusta primero el reloj, o usa `linkstats clear` después |
| falta un vecino que esperabas | no se oye directamente, o no es un repetidor ni un servidor de sala, o la tabla está llena de vecinos que se oyen con más frecuencia |

La tabla se guarda solo en RAM: un reinicio la vacía. Para empezarla de nuevo a mano: `linkstats clear`.

<a id="es-cli"></a>

## CLI

| Comando | |
|---|---|
| `get pces.linkstats` / `set pces.linkstats on\|off` | estadísticas de enlace activadas o desactivadas. Por defecto **on** |
| `linkstats [N]` | la tabla, empezando por el más medido, a partir de la entrada N (más detalle por USB) |
| `linkstats clear` | vacía la tabla |

</details>

<a id="translation-fr"></a>

<details>
<summary><b>Français (traduction automatique)</b></summary>

<a id="fr-understanding-link-statistics-on-a-repeater"></a>

# Comprendre les statistiques de liaison sur un répéteur

<a id="fr-overview"></a>

## Vue d'ensemble

Un répéteur équipé du firmware PCES mesure la qualité avec laquelle il entend chaque répéteur voisin, à partir des paquets
qu'il reçoit de toute façon : chaque flood relayé nomme le répéteur qui a envoyé la copie, et la radio indique le
signal avec lequel elle est arrivée. Il tient à jour une moyenne glissante et une dispersion du SNR par voisin, les mesures
les plus anciennes s'estompant peu à peu. La commande CLI d'administration `linkstats` affiche ce tableau. La mesure n'émet rien
sur l'air. Un serveur PCES lit ce même tableau via le maillage pour trouver les meilleurs chemins.

La spécification complète se trouve ici : [`link-stats_protocol_spec.md`](link-stats_protocol_spec.md).

<a id="fr-1-check-it-is-on"></a>

## 1. Vérifier que c'est activé

Les statistiques de liaison sont **activées par défaut**.

```
get pces.linkstats
> on
```

Pour les désactiver (aucune mesure, aucune réponse aux serveurs PCES, son bit de marqueur d'advert effacé à partir de
l'advert suivant) : `set pces.linkstats off`.

<a id="fr-2-example-output"></a>

## 2. Exemple de sortie

Connectez-vous en tant qu'administrateur (à distance ou par USB) et envoyez `linkstats`. Un exemple (les valeurs ici sont
données à titre d'illustration) :

```
6 links: key SNR/sd dB, w=weight, age
F7C3 +9.5/1.2 w41 3m
44FC +4.0/2.1 w17 12m
6E? -3.5/1.8 w6 1h
A855 +1.0/3.4 w2 9h
more: linkstats 4
```

La première ligne indique combien de voisins figurent dans le tableau et ce que sont les colonnes. Chaque ligne suivante
correspond à un voisin, les plus mesurés en premier :

| Champ | Exemple | Signification |
|---|---|---|
| key | `F7C3` | le voisin : les 2 premiers octets de sa clé publique |
| key? | `6E?` | un voisin connu jusqu'ici uniquement par le hash figurant dans les chemins des paquets (voir section 4) |
| SNR | `+9.5` | le SNR moyen avec lequel ses paquets arrivent ici, en dB |
| sd | `1.2` | la dispersion de ce SNR (écart type), en dB |
| w | `w41` | le poids : à peu près le nombre de paquets récents sur lesquels repose la moyenne |
| age | `3m` | le temps écoulé depuis son dernier paquet (`m` minutes, `h` heures, `d` jours) |

Une réponse à distance contient environ 4 voisins. S'il en reste d'autres, la dernière ligne donne la commande pour les
suivants : `linkstats 4` liste à partir du cinquième.

Ainsi, la première ligne dit : ce répéteur entend F7C3 à +9.5 dB en moyenne, de façon stable (dispersion de 1.2 dB), à partir
d'environ 41 paquets récents, le dernier il y a 3 minutes.

<a id="fr-3-what-the-numbers-tell-you"></a>

## 3. Ce que les valeurs vous disent

**Le SNR par rapport à la limite de décodage.** Ce qui compte, c'est de combien le SNR dépasse le SNR le plus bas que la radio peut
encore décoder à votre facteur d'étalement :

| SF | Décode jusqu'à |
|---|---|
| 5 | −2.5 dB |
| 6 | −5 dB |
| 7 | −7.5 dB |
| 8 | −10 dB |
| 9 | −12.5 dB |
| 10 | −15 dB |
| 11 | −17.5 dB |
| 12 | −20 dB |

En SF7, F7C3 à +9.5 dB dispose de 17 dB de marge ; 6E à −3.5 dB en a 4 dB, si bien qu'un léger évanouissement fait perdre des paquets.

- **La dispersion.** Un sd (écart type) faible signifie une liaison stable. Un sd élevé signifie que le signal fluctue (évanouissements,
obstacles, nœud en mouvement), et la moyenne seule surestime la fréquence à laquelle il passe. La moyenne moins la
dispersion est une valeur plus juste pour les moments faibles : le nœud d'exemple A855 à +1.0 ± 3.4 dB descend souvent à environ −2.4 dB.

- **Le poids.** Chaque paquet ajoute 1, et le poids total est divisé par deux toutes les 48 heures. Un poids élevé signifie de nombreux
paquets récents ; un poids de 1 ou 2 correspond à un ou deux paquets, trop peu pour se fier à la moyenne ou à la dispersion.

- **L'âge.** Le temps écoulé depuis qu'il a entendu ce voisin pour la dernière fois. Un voisin non entendu depuis des jours perd du poids
et finit par céder sa place à un nouveau.

- **Une seule direction.** Le tableau mesure la direction voisin → ce répéteur. L'autre direction
figure dans le propre tableau du voisin, s'il utilise lui aussi le firmware PCES ; un serveur PCES combine les deux.

<a id="fr-4-which-neighbors-appear"></a>

## 4. Quels voisins apparaissent

- **Uniquement les répéteurs et les serveurs de salon.** Les compagnons et les capteurs ne sont jamais listés : il n'existe aucune liste publique
  des téléphones qu'un répéteur entend.
- Un voisin est mesuré à partir des **floods relayés** (la copie qu'il a retransmise), de ses **propres adverts entendus
  directement** (SNR uniquement), et des paquets **TRACE** qui le traversent.
- **Entrées `key?`.** Un chemin de paquet ne nomme un répéteur que par un hash court (1 à 3 octets). Le répéteur
  peut le convertir en clé du voisin une fois qu'il a entendu directement le propre advert du voisin et qu'aucun autre
  voisin ne partage ce hash. D'ici là, l'entrée affiche le hash suivi de `?`.
- **Le même voisin deux fois.** Un même voisin peut être entendu sous un hash de 1, 2 ou 3 octets, selon le choix de chaque
  émetteur. Les entrées qui vont manifestement ensemble sont fusionnées ; un hash court partagé par deux voisins reste
  séparé.
- **32 voisins au maximum.** Lorsque le tableau est plein, un nouveau voisin remplace celui qui a le poids le plus
  faible.

<a id="fr-5-more-detail-over-usb"></a>

## 5. Plus de détails par USB

Saisie sur la console série USB, `linkstats` liste chaque voisin, avec son RSSI et son nombre d'échantillons. Par
exemple (valeurs données à titre d'illustration) :

```
link stats: 6 of 32, half-life 48h
F7C3    snr +9.5 sd 1.2 w 41 rssi -98 n 212 age 3m
44FC    snr +4.0 sd 2.1 w 17 rssi -109 n 64 age 12m
CF01    snr +6.0 sd 0.0 w 1 rssi 0 n 1 age 2h advert
```

| Champ | Signification |
|---|---|
| `6 of 32` | voisins dans le tableau, sur le maximum qu'il conserve |
| `half-life 48h` | la vitesse à laquelle les anciens paquets s'estompent : leur poids est divisé par deux toutes les 48 heures |
| `rssi` | le niveau de signal moyen, en dBm (0 : aucun pour l'instant ; les adverts ne portent pas de RSSI ici) |
| `n` | les paquets comptés depuis toujours pour ce voisin (le poids s'estompe, ce compteur non) |
| `advert` | mesuré jusqu'ici à partir de ses adverts uniquement |

<a id="fr-6-troubleshooting"></a>

## 6. Dépannage

| Vous voyez | Ce que cela signifie / ce qu'il faut faire |
|---|---|
| `linkstats off (set pces.linkstats on)` | les statistiques de liaison sont désactivées : `set pces.linkstats on` |
| `0 links` | redémarrage récent, ou tableau tout juste vidé : les voisins apparaissent à mesure que leurs paquets sont entendus (floods relayés, leurs adverts) |
| un voisin reste en `key?` | son propre advert n'a pas été entendu directement depuis le redémarrage, ou un autre voisin partage son hash |
| tous les poids ont chuté d'un coup | l'horloge a été avancée (ou a fait un saut en avant) après la prise d'échantillons, ce qui vieillit tout le tableau. Réglez d'abord l'horloge, ou faites `linkstats clear` ensuite |
| un voisin attendu est absent | il n'est pas entendu directement, ou ce n'est ni un répéteur ni un serveur de salon, ou le tableau est plein de voisins entendus plus souvent |

Le tableau est conservé en RAM uniquement : un redémarrage le vide. Pour le réinitialiser manuellement : `linkstats clear`.

<a id="fr-cli"></a>

## CLI

| Commande | |
|---|---|
| `get pces.linkstats` / `set pces.linkstats on\|off` | statistiques de liaison activées ou désactivées. Par défaut **activées** |
| `linkstats [N]` | le tableau, les plus mesurés en premier, à partir de l'entrée N (plus de détails par USB) |
| `linkstats clear` | vider le tableau |

</details>

<a id="translation-de"></a>

<details>
<summary><b>Deutsch (maschinelle Übersetzung)</b></summary>

<a id="de-understanding-link-statistics-on-a-repeater"></a>

# Linkstatistiken auf einem Repeater verstehen

<a id="de-overview"></a>

## Überblick

Ein Repeater mit PCES-Firmware misst, wie gut er jeden benachbarten Repeater hört, anhand der Pakete,
die er ohnehin empfängt: Jeder weitergeleitete flood nennt den Repeater, der die Kopie gesendet hat, und das Funkmodul meldet das
Signal, mit dem sie ankam. Er führt pro Nachbar einen laufenden Mittelwert und eine Streuung des SNR, wobei ältere
Messungen allmählich verblassen. Der Admin-CLI-Befehl `linkstats` zeigt diese Tabelle. Das Messen sendet nichts
über Funk. Ein PCES-Server liest dieselbe Tabelle über das Mesh aus, um die besten Pfade zu finden. 

Die vollständige Spezifikation findest du hier: [`link-stats_protocol_spec.md`](link-stats_protocol_spec.md).

<a id="de-1-check-it-is-on"></a>

## 1. Prüfen, ob es eingeschaltet ist

Linkstatistiken sind **standardmäßig eingeschaltet**.

```
get pces.linkstats
> on
```

Zum Ausschalten (keine Messung, keine Antworten an PCES-Server, sein Markierungsbit im advert ab dem nächsten
advert gelöscht): `set pces.linkstats off`.

<a id="de-2-example-output"></a>

## 2. Beispielausgabe

Melde dich als Admin an (aus der Ferne oder über USB) und sende `linkstats`. Ein Beispiel (die Zahlen hier dienen
nur zur Veranschaulichung):

```
6 links: key SNR/sd dB, w=weight, age
F7C3 +9.5/1.2 w41 3m
44FC +4.0/2.1 w17 12m
6E? -3.5/1.8 w6 1h
A855 +1.0/3.4 w2 9h
more: linkstats 4
```

Die erste Zeile sagt, wie viele Nachbarn in der Tabelle stehen und was die Spalten bedeuten. Jede folgende Zeile ist
ein Nachbar, die am meisten gemessenen zuerst:

| Feld | Beispiel | Bedeutung |
|---|---|---|
| key | `F7C3` | der Nachbar: die ersten 2 Bytes seines öffentlichen Schlüssels |
| key? | `6E?` | ein Nachbar, der bisher nur über den Hash in Paketpfaden bekannt ist (siehe Abschnitt 4) |
| SNR | `+9.5` | der mittlere SNR, mit dem seine Pakete hier ankommen, in dB |
| sd | `1.2` | die Streuung dieses SNR (Standardabweichung), in dB |
| w | `w41` | das Gewicht: ungefähr auf wie vielen neueren Paketen der Mittelwert beruht |
| age | `3m` | Zeit seit dem letzten Paket von ihm (`m` Minuten, `h` Stunden, `d` Tage) |

Eine Antwort aus der Ferne enthält etwa 4 Nachbarn. Sind noch mehr übrig, nennt die letzte Zeile den Befehl für die
nächsten: `linkstats 4` listet ab dem fünften auf.

Die erste Zeile sagt also: Dieser Repeater hört F7C3 im Mittel mit +9.5 dB, stabil (Streuung 1.2 dB), aus
etwa 41 neueren Paketen, das letzte vor 3 Minuten.

<a id="de-3-what-the-numbers-tell-you"></a>

## 3. Was dir die Zahlen sagen

**SNR im Vergleich zur Dekodiergrenze.** Entscheidend ist, wie weit der SNR über dem niedrigsten SNR liegt, den das Funkmodul
bei deinem Spreizfaktor noch dekodieren kann:

| SF | Dekodiert bis hinab zu |
|---|---|
| 5 | −2.5 dB |
| 6 | −5 dB |
| 7 | −7.5 dB |
| 8 | −10 dB |
| 9 | −12.5 dB |
| 10 | −15 dB |
| 11 | −17.5 dB |
| 12 | −20 dB |

Bei SF7 hat F7C3 mit +9.5 dB 17 dB Reserve; 6E mit −3.5 dB hat 4 dB, sodass schon ein kleiner Schwund Pakete kostet.

- **Die Streuung.** Eine kleine sd (Standardabweichung) bedeutet einen stabilen Link. Eine große bedeutet, dass das Signal schwankt (Fading,
Hindernisse, ein sich bewegender Knoten), und der Mittelwert allein überschätzt, wie oft es durchkommt. Mittelwert minus
Streuung ist ein faireres Maß für die schwachen Momente: Der Beispielknoten A855 mit +1.0 ± 3.4 dB fällt oft auf etwa −2.4 dB.

- **Das Gewicht.** Jedes Paket addiert 1, und das gesamte Gewicht halbiert sich alle 48 Stunden. Ein hohes Gewicht bedeutet viele
neuere Pakete; ein Gewicht von 1 oder 2 sind ein oder zwei Pakete, zu wenige, um dem Mittelwert oder der Streuung zu trauen.

- **Das Alter.** Wie lange es her ist, dass er diesen Nachbarn zuletzt gehört hat. Ein Nachbar, der tagelang nicht gehört wurde, verliert an Gewicht
und gibt seinen Platz irgendwann an einen neuen ab.

- **Nur eine Richtung.** Die Tabelle misst die Richtung Nachbar → dieser Repeater. Die andere Richtung
steht in der eigenen Tabelle des Nachbarn, sofern er ebenfalls PCES-Firmware nutzt; ein PCES-Server kombiniert beide.

<a id="de-4-which-neighbors-appear"></a>

## 4. Welche Nachbarn erscheinen

- **Nur Repeater und Room-Server.** Companions und Sensoren werden nie aufgeführt: Es gibt keine öffentliche Liste
  der Telefone, die ein Repeater hört.
- Ein Nachbar wird gemessen anhand **weitergeleiteter floods** (die Kopie, die er weitergesendet hat), anhand seiner **eigenen adverts, direkt
  gehört** (nur SNR), und anhand von **TRACE**-Paketen, die durchlaufen.
- **`key?`-Einträge.** Ein Paketpfad nennt einen Repeater nur über einen kurzen Hash (1 bis 3 Bytes). Der Repeater
  kann daraus den Schlüssel des Nachbarn machen, sobald er dessen eigenen advert direkt gehört hat und kein anderer
  Nachbar denselben Hash hat. Bis dahin zeigt der Eintrag den Hash mit `?`.
- **Derselbe Nachbar zweimal.** Ein Nachbar kann unter einem 1-, 2- oder 3-Byte-Hash gehört werden, je nachdem, was der jeweilige Sender
  wählt. Einträge, die eindeutig zusammengehören, werden zusammengeführt; ein kurzer Hash, den zwei Nachbarn teilen, bleibt
  getrennt.
- **Höchstens 32 Nachbarn.** Ist die Tabelle voll, ersetzt ein neuer Nachbar den mit dem niedrigsten
  Gewicht.

<a id="de-5-more-detail-over-usb"></a>

## 5. Mehr Details über USB

An der seriellen USB-Konsole eingegeben, listet `linkstats` jeden Nachbarn auf, mit seinem RSSI und der Anzahl der Messwerte. Zum
Beispiel (Zahlen zur Veranschaulichung):

```
link stats: 6 of 32, half-life 48h
F7C3    snr +9.5 sd 1.2 w 41 rssi -98 n 212 age 3m
44FC    snr +4.0 sd 2.1 w 17 rssi -109 n 64 age 12m
CF01    snr +6.0 sd 0.0 w 1 rssi 0 n 1 age 2h advert
```

| Feld | Bedeutung |
|---|---|
| `6 of 32` | Nachbarn in der Tabelle, von der Höchstzahl, die sie fasst |
| `half-life 48h` | wie schnell alte Pakete verblassen: Ihr Gewicht halbiert sich alle 48 Stunden |
| `rssi` | der mittlere Signalpegel, in dBm (0: noch keiner; adverts liefern hier keinen RSSI) |
| `n` | jemals von ihm gezählte Pakete (das Gewicht verblasst, dieser Wert nicht) |
| `advert` | bisher nur anhand seiner adverts gemessen |

<a id="de-6-troubleshooting"></a>

## 6. Fehlerbehebung

| Du siehst | Was es bedeutet / was zu tun ist |
|---|---|
| `linkstats off (set pces.linkstats on)` | Linkstatistiken sind ausgeschaltet: `set pces.linkstats on` |
| `0 links` | gerade neu gestartet, oder die Tabelle wurde gerade geleert: Nachbarn erscheinen, sobald ihre Pakete gehört werden (weitergeleitete floods, ihre adverts) |
| ein Nachbar bleibt `key?` | sein eigener advert wurde seit dem Neustart nicht direkt gehört, oder ein anderer Nachbar teilt seinen Hash |
| alle Gewichte fielen auf einmal | die Uhr wurde vorgestellt (oder sprang vor), nachdem Messwerte erfasst wurden, was die ganze Tabelle altern lässt. Stell zuerst die Uhr, oder danach `linkstats clear` |
| ein erwarteter Nachbar fehlt | er wird nicht direkt gehört, oder er ist kein Repeater oder Room-Server, oder die Tabelle ist voll mit Nachbarn, die öfter gehört werden |

Die Tabelle wird nur im RAM gehalten: Ein Neustart leert sie. Um sie von Hand neu zu beginnen: `linkstats clear`.

<a id="de-cli"></a>

## CLI

| Befehl | |
|---|---|
| `get pces.linkstats` / `set pces.linkstats on\|off` | Linkstatistiken ein oder aus. Standard **ein** |
| `linkstats [N]` | die Tabelle, die am meisten gemessenen zuerst, ab Eintrag N (mehr Details über USB) |
| `linkstats clear` | die Tabelle leeren |

</details>

<a id="translation-ja"></a>

<details>
<summary><b>日本語（機械翻訳）</b></summary>

<a id="ja-understanding-link-statistics-on-a-repeater"></a>

# リピーターのリンク統計を理解する

<a id="ja-overview"></a>

## 概要

PCES ファームウェアを実行するリピーターは、いずれにせよ受信しているパケットから、隣接する各リピーターをどれだけ良好に受信できているかを測定します。中継されるすべての
flood には、そのコピーを送信したリピーターが記されており、無線機はそれが受信されたときの信号を報告します。リピーターは隣接ノードごとに
SNR の移動平均とばらつきを保持し、古い測定値は次第に減衰していきます。管理者用 CLI コマンド `linkstats` でその表を表示できます。測定によって電波が送信されることは
ありません。PCES サーバーはメッシュ経由で同じ表を読み取り、最適な経路を見つけます。 

完全な仕様はこちらにあります: [`link-stats_protocol_spec.md`](link-stats_protocol_spec.md)。

<a id="ja-1-check-it-is-on"></a>

## 1. 有効になっていることを確認する

リンク統計は**デフォルトで有効**です。

```
get pces.linkstats
> on
```

無効にするには (測定を行わず、PCES サーバーに応答せず、次の advert から advert のマーカービットがクリアされます)、
`set pces.linkstats off` を実行します。

<a id="ja-2-example-output"></a>

## 2. 出力例

管理者として (リモートまたは USB 経由で) ログインし、`linkstats` を送信します。例を示します (ここでの数値は
説明用です):

```
6 links: key SNR/sd dB, w=weight, age
F7C3 +9.5/1.2 w41 3m
44FC +4.0/2.1 w17 12m
6E? -3.5/1.8 w6 1h
A855 +1.0/3.4 w2 9h
more: linkstats 4
```

1 行目は、表に含まれる隣接ノードの数と各列の内容を示します。それ以降の各行が
1 つの隣接ノードで、測定量の多い順に並びます:

| フィールド | 例 | 意味 |
|---|---|---|
| key | `F7C3` | 隣接ノード: その公開鍵の先頭 2 バイト |
| key? | `6E?` | 現時点ではパケット経路内のハッシュでのみ知られている隣接ノード (セクション 4 を参照) |
| SNR | `+9.5` | そのノードのパケットがここに届くときの平均 SNR (dB) |
| sd | `1.2` | その SNR のばらつき (標準偏差) (dB) |
| w | `w41` | 重み: 平均値が基づいている直近のパケットのおおよその数 |
| age | `3m` | そのノードからの最後のパケット以降の経過時間 (`m` は分、`h` は時間、`d` は日) |

リモートの応答には約 4 つの隣接ノードが含まれます。まだ残りがある場合は、最後の行に
続きを表示するコマンドが示されます: `linkstats 4` で 5 番目以降が一覧表示されます。

つまり 1 行目は、このリピーターが F7C3 を平均 +9.5 dB で安定して (ばらつき 1.2 dB) 受信しており、
直近約 41 パケットに基づき、最後のパケットは 3 分前であることを示しています。

<a id="ja-3-what-the-numbers-tell-you"></a>

## 3. 数値からわかること

**デコード限界に対する SNR。** 重要なのは、使用している拡散率で無線機がまだデコードできる最低 SNR を、
SNR がどれだけ上回っているかです:

| SF | デコード可能な下限 |
|---|---|
| 5 | −2.5 dB |
| 6 | −5 dB |
| 7 | −7.5 dB |
| 8 | −10 dB |
| 9 | −12.5 dB |
| 10 | −15 dB |
| 11 | −17.5 dB |
| 12 | −20 dB |

SF7 では、+9.5 dB の F7C3 には 17 dB の余裕があります。−3.5 dB の 6E には 4 dB しかないため、わずかなフェージングでパケットが失われます。

- **ばらつき。** sd (標準偏差) が小さければ、リンクは安定しています。大きい場合は信号が変動しており (フェージング、
障害物、移動するノード)、平均値だけでは通信が成功する頻度を過大評価します。平均から
ばらつきを引いた値の方が、弱いときのより妥当な数値です: 例のノード A855 は +1.0 ± 3.4 dB で、しばしば約 −2.4 dB まで低下します。

- **重み。** パケットごとに 1 が加算され、重み全体は 48 時間ごとに半減します。重みが大きいことは直近のパケットが
多いことを意味します。重みが 1 または 2 ならパケット 1 つか 2 つであり、平均値やばらつきを信頼するには少なすぎます。

- **経過時間。** その隣接ノードを最後に受信してからの時間です。何日も受信されていない隣接ノードは重みが減衰し、
やがてその場所を新しいノードに譲ります。

- **一方向のみ。** この表は、隣接ノード → このリピーターの方向を測定します。逆方向は、
隣接ノードも PCES ファームウェアを実行していれば、そのノード自身の表にあります。PCES サーバーはこの 2 つを組み合わせます。

<a id="ja-4-which-neighbors-appear"></a>

## 4. どの隣接ノードが表示されるか

- **リピーターとルームサーバーのみ。** コンパニオンやセンサーが表示されることはありません: リピーターが受信している
  電話の公開リストは存在しません。
- 隣接ノードは、**中継された flood** (そのノードが転送したコピー)、**直接受信したそのノード自身の advert**
  (SNR のみ)、および通過する **TRACE** パケットから測定されます。
- **`key?` のエントリ。** パケット経路はリピーターを短いハッシュ (1〜3 バイト) でのみ示します。リピーターは、
  隣接ノード自身の advert を直接受信し、かつ他の隣接ノードがそのハッシュを共有していない場合に、それを隣接ノードの鍵に変換できます。
  それまでは、エントリはハッシュに `?` を付けて表示されます。
- **同じ隣接ノードが 2 回。** 1 つの隣接ノードが、送信者ごとの選択に応じて 1、2、または 3 バイトのハッシュで
  受信されることがあります。明らかに同一とわかるエントリは統合されます。2 つの隣接ノードが共有する短いハッシュは
  別々のままです。
- **隣接ノードは最大 32。** 表がいっぱいになると、新しい隣接ノードが重みの最も小さいノードと
  置き換わります。

<a id="ja-5-more-detail-over-usb"></a>

## 5. USB 経由での詳細表示

USB シリアルコンソールで入力すると、`linkstats` はすべての隣接ノードを、その RSSI とサンプル数とともに一覧表示します。
例 (説明用の数値):

```
link stats: 6 of 32, half-life 48h
F7C3    snr +9.5 sd 1.2 w 41 rssi -98 n 212 age 3m
44FC    snr +4.0 sd 2.1 w 17 rssi -109 n 64 age 12m
CF01    snr +6.0 sd 0.0 w 1 rssi 0 n 1 age 2h advert
```

| フィールド | 意味 |
|---|---|
| `6 of 32` | 表内の隣接ノード数と、保持できる最大数 |
| `half-life 48h` | 古いパケットが減衰する速さ: その重みは 48 時間ごとに半減します |
| `rssi` | 平均信号レベル (dBm) (0: まだなし。ここでは advert は RSSI を持ちません) |
| `n` | そのノードからこれまでにカウントされたパケット数 (重みは減衰しますが、これは減衰しません) |
| `advert` | 現時点ではそのノードの advert からのみ測定されています |

<a id="ja-6-troubleshooting"></a>

## 6. トラブルシューティング

| 表示 | 意味 / 対処 |
|---|---|
| `linkstats off (set pces.linkstats on)` | リンク統計が無効です: `set pces.linkstats on` |
| `0 links` | 再起動直後か、表がクリアされた直後です: 隣接ノードはそのパケット (中継された flood、そのノードの advert) が受信されるにつれて表示されます |
| 隣接ノードが `key?` のまま | 再起動以降、そのノード自身の advert が直接受信されていないか、別の隣接ノードがそのハッシュを共有しています |
| すべての重みが一斉に低下した | サンプル取得後に時計が進められた (または進んだ) ため、表全体が古くなりました。先に時計を設定するか、その後で `linkstats clear` を実行してください |
| 期待する隣接ノードが見当たらない | 直接受信されていないか、リピーターでもルームサーバーでもないか、またはより頻繁に受信される隣接ノードで表がいっぱいです |

表は RAM にのみ保持されます: 再起動すると空になります。手動で最初からやり直すには: `linkstats clear`。

<a id="ja-cli"></a>

## CLI

| コマンド | |
|---|---|
| `get pces.linkstats` / `set pces.linkstats on\|off` | リンク統計の有効/無効。デフォルトは**有効** |
| `linkstats [N]` | 表。測定量の多い順に、エントリ N から表示 (USB 経由ではより詳細) |
| `linkstats clear` | 表を空にする |

</details>

<a id="translation-zh"></a>

<details>
<summary><b>简体中文（机器翻译）</b></summary>

<a id="zh-understanding-link-statistics-on-a-repeater"></a>

# 理解中继器上的链路统计

<a id="zh-overview"></a>

## 概述

运行 PCES 固件的中继器会测量自己收听每个相邻中继器的效果，所用的都是它本来就会收到的数据包：每个被转发的 flood 都标明了发出该副本的中继器，而无线电会报告该包到达时的信号。中继器为每个邻居保存 SNR 的滑动平均值和离散程度，较早的测量会逐渐淡出。管理员 CLI 命令 `linkstats` 显示这张表。测量不会在空中发送任何内容。PCES 服务器通过 mesh 读取同一张表，以找出最佳路径。 

完整规范见此：[`link-stats_protocol_spec.md`](link-stats_protocol_spec.md)。

<a id="zh-1-check-it-is-on"></a>

## 1. 检查是否已开启

链路统计**默认开启**。

```
get pces.linkstats
> on
```

要关闭它（不再测量、不再应答 PCES 服务器，并从下一次 advert 起清除其 advert 标记位）：`set pces.linkstats off`。

<a id="zh-2-example-output"></a>

## 2. 输出示例

以管理员身份登录（远程或通过 USB），然后发送 `linkstats`。示例如下（此处数字仅作说明）：

```
6 links: key SNR/sd dB, w=weight, age
F7C3 +9.5/1.2 w41 3m
44FC +4.0/2.1 w17 12m
6E? -3.5/1.8 w6 1h
A855 +1.0/3.4 w2 9h
more: linkstats 4
```

第一行说明表中有多少个邻居以及各列的含义。其后每行是一个邻居，测量最多的排在最前：

| 字段 | 示例 | 含义 |
|---|---|---|
| key | `F7C3` | 该邻居：其公钥的前 2 个字节 |
| key? | `6E?` | 目前仅通过数据包路径中的哈希得知的邻居（见第 4 节） |
| SNR | `+9.5` | 其数据包到达此处时的平均 SNR，单位 dB |
| sd | `1.2` | 该 SNR 的离散程度（标准差），单位 dB |
| w | `w41` | 权重：平均值大约基于多少个近期数据包 |
| age | `3m` | 距离收到它最后一个数据包的时间（`m` 分钟，`h` 小时，`d` 天） |

一次远程应答大约包含 4 个邻居。若还有剩余，最后一行给出查看后续邻居的命令：`linkstats 4` 从第五个开始列出。

因此第一行表示：此中继器收听 F7C3 的平均 SNR 为 +9.5 dB，信号稳定（离散程度 1.2 dB），基于约 41 个近期数据包，最后一个在 3 分钟前。

<a id="zh-3-what-the-numbers-tell-you"></a>

## 3. 这些数字说明了什么

**SNR 与解码极限的比较。** 关键在于 SNR 比无线电在你的扩频因子下仍能解码的最低 SNR 高出多少：

| SF | 最低可解码 |
|---|---|
| 5 | −2.5 dB |
| 6 | −5 dB |
| 7 | −7.5 dB |
| 8 | −10 dB |
| 9 | −12.5 dB |
| 10 | −15 dB |
| 11 | −17.5 dB |
| 12 | −20 dB |

在 SF7 下，+9.5 dB 的 F7C3 有 17 dB 余量；−3.5 dB 的 6E 只有 4 dB，因此稍有衰落就会丢包。

- **离散程度。** sd（标准差）小表示链路稳定。sd 大表示信号起伏不定（衰落、遮挡、节点移动），仅看平均值会高估数据包能够送达的频率。平均值减去离散程度更能公正地反映信号较弱的时刻：示例节点 A855 为 +1.0 ± 3.4 dB，经常降到约 −2.4 dB。

- **权重。** 每个数据包加 1，整个权重每 48 小时减半。权重高表示近期数据包多；权重为 1 或 2 就是一两个数据包，太少，不足以信任其平均值或离散程度。

- **时长。** 距离上次收听到该邻居已经过了多久。数天未收听到的邻居权重会逐渐衰减，最终把位置让给新的邻居。

- **仅单一方向。** 这张表测量的是邻居 → 此中继器这一方向。另一方向在邻居自己的表中（如果它也运行 PCES 固件）；PCES 服务器会将两者结合起来。

<a id="zh-4-which-neighbors-appear"></a>

## 4. 哪些邻居会出现

- **仅限中继器和房间服务器。** 伴侣设备和传感器永远不会列出：不存在一个中继器所收听到的手机的公开列表。
- 邻居的测量来源包括：**被转发的 flood**（它转发出的副本）、**直接收听到的它自己的 advert**（仅 SNR），以及途经的 **TRACE** 数据包。
- **`key?` 条目。** 数据包路径只用一个短哈希（1 到 3 个字节）来标明中继器。一旦中继器直接收听到该邻居自己的 advert，且没有其他邻居共用该哈希，就能把它转换为该邻居的公钥。在此之前，该条目显示为哈希加 `?`。
- **同一个邻居出现两次。** 同一个邻居可能以 1、2 或 3 字节的哈希被收听到，取决于各发送方的选择。明显属于同一邻居的条目会被合并；两个邻居共用的短哈希则保持分开。
- **最多 32 个邻居。** 表满时，新邻居会替换权重最低的那个。

<a id="zh-5-more-detail-over-usb"></a>

## 5. 通过 USB 查看更多细节

在 USB 串口控制台中输入 `linkstats`，会列出每个邻居及其 RSSI 和样本数。例如（数字仅作说明）：

```
link stats: 6 of 32, half-life 48h
F7C3    snr +9.5 sd 1.2 w 41 rssi -98 n 212 age 3m
44FC    snr +4.0 sd 2.1 w 17 rssi -109 n 64 age 12m
CF01    snr +6.0 sd 0.0 w 1 rssi 0 n 1 age 2h advert
```

| 字段 | 含义 |
|---|---|
| `6 of 32` | 表中的邻居数，以及最多可保存的数量 |
| `half-life 48h` | 旧数据包淡出的速度：其权重每 48 小时减半 |
| `rssi` | 平均信号电平，单位 dBm（0：尚无数据；此处 advert 不带 RSSI） |
| `n` | 累计统计到的来自它的数据包数（权重会衰减，此数不会） |
| `advert` | 目前仅根据其 advert 测量 |

<a id="zh-6-troubleshooting"></a>

## 6. 故障排除

| 你看到的 | 含义 / 应对方法 |
|---|---|
| `linkstats off (set pces.linkstats on)` | 链路统计已关闭：`set pces.linkstats on` |
| `0 links` | 刚刚重启，或表刚被清空：随着收听到邻居的数据包（被转发的 flood、它们的 advert），邻居会陆续出现 |
| 某个邻居一直显示 `key?` | 自重启以来尚未直接收听到它自己的 advert，或另一个邻居与它共用哈希 |
| 所有权重同时下降 | 在采样之后时钟被向前设置（或跳变），使整张表老化。请先设置时钟，或事后执行 `linkstats clear` |
| 预期的某个邻居不见了 | 没有直接收听到它，或它不是中继器或房间服务器，或表已被收听更频繁的邻居占满 |

这张表只保存在 RAM 中：重启会将其清空。如需手动重新开始：`linkstats clear`。

<a id="zh-cli"></a>

## CLI

| 命令 | |
|---|---|
| `get pces.linkstats` / `set pces.linkstats on\|off` | 开启或关闭链路统计。默认**开启** |
| `linkstats [N]` | 这张表，测量最多的排在最前，从第 N 条开始（通过 USB 可看到更多细节） |
| `linkstats clear` | 清空这张表 |

</details>
