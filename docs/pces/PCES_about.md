# Path Computation Element Service (PCES)

🌐 [Español](#translation-es) · [Français](#translation-fr) · [Deutsch](#translation-de) · [日本語](#translation-ja) · [简体中文](#translation-zh) (machine translations, at the end of this page)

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

<!-- translations -->
<!-- Machine translations of the English above, last run at 4c90a244 by tools/release/translate_docs.py. Edit the English, not these. -->

---

<a id="translations"></a>

## Translations

<a id="translation-es"></a>

<details>
<summary><b>Español (traducción automática)</b></summary>

<a id="es-path-computation-element-service-pces"></a>

# Servicio de Elemento de Cómputo de Rutas (PCES)

PCES calcula rutas bajo petición a partir de una base de datos de métricas de enlace medidas, siguiendo la
arquitectura Path Computation Element del IETF (RFC 4655). Commsol es una implementación de PCES del lado del servidor,
desarrollada por Michael Spenard. Más abajo, "la estación PCES" significa la estación MeshCore que lo aloja.

MeshCore enruta desde el emisor, y sus enlaces no llevan ninguna métrica. Los repetidores no tienen tablas de enrutamiento. PCES
añade una métrica (0–100) para cada enlace, por dirección, calculada a partir del SNR medido en el extremo
receptor. Los clientes le piden una **Mejor ruta** y usan la respuesta como ruta de un contacto.

De forma opcional, y esta es la razón del firmware PCES, los repetidores también pueden informar de los enlaces que oyen
y de su carga de canal. Con eso, una Mejor ruta puede evitar los repetidores sobrecargados.

Esto aporta tres aspectos importantes a una malla como bien público: 
1. Da a los operadores de la malla puntuaciones numéricas sobre lo bien que funcionan los distintos repetidores
2. Reduce los paquetes flood
3. Mejora las tasas de éxito de transmisión y de Ack para los clientes

Formatos de paquete y códigos de bits: [PCES_protocol_spec.md](PCES_protocol_spec.md).

<a id="es-data-collection"></a>

## Recogida de datos

1. **Trazas escuchadas:** cada salto de un TRACE añade el SNR con el que lo recibió. La estación PCES
   está a la escucha de ellas.
2. **Trazas iniciadas:** trazas que envía la propia estación PCES. Un enlace cuenta como máximo una vez por hora por
   ruta trazada, así que las trazas frecuentes no pueden inflarlo.
3. **Trazas de Beacon:** trazas que comunican observadores a través del servicio de agregación Beacon (opcional).
4. **Vecinos directos:** cada paquete que la estación oye directamente de un repetidor mide ese enlace.
5. **Tablas de vecinos:** obtenidas de los repetidores (opcional).
6. **Repetidores con firmware PCES:** cada uno mide sus propios enlaces y su carga de canal y responde a una pequeña
   petición sobre ellos.

<a id="es-metric-per-direction"></a>

## Métrica, por dirección

1. **Ponderación por antigüedad:** `w = 0.5^(age / 48 h)`. La media ponderada `avg` y la desviación estándar `σ`
   siguen a las lecturas recientes; `w_n = Σw` es el recuento ponderado.
2. **Margen:** `margin = avg − σ − limit`, con el límite de decodificación `limit = −2.5 × (SF − 4)` (SF7:
   −7.5 dB) en el factor de ensanchamiento propio de la estación.
3. **Calidad:** `q = min(1, max(0, margin / 15 dB))`.
4. **Confianza:** `c = w_n / (w_n + 3)`. Tres mediciones recientes dan la mitad de la puntuación.
5. **metric = round(100 × q × c)**

Un enlace puntúa según su **dirección más débil**. Una dirección sin ninguna medición durante la **antigüedad de caducidad**
(48 h por defecto; un ajuste del servidor de 1, 2, 3 o 7 días) está **caducada**.

<a id="es-best-path"></a>

## Mejor ruta

1. La Mejor ruta es aquella cuyo **tramo más débil puntúa más alto**.
2. Entre iguales, gana la que tiene menos saltos. Una ruta tiene como máximo 8 saltos.
3. La estación PCES es siempre solo un extremo, nunca un relé: que repita o no depende de su modo.
4. **Primero los enlaces recientes:** primero se buscan los enlaces no caducados. Una ruta con un tramo caducado se da solo
   cuando no existe ninguna otra, y la respuesta lo indica.

Dos tipos:

- **De ida:** cada tramo se puntúa en la dirección recorrida; una dirección medida solo en sentido contrario
  la sustituye. Es la mejor ruta de ida, pero su inversa no está comprobada.
- **De ida y vuelta:** solo enlaces medidos en ambas direcciones, cada tramo puntuado por su dirección más débil.
  Su inversa se puede enviar con seguridad al extremo lejano como su ruta de vuelta (para "sembrarla").

<a id="es-finding-pces"></a>

## Encontrar PCES

Los nodos PCES marcan sus adverts con un código en el campo feature 1 del advert, `0xC5xx`. El byte bajo
indica lo que ofrecen (servidor PCES, estadísticas de enlace, carga de canal). El firmware de serie ignora el campo. El
marcador es una pista sobre dónde preguntar, no una credencial.

<a id="es-failure-and-trust"></a>

## Fallos y confianza

PCES solo da consejos. Los repetidores reenvían según las reglas de serie y nunca lo consultan, y solo puede cambiar
una ruta en un cliente que se lo pregunte.

**Si se pierde un servidor PCES**, los clientes vuelven a MeshCore de serie. Una ruta que dio antes es
simplemente la ruta guardada del contacto: si se rompe, se aplica la reparación habitual del cliente (envíos directos
fallidos y luego un flood). Perder PCES cuesta su ventaja, no el alcance. No hay un único
coordinador: cualquier estación puede ejecutar PCES, cada una mide por sí misma y los clientes eligen entre los
servidores que oyen.

**Si un servidor PCES está comprometido o lo gestiona alguien malintencionado**, puede enrutar mal a los clientes que le
preguntan: a través de un relé que descarta o vigila el tráfico (el contenido de los mensajes sigue cifrado de extremo a extremo),
o por desvíos largos que desperdician tiempo de aire. El daño es limitado:

- Una ruta que no entrega se repara como se indica arriba. Un cliente también puede probar una ruta antes de
  conservarla (una respuesta del destino) y volver a poner su ruta anterior si la prueba falla.
- El servidor informa de los números que comprueba un cliente (SNR, métrica, antigüedad de los datos), así que esas comprobaciones
  protegen contra datos débiles, no contra un servidor que miente.
- Los datos de un servidor provienen de su propia radio. Queda una vía de entrada: cada relé escribe su propio SNR
  en un TRACE, así que un repetidor hostil podría exagerar sus enlaces para atraer rutas a través de sí mismo.

Trabajo pendiente, del lado del cliente:

- Confiar solo en los servidores PCES que eligió el usuario (fijados por clave), no en cualquier nodo con el marcador.
- Comprobar cada ruta con la propia visión del cliente: relés de los que ha oído hablar y un número de saltos
  cercano al de sus propias rutas flood.
- Cuando se oigan dos servidores, preferir las rutas en las que ambos coincidan.
- Señalar los enlaces cuyo SNR informado no coincida con lo que la propia estación oye.

Los números aquí son los valores por defecto de Commsol a fecha de 2026-11-30. Copia maestra: el repositorio de Commsol.

</details>

<a id="translation-fr"></a>

<details>
<summary><b>Français (traduction automatique)</b></summary>

<a id="fr-path-computation-element-service-pces"></a>

# Service de calcul de chemins (PCES)

PCES calcule des chemins à la demande à partir d'une base de métriques de liaison mesurées, d'après
l'architecture Path Computation Element de l'IETF (RFC 4655). Commsol est une implémentation côté serveur
de PCES, développée par Michael Spenard. « La station PCES » désigne ci-dessous la station MeshCore qui l'héberge.

MeshCore route depuis l'émetteur, et ses liaisons ne portent aucune métrique. Les répéteurs ne tiennent aucune table de routage. PCES
ajoute une métrique (0–100) pour chaque liaison, par sens, calculée à partir du SNR mesuré à l'extrémité
réceptrice. Les clients lui demandent un **meilleur chemin** et utilisent la réponse comme route d'un contact.

En option, et c'est la raison d'être du firmware PCES, les répéteurs peuvent aussi signaler les liaisons qu'ils entendent
et la charge de leur canal. Grâce à cela, un meilleur chemin peut éviter les répéteurs surchargés.

Cela apporte trois avantages importants à un maillage en tant que bien public : 
1. Il fournit aux opérateurs du maillage des scores chiffrés sur le bon fonctionnement des différents répéteurs
2. Il réduit les paquets flood
3. Il améliore les taux de réussite des transmissions et des Ack pour les clients

Formats de paquets et codes binaires : [PCES_protocol_spec.md](PCES_protocol_spec.md).

<a id="fr-data-collection"></a>

## Collecte des données

1. **Traces entendues :** chaque saut d'une TRACE ajoute le SNR avec lequel il l'a reçue. La station PCES
   les écoute.
2. **Traces émises :** traces que la station PCES envoie elle-même. Une liaison compte au plus une fois par heure par
   route tracée, de sorte que des traces fréquentes ne peuvent pas la gonfler.
3. **Traces Beacon :** traces signalées par des observateurs via le service d'agrégation Beacon (en option).
4. **Voisins directs :** chaque paquet que la station entend directement d'un répéteur mesure cette liaison.
5. **Tables de voisins :** récupérées auprès des répéteurs (en option).
6. **Répéteurs à firmware PCES :** chacun mesure ses propres liaisons et la charge de son canal, et répond à une petite
   requête pour les fournir.

<a id="fr-metric-per-direction"></a>

## Métrique, par sens

1. **Pondération par l'âge :** `w = 0.5^(age / 48 h)`. La moyenne pondérée `avg` et l'écart type `σ`
   suivent les mesures récentes ; `w_n = Σw` est le nombre pondéré.
2. **Marge :** `margin = avg − σ − limit`, avec la limite de décodage `limit = −2.5 × (SF − 4)` (SF7 :
   −7,5 dB) au facteur d'étalement propre à la station.
3. **Qualité :** `q = min(1, max(0, margin / 15 dB))`.
4. **Confiance :** `c = w_n / (w_n + 3)`. Trois mesures récentes donnent la moitié des points.
5. **metric = round(100 × q × c)**

Une liaison prend le score de son **sens le plus faible**. Un sens sans mesure depuis l'**âge de péremption**
(48 h par défaut ; réglage serveur de 1, 2, 3 ou 7 jours) est **périmé**.

<a id="fr-best-path"></a>

## Meilleur chemin

1. Le meilleur chemin est celui dont le **tronçon le plus faible a le score le plus élevé**.
2. À égalité, le moins de sauts l'emporte. Un chemin compte au plus 8 sauts.
3. La station PCES n'est jamais qu'une extrémité, jamais un relais : qu'elle répète ou non dépend de son mode.
4. **Liaisons récentes d'abord :** les liaisons non périmées sont explorées en premier. Un chemin avec un tronçon périmé n'est donné
   que s'il n'en existe aucun autre, et la réponse le signale.

Deux types :

- **Aller simple :** chaque tronçon est évalué dans le sens parcouru ; un sens mesuré seulement dans l'autre sens
  le remplace. La meilleure route à l'aller, mais son inverse n'est pas vérifié.
- **Deux sens :** uniquement des liaisons mesurées dans les deux sens, chaque tronçon évalué selon son sens le plus faible.
  Son inverse peut être envoyé sans risque à l'extrémité distante comme route de retour (pour l'« amorcer »).

<a id="fr-finding-pces"></a>

## Trouver PCES

Les nœuds PCES marquent leurs adverts d'un code dans le champ feature 1 de l'advert, `0xC5xx`. L'octet de poids faible
indique ce qu'ils offrent (serveur PCES, statistiques de liaison, charge du canal). Le firmware d'origine ignore ce champ. Le
marqueur indique où demander ; ce n'est pas un justificatif d'identité.

<a id="fr-failure-and-trust"></a>

## Défaillance et confiance

PCES ne fait que conseiller. Les répéteurs relaient selon les règles d'origine et ne le consultent jamais, et il ne peut modifier
une route que sur un client qui l'interroge.

**Si un serveur PCES est perdu**, les clients reviennent au MeshCore d'origine. Une route qu'il a donnée auparavant n'est
que le chemin enregistré du contact : si elle se rompt, la réparation habituelle du client s'applique (envois directs
en échec, puis un flood). Perdre PCES coûte son avantage, pas la portée. Il n'y a pas de
coordinateur unique : n'importe quelle station peut faire tourner PCES, chacune mesure pour elle-même, et les clients choisissent parmi les
serveurs qu'ils entendent.

**Si un serveur PCES est compromis ou exploité par un acteur malveillant**, il peut mal router les clients qui
l'interrogent : par un relais qui abandonne ou surveille le trafic (le contenu des messages reste chiffré de bout en bout),
ou par de longs détours qui gaspillent du temps d'antenne. Les dégâts sont limités :

- Une route qui n'achemine pas est réparée comme ci-dessus. Un client peut aussi tester une route avant
  de la conserver (une réponse de la cible) et remettre son ancienne route si le test échoue.
- Le serveur fournit les chiffres qu'un client vérifie (SNR, métrique, âge des données), si bien que ces vérifications
  protègent contre des données faibles, pas contre un serveur menteur.
- Les données d'un serveur proviennent de sa propre radio. Une porte d'entrée subsiste : chaque relais inscrit son propre SNR
  dans une TRACE, de sorte qu'un répéteur hostile pourrait surévaluer ses liaisons pour attirer les routes à travers lui.

Travaux en cours, côté client :

- Ne faire confiance qu'aux serveurs PCES choisis par l'utilisateur (épinglés par clé), pas à n'importe quel nœud portant le marqueur.
- Vérifier chaque route par rapport à la vue propre du client : des relais dont il a entendu parler, et un nombre de sauts
  proche de celui de ses propres chemins flood.
- Là où deux serveurs sont entendus, préférer les routes sur lesquelles ils s'accordent.
- Signaler les liaisons dont le SNR rapporté ne concorde pas avec ce que la station entend elle-même.

Les chiffres ci-dessus sont les valeurs par défaut de Commsol au 30/11/2026. Copie de référence : le dépôt Commsol.

</details>

<a id="translation-de"></a>

<details>
<summary><b>Deutsch (maschinelle Übersetzung)</b></summary>

<a id="de-path-computation-element-service-pces"></a>

# Path Computation Element Service (PCES)

PCES berechnet Pfade auf Anfrage aus einer Datenbank gemessener Link-Metriken, nach der Path
Computation Element-Architektur der IETF (RFC 4655). Commsol ist eine serverseitige Implementierung von PCES,
entwickelt von Michael Spenard. „Die PCES-Station“ meint im Folgenden die MeshCore-Station, auf der sie läuft.

MeshCore routet vom Sender aus, und seine Links tragen keine Metrik. Repeater haben keine Routing-Tabellen. PCES
ergänzt eine Metrik (0–100) für jeden Link, je Richtung, berechnet aus dem SNR, der am empfangenden
Ende gemessen wird. Clients fragen es nach einem **Best Path** und verwenden die Antwort als Route eines Kontakts.

Optional, und das ist der Grund für die PCES-Firmware, können Repeater auch die Links melden, die sie hören,
sowie ihre Kanalauslastung. Damit kann ein Best Path überlastete Repeater meiden.

Das bringt einem Mesh als Gemeingut drei wichtige Vorteile: 
1. Mesh-Betreiber bekommen numerische Bewertungen dafür, wie gut verschiedene Repeater arbeiten
2. Weniger Flood-Pakete
3. Höhere Übertragungs- und Ack-Erfolgsraten für Clients

Paketformate und Bitcodes: [PCES_protocol_spec.md](PCES_protocol_spec.md).

<a id="de-data-collection"></a>

## Datenerfassung

1. **Mitgehörte Traces:** Jeder Hop eines TRACE hängt den SNR an, mit dem er ihn empfangen hat. Die PCES-Station
   hört auf sie.
2. **Selbst gestartete Traces:** Traces, die die PCES-Station selbst sendet. Ein Link zählt höchstens einmal pro Stunde je
   getracter Route, damit häufige Traces ihn nicht aufblähen können.
3. **Beacon-Traces:** Traces, die Beobachter über den Aggregationsdienst Beacon melden (optional).
4. **Direkte Nachbarn:** Jedes Paket, das die Station direkt von einem Repeater hört, misst diesen Link.
5. **Nachbartabellen:** von Repeatern abgerufen (optional).
6. **Repeater mit PCES-Firmware:** Jeder misst seine eigenen Links und seine Kanalauslastung und beantwortet eine kleine
   Anfrage danach.

<a id="de-metric-per-direction"></a>

## Metrik, je Richtung

1. **Altersgewichtung:** `w = 0.5^(age / 48 h)`. Der gewichtete Mittelwert `avg` und die Standardabweichung `σ`
   folgen den jüngsten Messwerten; `w_n = Σw` ist die gewichtete Anzahl.
2. **Reserve:** `margin = avg − σ − limit`, mit der Dekodiergrenze `limit = −2.5 × (SF − 4)` (SF7:
   −7.5 dB) beim eigenen Spreading Factor der Station.
3. **Qualität:** `q = min(1, max(0, margin / 15 dB))`.
4. **Konfidenz:** `c = w_n / (w_n + 3)`. Drei frische Messungen ergeben die halbe Punktzahl.
5. **metric = round(100 × q × c)**

Ein Link wird nach seiner **schwächeren Richtung** bewertet. Eine Richtung ohne Messung während des **Veraltungsalters**
(standardmäßig 48 h; als Server-Einstellung 1, 2, 3 oder 7 Tage) ist **veraltet**.

<a id="de-best-path"></a>

## Best Path

1. Der Best Path ist derjenige, dessen **schwächster Abschnitt am höchsten bewertet ist**.
2. Bei Gleichstand gewinnt der mit den wenigsten Hops. Ein Pfad hat höchstens 8 Hops.
3. Die PCES-Station ist immer nur ein Endpunkt, nie ein Relay: Ob sie weiterleitet, hängt von ihrem Modus ab.
4. **Frische Links zuerst:** Nicht veraltete Links werden zuerst durchsucht. Ein Pfad mit einem veralteten Abschnitt wird nur
   ausgegeben, wenn es keinen anderen gibt, und die Antwort sagt das.

Zwei Arten:

- **Eine Richtung:** Jeder Abschnitt wird in der Laufrichtung bewertet; eine nur in der Gegenrichtung gemessene Richtung
  springt ein. Die bessere Route hin, aber ihre Umkehrung ist ungeprüft.
- **Beide Richtungen:** Nur Links, die in beiden Richtungen gemessen sind, jeder Abschnitt nach seiner schwächeren Richtung bewertet.
  Ihre Umkehrung kann sicher an das ferne Ende als dessen Rückroute geschickt werden (um es zu „seeden“).

<a id="de-finding-pces"></a>

## PCES finden

PCES-Nodes kennzeichnen ihre Adverts mit einem Code im Feld feature 1 des Adverts, `0xC5xx`. Das niedrige Byte
sagt, was sie anbieten (PCES-Server, Link-Statistiken, Kanalauslastung). Standard-Firmware ignoriert das Feld. Die
Markierung ist ein Hinweis, wo man fragen kann, kein Berechtigungsnachweis.

<a id="de-failure-and-trust"></a>

## Ausfall und Vertrauen

PCES gibt nur Ratschläge. Repeater leiten nach den Standardregeln weiter und fragen es nie, und es kann
eine Route nur bei einem Client ändern, der es fragt.

**Wenn ein PCES-Server ausfällt**, fallen Clients auf Standard-MeshCore zurück. Eine Route, die er früher geliefert hat, ist
einfach der gespeicherte Pfad des Kontakts: Bricht er, greift die übliche Reparatur des Clients (fehlgeschlagene direkte
Sendungen, dann ein Flood). Der Verlust von PCES kostet dessen Vorteil, nicht die Reichweite. Es gibt keinen zentralen
Koordinator: Jede Station kann PCES betreiben, jede misst für sich selbst, und Clients wählen zwischen den
Servern, die sie hören.

**Wenn ein PCES-Server kompromittiert ist oder von einem böswilligen Akteur betrieben wird**, kann er die Clients, die ihn fragen,
fehlleiten: über ein Relay, das Verkehr verwirft oder mitliest (Nachrichteninhalte bleiben Ende-zu-Ende-verschlüsselt),
oder über lange Umwege, die Sendezeit verschwenden. Der Schaden ist begrenzt:

- Eine Route, die nicht zustellt, wird wie oben repariert. Ein Client kann eine Route auch testen, bevor er sie
  behält (eine Antwort vom Ziel), und seine alte Route zurücksetzen, wenn der Test fehlschlägt.
- Der Server meldet die Zahlen, die ein Client prüft (SNR, Metrik, Alter der Daten), daher schützen diese Prüfungen
  vor schwachen Daten, nicht vor einem lügenden Server.
- Die Daten eines Servers stammen von seinem eigenen Funkgerät. Ein Einfallstor bleibt: Jedes Relay schreibt seinen eigenen SNR
  in einen TRACE, also könnte ein feindlicher Repeater seine Links übertreiben, um Routen über sich selbst zu ziehen.

Offene Arbeit, auf der Client-Seite:

- Nur PCES-Servern vertrauen, die der Nutzer gewählt hat (per Schlüssel festgelegt), nicht jedem Node mit der Markierung.
- Jede Route mit der eigenen Sicht des Clients abgleichen: Relays, von denen er gehört hat, und eine Hop-Anzahl
  nahe an seinen eigenen Flood-Pfaden.
- Wo zwei Server zu hören sind, Routen bevorzugen, bei denen beide übereinstimmen.
- Links markieren, deren gemeldeter SNR nicht zu dem passt, was die Station selbst hört.

Die Zahlen hier sind die Standardwerte von Commsol mit Stand 2026-11-30. Masterkopie: das Commsol-Repository.

</details>

<a id="translation-ja"></a>

<details>
<summary><b>日本語（機械翻訳）</b></summary>

<a id="ja-path-computation-element-service-pces"></a>

# 経路計算エレメントサービス (PCES)

PCES は、IETF の Path Computation Element アーキテクチャ (RFC 4655) にならい、測定済みリンクメトリックの
データベースから要求に応じて経路を計算します。Commsol は PCES のサーバー側実装で、
Michael Spenard が開発しました。以下で「PCES ステーション」とは、それをホストする MeshCore ステーションを指します。

MeshCore は送信元で経路を決め、そのリンクにはメトリックがありません。リピーターはルーティングテーブルを持ちません。PCES
は、受信側で測定された SNR から計算したメトリック (0–100) を、各リンクの方向ごとに
追加します。クライアントは PCES に **Best Path** を問い合わせ、その回答をコンタクトの経路として使います。

オプションとして、リピーターは自分が受信しているリンクとチャネル負荷を報告することもでき、これが PCES ファームウェアの存在理由です。
それらがあれば、Best Path は過負荷のリピーターを避けることができます。

これは、公共財としてのメッシュに次の 3 つの重要な利点をもたらします: 
1. 各リピーターの調子を数値スコアでメッシュ運用者に示します
2. flood パケットを減らします
3. クライアントの送信と Ack の成功率を高めます

パケット形式とビットコード: [PCES_protocol_spec.md](PCES_protocol_spec.md)。

<a id="ja-data-collection"></a>

## データ収集

1. **傍受したトレース:** TRACE の各ホップは、それを受信したときの SNR を追記します。PCES ステーションは
   それらを受信します。
2. **自局発のトレース:** PCES ステーション自身が送信するトレースです。1 つのリンクは、トレースした経路ごとに
   1 時間に最大 1 回しか数えられないため、頻繁なトレースで水増しされることはありません。
3. **Beacon トレース:** 集約サービス Beacon を通じてオブザーバーが報告したトレースです (オプション)。
4. **直接の隣接局:** ステーションがリピーターから直接受信するすべてのパケットが、そのリンクを測定します。
5. **隣接テーブル:** リピーターから取得します (オプション)。
6. **PCES ファームウェアのリピーター:** 各リピーターが自分のリンクとチャネル負荷を測定し、それを求める小さな
   リクエストに応答します。

<a id="ja-metric-per-direction"></a>

## メトリック (方向ごと)

1. **経過時間による重み付け:** `w = 0.5^(age / 48 h)`。重み付き平均 `avg` と標準偏差 `σ`
   は最近の測定値に追従します。`w_n = Σw` は重み付きの件数です。
2. **マージン:** `margin = avg − σ − limit`。復調限界 `limit = −2.5 × (SF − 4)` (SF7:
   −7.5 dB) は、ステーション自身の拡散率で求めます。
3. **品質:** `q = min(1, max(0, margin / 15 dB))`。
4. **信頼度:** `c = w_n / (w_n + 3)`。新しい測定が 3 件あれば半分の評価になります。
5. **metric = round(100 × q × c)**

リンクのスコアは**弱い方の方向**のスコアです。**stale 期間**
(既定では 48 時間。サーバー設定で 1、2、3、7 日を選べます) のあいだ測定のない方向は **stale** です。

<a id="ja-best-path"></a>

## Best Path

1. Best Path は、**最も弱い区間のスコアが最も高い**経路です。
2. 同点の場合はホップ数の最も少ない経路を選びます。経路は最大 8 ホップです。
3. PCES ステーションは常に端点であり、中継局にはなりません。中継するかどうかはそのモードによります。
4. **新しいリンクを優先:** stale でないリンクを先に探索します。stale な区間を含む経路は、ほかに経路が
   ないときにだけ返され、その旨が応答に示されます。

2 種類あります:

- **片方向:** 各区間を進行方向でスコア付けします。逆方向しか測定されていない方向は、その測定で
  代用します。行きの経路としてはより良いものですが、その逆経路は確認されていません。
- **双方向:** 両方向で測定されたリンクだけを使い、各区間を弱い方の方向でスコア付けします。
  その逆経路は、遠端に帰りの経路として送っても (「シード」しても) 安全です。

<a id="ja-finding-pces"></a>

## PCES の発見

PCES ノードは、advert の feature 1 フィールドにコード `0xC5xx` を入れて advert に印を付けます。下位バイトは
提供する機能 (PCES サーバー、リンク統計、チャネル負荷) を示します。標準ファームウェアはこのフィールドを無視します。
この印はどこに問い合わせればよいかのヒントであり、資格証明ではありません。

<a id="ja-failure-and-trust"></a>

## 障害と信頼

PCES は助言を与えるだけです。リピーターは標準のルールで転送し、PCES を参照することはありません。また PCES が
経路を変更できるのは、PCES に問い合わせたクライアントの経路だけです。

**PCES サーバーが失われた場合**、クライアントは標準の MeshCore に戻ります。以前に PCES が返した経路は
コンタクトに保存された経路にすぎず、それが切れた場合はクライアントの通常の修復が働きます (direct 送信の
失敗、続いて flood)。PCES を失って失うのはその利点であり、到達範囲ではありません。単一の
調整役はありません。どのステーションでも PCES を運用でき、各ステーションが自分で測定し、クライアントは
受信できるサーバーの中から選びます。

**PCES サーバーが侵害された場合、または悪意ある者が運用している場合**、そのサーバーは問い合わせた
クライアントを誤った経路に導く可能性があります。トラフィックを破棄または監視する中継局を経由させる (メッセージ内容はエンドツーエンドで暗号化されたままです)、
あるいはエアタイムを浪費する長い迂回路を通す、といったものです。被害は限られます:

- 届かない経路は上記のとおり修復されます。クライアントは経路を保持する前にテストし (宛先からの
  応答)、テストに失敗すれば以前の経路に戻すこともできます。
- クライアントが確認する数値 (SNR、メトリック、データの経過時間) はサーバーが報告するものなので、
  それらの確認は弱いデータに対する防御にはなっても、嘘をつくサーバーに対する防御にはなりません。
- サーバーのデータはそのサーバー自身の無線から得られます。それでも 1 つの入り口が残ります。各中継局は自分の SNR
  を TRACE に書き込むため、敵対的なリピーターは自分のリンクを過大に申告して、経路を自分に引き寄せることができます。

クライアント側の今後の課題:

- ユーザーが選んだ (鍵で固定した) PCES サーバーだけを信頼し、印を付けた任意のノードは信頼しない。
- 各経路をクライアント自身の視点と照合する: 聞いたことのある中継局か、ホップ数が自分の
  flood 経路に近いか。
- 2 つのサーバーを受信できる場合は、両方が一致する経路を優先する。
- 報告された SNR がステーション自身の受信と食い違うリンクに印を付ける。

ここに示した数値は 2026-11-30 時点の Commsol の既定値です。原本: Commsol リポジトリ。

</details>

<a id="translation-zh"></a>

<details>
<summary><b>简体中文（机器翻译）</b></summary>

<a id="zh-path-computation-element-service-pces"></a>

# 路径计算单元服务（PCES）

PCES 参照 IETF 的路径计算单元（Path Computation Element）架构（RFC 4655），根据实测链路度量值的数据库，按请求计算路径。Commsol 是 PCES 的服务器端实现，
由 Michael Spenard 开发。下文的“PCES 站”指承载它的 MeshCore 站点。

MeshCore 由发送方决定路由，其链路不带度量值。中继器不保存路由表。PCES
为每条链路按方向增加一个度量值（0–100），由接收端测得的 SNR 计算得出。客户端向它请求**最佳路径**，并把答复用作联系人的路由。

作为可选功能（这也是 PCES 固件存在的原因），中继器还可以报告自己听到的链路
及其信道负载。有了这些数据，最佳路径可以避开过载的中继器。

这为作为公共资源的网状网络带来三个重要方面： 
1. 为网状网络运维人员提供各中继器运行状况的数值评分
2. 减少 flood 数据包
3. 提高客户端的传输成功率和 Ack 成功率

数据包格式和位编码：[PCES_protocol_spec.md](PCES_protocol_spec.md)。

<a id="zh-data-collection"></a>

## 数据采集

1. **侦听到的 trace：**TRACE 的每一跳都会附加它接收时的 SNR。PCES 站
   侦听这些 TRACE。
2. **发起的 trace：**PCES 站自己发送的 trace。对每条被 trace 的路由，一条链路每小时最多计一次，
   因此频繁的 trace 无法虚增其权重。
3. **Beacon trace：**观测者通过聚合服务 Beacon 报告的 trace（可选）。
4. **直接邻居：**站点直接从某个中继器听到的每个数据包，都是对该链路的一次测量。
5. **邻居表：**从中继器获取（可选）。
6. **PCES 固件中继器：**各自测量自己的链路和信道负载，并应答一个小型
   请求来提供这些数据。

<a id="zh-metric-per-direction"></a>

## 度量值（按方向）

1. **时间加权：**`w = 0.5^(age / 48 h)`。加权均值 `avg` 和标准差 `σ`
   跟随最近的读数；`w_n = Σw` 为加权计数。
2. **余量：**`margin = avg − σ − limit`，其中解码极限 `limit = −2.5 × (SF − 4)`（SF7：
   −7.5 dB），按站点自身的扩频因子计算。
3. **质量：**`q = min(1, max(0, margin / 15 dB))`。
4. **置信度：**`c = w_n / (w_n + 3)`。三次新近测量得一半分数。
5. **metric = round(100 × q × c)**

一条链路按其**较弱方向**评分。某个方向在**过期时限**内
（默认 48 h；服务器设置可选 1、2、3 或 7 天）没有任何测量时，即为**过期**。

<a id="zh-best-path"></a>

## 最佳路径

1. 最佳路径是**最弱一段得分最高**的路径。
2. 得分相同时，跳数最少者胜出。一条路径最多 8 跳。
3. PCES 站只会作为端点，绝不作为中继：它是否转发取决于其模式。
4. **新鲜链路优先：**先搜索未过期的链路。只有在不存在其他路径时，才会给出含过期段的路径，
   并且响应中会注明这一点。

分两种：

- **单向：**每一段按行进方向评分；某方向只在反方向测量过时，
  以反方向的数据代替。出去的路由更好，但其反向未经检验。
- **双向：**只使用两个方向都测量过的链路，每一段按其较弱方向评分。
  其反向可以安全地发给远端，作为远端的回程路由（即“播种”给它）。

<a id="zh-finding-pces"></a>

## 查找 PCES

PCES 节点在 advert 的 feature 1 字段中用一个代码 `0xC5xx` 标记自己的 advert。低字节
说明它们提供什么（PCES 服务器、链路统计、信道负载）。原版固件会忽略该字段。该
标记只是提示该向谁询问，而不是凭证。

<a id="zh-failure-and-trust"></a>

## 故障与信任

PCES 只提供建议。中继器按原版规则转发，从不查询它；它也只能更改
向它询问的客户端上的路由。

**如果某个 PCES 服务器失联**，客户端会退回到原版 MeshCore。它之前给出的路由
只是联系人保存的路径：如果路径中断，就采用客户端通常的修复方式（直接
发送失败，然后 flood）。失去 PCES 只会失去它带来的优势，而不会失去覆盖范围。不存在单一的
协调者：任何站点都可以运行 PCES，各自独立测量，客户端在
它听到的服务器中进行选择。

**如果某个 PCES 服务器被攻破或由恶意者运营**，它可能给向它询问的客户端错误路由：
经过丢弃或监视流量的中继（消息内容仍为端到端加密），
或者绕远路浪费空中时间。损害是有限的：

- 无法送达的路由会按上述方式修复。客户端还可以在保留某条路由之前先测试它
  （来自目标的应答），测试失败时恢复旧路由。
- 客户端检查的数字（SNR、度量值、数据时效）由服务器报告，因此这些检查
  只能防范数据不足，而无法防范说谎的服务器。
- 服务器的数据来自它自己的无线电。仍有一个突破口：每个中继都会把自己的 SNR
  写入 TRACE，因此恶意中继器可能夸大自己的链路，把路由吸引到自己身上。

客户端方面的待完成工作：

- 只信任用户选定的 PCES 服务器（按密钥固定），而不是任何带有该标记的节点。
- 用客户端自己的视角检查每条路由：它听说过的中继，以及与它自身 flood 路径
  相近的跳数。
- 在能听到两个服务器的情况下，优先选择两者一致的路由。
- 标记那些报告的 SNR 与站点自己听到的不一致的链路。

此处的数字为 Commsol 截至 2026-11-30 的默认值。主副本：Commsol 代码仓库。

</details>
