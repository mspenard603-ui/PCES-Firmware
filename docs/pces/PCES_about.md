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
<!-- Machine translations of the English above, last run at afd26753 by tools/release/translate_docs.py. Edit the English, not these. -->

---

<a id="translations"></a>

## Translations

<a id="translation-es"></a>

<details>
<summary><b>Español (traducción automática)</b></summary>

<a id="es-path-computation-element-service-pces"></a>

# Path Computation Element Service (PCES)

PCES calcula rutas a petición a partir de una base de datos de métricas de enlace medidas, siguiendo la
arquitectura Path Computation Element del IETF (RFC 4655). Commsol es una implementación de PCES del lado del servidor,
desarrollada por Michael Spenard. «La estación PCES» se refiere a continuación a la estación MeshCore que lo aloja.

MeshCore enruta desde el emisor, y sus enlaces no llevan ninguna métrica. Los repetidores no guardan tablas de enrutamiento. PCES
añade una métrica (0–100) a cada enlace, por dirección, calculada a partir del SNR medido en el extremo
receptor. Los clientes le piden una **Mejor ruta** y usan la respuesta como la ruta de un contacto.

De forma opcional, y esa es la razón del firmware PCES, los repetidores también pueden informar de los enlaces que oyen
y de la carga de su canal. Con ellos, una Mejor ruta puede evitar repetidores sobrecargados.

Formatos de paquete y códigos de bits: [PCES_protocol_spec.md](PCES_protocol_spec.md).

<a id="es-data-collection"></a>

## Recogida de datos

1. **Traces oídos:** cada salto de un TRACE añade el SNR con el que lo recibió. La estación PCES
   escucha esos traces.
2. **Traces iniciados:** traces que envía la propia estación PCES. Un enlace cuenta como máximo una vez por hora por
   ruta trazada, así que los traces frecuentes no pueden inflarlo.
3. **Traces de Beacon:** traces comunicados por observadores a través del servicio de agregación Beacon (opcional).
4. **Vecinos directos:** cada paquete que la estación oye directamente de un repetidor mide ese enlace.
5. **Tablas de vecinos:** obtenidas de los repetidores (opcional).
6. **Repetidores con firmware PCES:** cada uno mide sus propios enlaces y la carga de su canal, y responde a una pequeña
   solicitud sobre ellos.

<a id="es-metric-per-direction"></a>

## Métrica, por dirección

1. **Ponderación por antigüedad:** `w = 0.5^(age / 48 h)`. La media ponderada `avg` y la desviación típica `σ`
   siguen las lecturas recientes; `w_n = Σw` es el recuento ponderado.
2. **Margen:** `margin = avg − σ − limit`, con el límite de decodificación `limit = −2.5 × (SF − 4)` (SF7:
   −7.5 dB) en el factor de ensanchamiento de la propia estación.
3. **Calidad:** `q = min(1, max(0, margin / 15 dB))`.
4. **Confianza:** `c = w_n / (w_n + 3)`. Tres mediciones recientes dan la mitad de la puntuación.
5. **metric = round(100 × q × c)**

Un enlace puntúa según su **dirección más débil**. Una dirección sin ninguna medición durante la **antigüedad máxima**
(48 h por defecto; un ajuste del servidor de 1, 2, 3 o 7 días) está **caducada**.

<a id="es-best-path"></a>

## Mejor ruta

1. La Mejor ruta es aquella cuyo **tramo más débil puntúa más alto**.
2. Entre iguales, gana la de menos saltos. Una ruta tiene como máximo 8 saltos.
3. La estación PCES solo es siempre un extremo, nunca un relé: que repita o no depende de su modo.
4. **Primero los enlaces recientes:** se buscan primero los enlaces no caducados. Una ruta con un tramo caducado solo se da
   cuando no existe otra, y la respuesta lo indica.

Dos tipos:

- **En un sentido:** cada tramo se puntúa en la dirección recorrida; una dirección medida solo en el otro sentido
  la sustituye. La mejor ruta de ida, pero su inversa no se comprueba.
- **En ambos sentidos:** solo enlaces medidos en ambas direcciones, cada tramo puntuado por su dirección más débil.
  Su inversa se puede enviar con seguridad al extremo lejano como su ruta de vuelta (para «sembrarla»).

<a id="es-finding-pces"></a>

## Encontrar PCES

Los nodos PCES marcan sus adverts con un código en el campo feature 1 del advert, `0xC5xx`. El byte bajo
dice lo que ofrecen (servidor PCES, estadísticas de enlace, carga del canal). El firmware estándar ignora el campo. La
marca es una pista sobre dónde preguntar, no una credencial.

<a id="es-failure-and-trust"></a>

## Fallos y confianza

PCES solo da consejos. Los repetidores reenvían según las reglas estándar y nunca lo consultan, y solo puede cambiar
una ruta en un cliente que se lo pida.

**Si se pierde un servidor PCES**, los clientes vuelven al MeshCore estándar. Una ruta que dio antes es
simplemente la ruta guardada del contacto: si se rompe, se aplica la reparación habitual del cliente (envíos directos
fallidos, y luego un flood). Perder PCES cuesta su ventaja, no el alcance. No hay un único
coordinador: cualquier estación puede ejecutar PCES, cada una mide por sí misma, y los clientes eligen entre los
servidores que oyen.

**Si un servidor PCES está comprometido o lo gestiona alguien malintencionado**, puede desviar a los clientes que le
preguntan: a través de un relé que descarta o vigila el tráfico (el contenido de los mensajes sigue cifrado de extremo a extremo),
o por largos desvíos que malgastan tiempo de aire. El daño es limitado:

- Una ruta que no entrega se repara como arriba. Un cliente también puede probar una ruta antes de
  quedársela (una respuesta del destino) y volver a poner su ruta anterior si la prueba falla.
- El servidor comunica los números que comprueba un cliente (SNR, métrica, antigüedad de los datos), así que esas comprobaciones
  protegen contra datos débiles, no contra un servidor que miente.
- Los datos de un servidor vienen de su propia radio. Queda una vía de entrada: cada relé escribe su propio SNR
  en un TRACE, así que un repetidor hostil podría exagerar sus enlaces para atraer rutas a través de sí mismo.

Trabajo pendiente, del lado del cliente:

- Confiar solo en los servidores PCES que eligió el usuario (fijados por clave), no en cualquier nodo con la marca.
- Comprobar cada ruta con la propia visión del cliente: relés de los que ha oído hablar, y un número de saltos
  cercano al de sus propias rutas de flood.
- Donde se oigan dos servidores, preferir las rutas en las que ambos coincidan.
- Señalar los enlaces cuyo SNR comunicado no coincide con lo que la propia estación oye.

Los números de aquí son los valores por defecto de Commsol a fecha de 2026-11-30. Copia maestra: el repositorio de Commsol.

</details>

<a id="translation-fr"></a>

<details>
<summary><b>Français (traduction automatique)</b></summary>

<a id="fr-path-computation-element-service-pces"></a>

# Path Computation Element Service (PCES)

PCES calcule des chemins à la demande à partir d'une base de données de métriques de liens mesurées, selon
l'architecture Path Computation Element de l'IETF (RFC 4655). Commsol est une implémentation de PCES côté serveur,
développée par Michael Spenard. Ci-dessous, « la station PCES » désigne la station MeshCore qui l'héberge.

MeshCore route depuis l'émetteur, et ses liens ne portent aucune métrique. Les répéteurs n'ont pas de tables de routage. PCES
ajoute une métrique (0–100) à chaque lien, par sens, calculée à partir du SNR mesuré à l'extrémité
réceptrice. Les clients lui demandent un **Meilleur chemin** et utilisent la réponse comme route d'un contact.

En option, et c'est la raison d'être du firmware PCES, les répéteurs peuvent aussi signaler les liens qu'ils entendent
et la charge de leur canal. Avec ces données, un Meilleur chemin peut éviter les répéteurs surchargés.

Formats de paquets et codes de bits : [PCES_protocol_spec.md](PCES_protocol_spec.md).

<a id="fr-data-collection"></a>

## Collecte des données

1. **Traces entendues :** chaque saut d'un TRACE ajoute le SNR auquel il l'a reçu. La station PCES
   les écoute.
2. **Traces lancées :** traces que la station PCES envoie elle-même. Un lien compte au plus une fois par heure par
   route tracée, si bien que des traces fréquentes ne peuvent pas le gonfler.
3. **Traces Beacon :** traces signalées par des observateurs via le service d'agrégation Beacon (optionnel).
4. **Voisins directs :** chaque paquet que la station entend directement d'un répéteur mesure ce lien.
5. **Tables de voisins :** récupérées auprès des répéteurs (optionnel).
6. **Répéteurs à firmware PCES :** chacun mesure ses propres liens et la charge de son canal, et répond à une petite
   requête à leur sujet.

<a id="fr-metric-per-direction"></a>

## Métrique, par sens

1. **Pondération par l'âge :** `w = 0.5^(age / 48 h)`. La moyenne pondérée `avg` et l'écart type `σ`
   suivent les mesures récentes ; `w_n = Σw` est le nombre pondéré.
2. **Marge :** `margin = avg − σ − limit`, avec la limite de décodage `limit = −2.5 × (SF − 4)` (SF7 :
   −7.5 dB) au facteur d'étalement de la station elle-même.
3. **Qualité :** `q = min(1, max(0, margin / 15 dB))`.
4. **Confiance :** `c = w_n / (w_n + 3)`. Trois mesures récentes donnent la moitié des points.
5. **metric = round(100 × q × c)**

Un lien est noté selon son **sens le plus faible**. Un sens sans aucune mesure pendant l'**âge d'expiration**
(48 h par défaut ; un réglage serveur de 1, 2, 3 ou 7 jours) est **périmé**.

<a id="fr-best-path"></a>

## Meilleur chemin

1. Le Meilleur chemin est celui dont le **tronçon le plus faible obtient la meilleure note**.
2. À égalité, le moins de sauts l'emporte. Un chemin a au plus 8 sauts.
3. La station PCES n'est jamais qu'une extrémité, jamais un relais : qu'elle répète ou non dépend de son mode.
4. **Les liens récents d'abord :** les liens non périmés sont cherchés en premier. Un chemin avec un tronçon périmé n'est donné
   que lorsqu'il n'en existe aucun autre, et la réponse le précise.

Deux types :

- **Aller simple :** chaque tronçon est noté dans le sens parcouru ; un sens mesuré seulement dans l'autre direction
  le remplace. La meilleure route à l'aller, mais son inverse n'est pas vérifié.
- **Aller-retour :** seulement des liens mesurés dans les deux sens, chaque tronçon noté selon son sens le plus faible.
  Son inverse peut être envoyé sans risque à l'extrémité distante comme route de retour (pour l'« amorcer »).

<a id="fr-finding-pces"></a>

## Trouver PCES

Les nœuds PCES marquent leurs adverts d'un code dans le champ feature 1 de l'advert, `0xC5xx`. L'octet de poids faible
indique ce qu'ils offrent (serveur PCES, statistiques de liens, charge du canal). Le firmware d'origine ignore ce champ. Le
marqueur indique où demander, ce n'est pas une preuve d'identité.

<a id="fr-failure-and-trust"></a>

## Défaillance et confiance

PCES ne donne que des conseils. Les répéteurs relaient selon les règles d'origine et ne le consultent jamais, et il ne peut changer
une route que chez un client qui le lui demande.

**Si un serveur PCES disparaît**, les clients reviennent au MeshCore d'origine. Une route qu'il a donnée plus tôt n'est
que le chemin enregistré du contact : s'il se rompt, la réparation habituelle du client s'applique (envois directs
échoués, puis un flood). Perdre PCES coûte son avantage, pas la portée. Il n'y a pas de
coordinateur unique : n'importe quelle station peut faire tourner PCES, chacune mesure pour elle-même, et les clients choisissent parmi les
serveurs qu'ils entendent.

**Si un serveur PCES est compromis ou géré par une personne malveillante**, il peut mal router les clients qui
l'interrogent : via un relais qui abandonne ou surveille le trafic (le contenu des messages reste chiffré de bout en bout),
ou par de longs détours qui gaspillent du temps d'antenne. Les dégâts sont limités :

- Une route qui ne livre pas est réparée comme ci-dessus. Un client peut aussi tester une route avant de
  la garder (une réponse de la cible) et remettre son ancienne route si le test échoue.
- Le serveur fournit les chiffres qu'un client vérifie (SNR, métrique, âge des données), donc ces vérifications
  protègent contre des données faibles, pas contre un serveur qui ment.
- Les données d'un serveur viennent de sa propre radio. Il reste une porte d'entrée : chaque relais écrit son propre SNR
  dans un TRACE, donc un répéteur hostile pourrait surévaluer ses liens pour attirer des routes à travers lui.

Travail restant, côté client :

- Ne faire confiance qu'aux serveurs PCES choisis par l'utilisateur (épinglés par clé), pas à n'importe quel nœud portant le marqueur.
- Vérifier chaque route par rapport à la vision propre du client : des relais dont il a entendu parler, et un nombre de sauts
  proche de ses propres chemins de flood.
- Là où deux serveurs sont entendus, préférer les routes sur lesquelles ils s'accordent.
- Signaler les liens dont le SNR annoncé ne correspond pas à ce que la station entend elle-même.

Les chiffres donnés ici sont les valeurs par défaut de Commsol au 2026-11-30. Copie maîtresse : le dépôt Commsol.

</details>

<a id="translation-de"></a>

<details>
<summary><b>Deutsch (maschinelle Übersetzung)</b></summary>

<a id="de-path-computation-element-service-pces"></a>

# Path Computation Element Service (PCES)

PCES berechnet Pfade auf Anfrage aus einer Datenbank gemessener Link-Metriken, nach der
Path-Computation-Element-Architektur der IETF (RFC 4655). Commsol ist eine serverseitige Implementierung von PCES,
entwickelt von Michael Spenard. „Die PCES-Station“ meint im Folgenden die MeshCore-Station, die es betreibt.

MeshCore routet vom Absender aus, und seine Links tragen keine Metrik. Repeater führen keine Routingtabellen. PCES
fügt jedem Link eine Metrik (0–100) hinzu, je Richtung, berechnet aus dem SNR, das am empfangenden
Ende gemessen wird. Clients fragen es nach einem **Best Path** und verwenden die Antwort als Route eines Kontakts.

Optional, und das ist der Grund für die PCES-Firmware, können Repeater auch die Links melden, die sie hören,
und die Auslastung ihres Kanals. Damit kann ein Best Path überlastete Repeater meiden.

Paketformate und Bitcodes: [PCES_protocol_spec.md](PCES_protocol_spec.md).

<a id="de-data-collection"></a>

## Datenerfassung

1. **Mitgehörte Traces:** Jeder Hop eines TRACE hängt das SNR an, mit dem er ihn empfangen hat. Die PCES-Station
   hört nach ihnen.
2. **Selbst gestartete Traces:** Traces, die die PCES-Station selbst sendet. Ein Link zählt höchstens einmal pro Stunde je
   getracter Route, sodass häufige Traces ihn nicht aufblähen können.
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
   −7.5 dB) beim eigenen Spreizfaktor der Station.
3. **Qualität:** `q = min(1, max(0, margin / 15 dB))`.
4. **Konfidenz:** `c = w_n / (w_n + 3)`. Drei frische Messungen ergeben die halbe Punktzahl.
5. **metric = round(100 × q × c)**

Ein Link wird nach seiner **schwächeren Richtung** bewertet. Eine Richtung ohne Messung innerhalb des **Verfallsalters**
(standardmäßig 48 h; eine Servereinstellung von 1, 2, 3 oder 7 Tagen) ist **veraltet**.

<a id="de-best-path"></a>

## Best Path

1. Der Best Path ist derjenige, dessen **schwächster Abschnitt am höchsten bewertet** ist.
2. Bei Gleichstand gewinnt der mit den wenigsten Hops. Ein Pfad hat höchstens 8 Hops.
3. Die PCES-Station ist immer nur ein Endpunkt, nie ein Relay: Ob sie wiederholt, hängt von ihrem Modus ab.
4. **Frische Links zuerst:** Nicht veraltete Links werden zuerst durchsucht. Ein Pfad mit einem veralteten Abschnitt wird nur
   geliefert, wenn es keinen anderen gibt, und die Antwort sagt das.

Zwei Arten:

- **Eine Richtung:** Jeder Abschnitt wird in der durchlaufenen Richtung bewertet; eine nur in der Gegenrichtung gemessene Richtung
  springt ein. Die bessere Route hin, aber ihre Umkehrung ist ungeprüft.
- **Beide Richtungen:** nur Links, die in beiden Richtungen gemessen sind, jeder Abschnitt nach seiner schwächeren Richtung bewertet.
  Ihre Umkehrung kann sicher als Rückweg an das ferne Ende gesendet werden (um es zu „seeden“).

<a id="de-finding-pces"></a>

## PCES finden

PCES-Knoten kennzeichnen ihre Adverts mit einem Code im Feld feature 1 des Adverts, `0xC5xx`. Das niederwertige Byte
gibt an, was sie anbieten (PCES-Server, Link-Statistiken, Kanalauslastung). Standard-Firmware ignoriert das Feld. Die
Markierung ist ein Hinweis, wo man fragen kann, kein Berechtigungsnachweis.

<a id="de-failure-and-trust"></a>

## Ausfall und Vertrauen

PCES gibt nur Ratschläge. Repeater leiten nach den Standardregeln weiter und fragen es nie, und es kann
eine Route nur bei einem Client ändern, der es fragt.

**Fällt ein PCES-Server aus**, kehren die Clients zu Standard-MeshCore zurück. Eine Route, die er früher geliefert hat, ist
nur der gespeicherte Pfad des Kontakts: Bricht er, greift die übliche Reparatur des Clients (fehlgeschlagene direkte
Sendungen, dann ein Flood). Der Verlust von PCES kostet seinen Vorteil, nicht die Reichweite. Es gibt keinen einzelnen
Koordinator: Jede Station kann PCES betreiben, jede misst für sich selbst, und Clients wählen unter den
Servern, die sie hören.

**Ist ein PCES-Server kompromittiert oder wird er von einem böswilligen Akteur betrieben**, kann er die Clients fehlleiten, die
ihn fragen: über ein Relay, das Verkehr verwirft oder mitliest (Nachrichteninhalte bleiben Ende-zu-Ende-verschlüsselt),
oder über lange Umwege, die Sendezeit verschwenden. Der Schaden ist begrenzt:

- Eine Route, die nicht zustellt, wird wie oben repariert. Ein Client kann eine Route auch testen, bevor er
  sie behält (eine Antwort vom Ziel), und seine alte Route wiederherstellen, wenn der Test fehlschlägt.
- Der Server meldet die Zahlen, die ein Client prüft (SNR, Metrik, Datenalter), daher schützen diese Prüfungen
  vor schwachen Daten, nicht vor einem lügenden Server.
- Die Daten eines Servers stammen von seinem eigenen Funkgerät. Ein Weg hinein bleibt: Jedes Relay schreibt sein eigenes SNR
  in einen TRACE, daher könnte ein feindlicher Repeater seine Links übertreiben, um Routen über sich zu ziehen.

Offene Arbeit, auf der Client-Seite:

- Nur PCES-Servern vertrauen, die der Nutzer gewählt hat (per Schlüssel festgelegt), nicht jedem Knoten mit der Markierung.
- Jede Route mit der eigenen Sicht des Clients abgleichen: Relays, von denen er gehört hat, und eine Hop-Zahl
  nahe an seinen eigenen Flood-Pfaden.
- Wo zwei Server zu hören sind, Routen bevorzugen, bei denen beide übereinstimmen.
- Links markieren, deren gemeldetes SNR nicht zu dem passt, was die Station selbst hört.

Die Zahlen hier sind die Standardwerte von Commsol mit Stand 2026-11-30. Masterkopie: das Commsol-Repository.

</details>

<a id="translation-ja"></a>

<details>
<summary><b>日本語（機械翻訳）</b></summary>

<a id="ja-path-computation-element-service-pces"></a>

# Path Computation Element Service (PCES)

PCES は、IETF の Path Computation Element アーキテクチャ（RFC 4655）にならい、測定したリンクメトリックの
データベースから要求に応じて経路を計算します。Commsol は Michael Spenard が開発した PCES のサーバー側実装です。
以下で「PCES ステーション」とは、それをホストする MeshCore ステーションを指します。

MeshCore は送信元からルーティングし、そのリンクにはメトリックがありません。リピーターはルーティングテーブルを持ちません。PCES
は各リンクに方向ごとのメトリック（0–100）を加えます。これは受信側で測定した SNR から計算します。
クライアントは **Best Path** を問い合わせ、その答えを連絡先のルートとして使います。

オプションとして、そしてこれが PCES ファームウェアの目的ですが、リピーターは受信しているリンクと
チャネル負荷を報告することもできます。それにより、Best Path は過負荷のリピーターを避けられます。

パケット形式とビットコード: [PCES_protocol_spec.md](PCES_protocol_spec.md)。

<a id="ja-data-collection"></a>

## データ収集

1. **傍受した trace:** TRACE の各ホップは、それを受信したときの SNR を追加します。PCES ステーションは
   それらを聞き取ります。
2. **自ら開始した trace:** PCES ステーション自身が送る trace です。リンクは trace したルートごとに 1 時間に
   最大 1 回しか数えないので、頻繁な trace で水増しされることはありません。
3. **Beacon の trace:** 集約サービス Beacon を通じて観測者が報告した trace（オプション）。
4. **直接の近隣:** ステーションがリピーターから直接受信するパケットはすべて、そのリンクを測定します。
5. **近隣テーブル:** リピーターから取得します（オプション）。
6. **PCES ファームウェアのリピーター:** それぞれが自身のリンクとチャネル負荷を測定し、それらについての小さな
   リクエストに応答します。

<a id="ja-metric-per-direction"></a>

## メトリック（方向ごと）

1. **経過時間による重み付け:** `w = 0.5^(age / 48 h)`。重み付き平均 `avg` と標準偏差 `σ`
   は最近の測定値に追従します。`w_n = Σw` は重み付きの件数です。
2. **マージン:** `margin = avg − σ − limit`。復号限界は `limit = −2.5 × (SF − 4)`（SF7:
   −7.5 dB）で、ステーション自身の拡散率で求めます。
3. **品質:** `q = min(1, max(0, margin / 15 dB))`。
4. **信頼度:** `c = w_n / (w_n + 3)`。新しい測定が 3 回あれば半分の点数になります。
5. **metric = round(100 × q × c)**

リンクの点数は**弱い方の方向**で決まります。**失効期間**（デフォルト 48 h、サーバー設定で 1、2、3、7 日）の
あいだ測定のない方向は**失効**しています。

<a id="ja-best-path"></a>

## Best Path

1. Best Path は、**最も弱い区間の点数が最も高い**経路です。
2. 同点ならホップ数の少ないものが勝ちます。経路は最大 8 ホップです。
3. PCES ステーションは常に端点であり、中継にはなりません。中継するかどうかはそのモードによります。
4. **新しいリンクを優先:** 失効していないリンクを先に探します。失効した区間を含む経路は、ほかに経路が
   ないときにだけ返し、応答にそのことを示します。

2 種類あります。

- **片方向:** 各区間を進む方向で評価します。逆方向でしか測定されていない方向はその代わりに使います。
  行きには最良のルートですが、その逆は確認されていません。
- **双方向:** 両方向で測定されたリンクのみを使い、各区間を弱い方の方向で評価します。
  その逆は、遠端に戻りのルートとして安全に送れます（「シード」するため）。

<a id="ja-finding-pces"></a>

## PCES の見つけ方

PCES ノードは、advert の feature 1 フィールドにコード `0xC5xx` を入れて advert に印を付けます。下位バイトは
提供する機能（PCES サーバー、リンク統計、チャネル負荷）を示します。標準ファームウェアはこのフィールドを無視します。
この印はどこに問い合わせればよいかのヒントであり、資格情報ではありません。

<a id="ja-failure-and-trust"></a>

## 障害と信頼

PCES は助言をするだけです。リピーターは標準のルールで転送し、PCES に問い合わせることはありません。また PCES は、
問い合わせてきたクライアントのルートしか変えられません。

**PCES サーバーが失われた場合**、クライアントは標準の MeshCore に戻ります。以前に PCES が返したルートは
単に連絡先に保存された経路です。それが途切れれば、クライアントの通常の修復（ダイレクト送信の
失敗、続いて flood）が働きます。PCES を失うと利点が失われるだけで、到達性は失われません。単一の
コーディネーターはありません。どのステーションでも PCES を運用でき、それぞれが自分で測定し、クライアントは
受信しているサーバーの中から選びます。

**PCES サーバーが乗っ取られたり、悪意のある者が運用していたりする場合**、問い合わせてきたクライアントを
誤ったルートに導くことができます。トラフィックを破棄したり監視したりする中継を経由させる（メッセージの内容は
エンドツーエンドで暗号化されたまま）、あるいはエアタイムを浪費する長い遠回りをさせる、といったものです。被害は限られます。

- 届かないルートは上記のように修復されます。クライアントは、ルートを保持する前にテストし（宛先からの応答）、
  テストに失敗したら古いルートに戻すこともできます。
- クライアントが確認する数値（SNR、メトリック、データの経過時間）はサーバーが報告するものなので、それらの確認は
  弱いデータを防ぐものであり、嘘をつくサーバーを防ぐものではありません。
- サーバーのデータはそのサーバー自身の無線から得られます。入り込む余地は一つ残ります。各中継は自分の SNR を
  TRACE に書き込むので、敵対的なリピーターは自分のリンクを過大に申告して、ルートを自分経由に引き寄せることができます。

クライアント側の未解決の作業:

- ユーザーが選んだ PCES サーバー（鍵で固定）だけを信頼し、印を付けたノードなら何でも信頼するのではないこと。
- 各ルートをクライアント自身の見方と照らし合わせること。聞いたことのある中継か、ホップ数が
  自身の flood 経路に近いか。
- 2 つのサーバーが受信できる場所では、両者が一致するルートを優先すること。
- 報告された SNR がステーション自身の受信と食い違うリンクに印を付けること。

ここでの数値は 2026-11-30 時点の Commsol のデフォルトです。マスターコピー: Commsol のリポジトリ。

</details>

<a id="translation-zh"></a>

<details>
<summary><b>简体中文（机器翻译）</b></summary>

<a id="zh-path-computation-element-service-pces"></a>

# Path Computation Element Service (PCES)

PCES 仿照 IETF 的 Path Computation Element 架构（RFC 4655），根据实测链路度量的数据库按需计算路径。
Commsol 是 PCES 的服务器端实现，由 Michael Spenard 开发。下文中的“PCES 站点”指承载它的 MeshCore 站点。

MeshCore 由发送方决定路由，其链路不带任何度量。中继器不保存路由表。PCES
为每条链路的每个方向添加一个度量（0–100），根据接收端测得的 SNR 计算。
客户端向它请求 **Best Path**，并把答案用作联系人的路由。

作为可选项（这也是 PCES 固件存在的原因），中继器还可以报告它们听到的链路
以及它们的信道负载。有了这些，Best Path 就能避开过载的中继器。

数据包格式和位编码：[PCES_protocol_spec.md](PCES_protocol_spec.md)。

<a id="zh-data-collection"></a>

## 数据收集

1. **监听到的 trace：**TRACE 的每一跳都会附上它接收时的 SNR。PCES 站点
   监听这些 trace。
2. **主动发起的 trace：**PCES 站点自己发送的 trace。每条被追踪的路由上，一条链路每小时最多计一次，
   因此频繁的 trace 无法虚增它。
3. **Beacon trace：**观察者通过汇聚服务 Beacon 报告的 trace（可选）。
4. **直接邻居：**站点直接从中继器听到的每个数据包都会测量那条链路。
5. **邻居表：**从中继器获取（可选）。
6. **PCES 固件中继器：**每个都会测量自己的链路和信道负载，并回答一个关于它们的小
   请求。

<a id="zh-metric-per-direction"></a>

## 度量（按方向）

1. **按时间加权：**`w = 0.5^(age / 48 h)`。加权平均值 `avg` 和标准差 `σ`
   跟随最近的读数；`w_n = Σw` 是加权计数。
2. **余量：**`margin = avg − σ − limit`，其中解码极限 `limit = −2.5 × (SF − 4)`（SF7：
   −7.5 dB）按站点自己的扩频因子计算。
3. **质量：**`q = min(1, max(0, margin / 15 dB))`。
4. **置信度：**`c = w_n / (w_n + 3)`。三次新近测量可得一半分数。
5. **metric = round(100 × q × c)**

链路的得分取其**较弱的方向**。在**过期时长**（默认 48 h；服务器可设为 1、2、3 或 7 天）内没有测量的方向
即为**过期**。

<a id="zh-best-path"></a>

## Best Path

1. Best Path 是**最弱一段得分最高**的路径。
2. 得分相同时，跳数最少者胜出。一条路径最多 8 跳。
3. PCES 站点只会是端点，从不作为中继：它是否转发取决于它的模式。
4. **新鲜链路优先：**先搜索未过期的链路。含有过期段的路径只在没有其他路径时才给出，
   并且回答中会说明。

两种类型：

- **单向：**每段按行进方向评分；只在相反方向测量过的方向可作替代。
  去程最好的路由，但其反向未经检验。
- **双向：**只用两个方向都测量过的链路，每段按其较弱的方向评分。
  其反向可以安全地发给远端作为返回路由（即“播种”）。

<a id="zh-finding-pces"></a>

## 查找 PCES

PCES 节点在 advert 的 feature 1 字段中放入代码 `0xC5xx` 来标记自己的 advert。低字节
表示它们提供什么（PCES 服务器、链路统计、信道负载）。标准固件会忽略该字段。这个
标记只是提示去哪里询问，并不是凭证。

<a id="zh-failure-and-trust"></a>

## 故障与信任

PCES 只提供建议。中继器按标准规则转发，从不询问它；它也只能改变
向它询问的客户端上的路由。

**如果某个 PCES 服务器失效**，客户端会退回到标准 MeshCore。它之前给出的路由
只是联系人保存的路径：如果断了，客户端的常规修复就会生效（直接发送
失败，然后 flood）。失去 PCES 只会失去它的优势，而不会失去可达性。不存在单一的
协调者：任何站点都可以运行 PCES，每个站点各自测量，客户端在它们听到的
服务器中选择。

**如果某个 PCES 服务器被入侵或由恶意者运营**，它可以把向它询问的客户端引向错误的路由：
经过一个丢弃或监视流量的中继（消息内容仍然是端到端加密的），
或者绕很远的路浪费空口时间。损害是有限的：

- 无法送达的路由会按上述方式修复。客户端也可以在保留一条路由之前先测试它
  （来自目标的回复），测试失败就恢复原来的路由。
- 客户端检查的数字（SNR、度量、数据时长）由服务器报告，所以这些检查
  防的是薄弱的数据，而不是说谎的服务器。
- 服务器的数据来自它自己的无线电。仍有一个突破口：每个中继都会把自己的 SNR
  写入 TRACE，因此敌对的中继器可能夸大自己的链路，把路由吸引到自己身上。

客户端方面尚待完成的工作：

- 只信任用户选择的 PCES 服务器（按密钥固定），而不是任何带有标记的节点。
- 用客户端自己的视角检查每条路由：它听说过的中继，以及与它自己的 flood 路径
  接近的跳数。
- 在能听到两个服务器的地方，优先选择两者一致的路由。
- 标记报告的 SNR 与站点自己听到的不一致的链路。

这里的数字是 Commsol 截至 2026-11-30 的默认值。主副本：Commsol 代码库。

</details>
