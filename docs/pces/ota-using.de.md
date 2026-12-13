🌐 [English](ota-using.md) · **Deutsch (maschinelle Übersetzung)**
<!-- Machine translation of ota-using.md at 70d6f1af, made by tools/release/translate_docs.py. Edit the English page, not this one. -->

# LoRa-OTA: Repeater-Firmware über das Mesh aktualisieren 

## Überblick 
Mit der PCES-Repeater-Firmware kann ein Repeater ein Firmware-Update über LoRa empfangen: Eine Station, die als
sein Admin angemeldet ist, schickt ihm eine `.mota`-Datei Block für Block, der Repeater prüft und speichert jeden Block, und er
installiert erst, wenn der Admin `ota install` eingibt. Die Station sendet diese Blöcke **direct** entlang einer selbst gewählten Route,
**nie per flood**, und **teilt sich die Sendezeit** nach einem Airtime-Budget ein, das du festlegst („Fenster“).

Diese Seite beschreibt die Seite des Betreibers: was du brauchst, wie du ein Update sendest, wie du die Antworten
des Repeaters liest und was zu tun ist, wenn etwas schiefgeht. Das Protokoll selbst, für alle, die einen Sender oder
Empfänger schreiben, steht in [`ota_protocol_spec.md`](ota_protocol_spec.md).


## Unterstützte Hardware

| Board | Plattform | Wie es installiert | Platz für eine `.mota` |
|---|---|---|---|
| Seeed SenseCAP Solar | nRF52 | OTA-Bootloader (`sensecap_solar_p1`), kein Rollback | 84 KB |
| Heltec MeshTower S1 V2 | nRF52 | OTA-Bootloader (`heltec_t114`), kein Rollback | 88 KB |
| RAK WisBlock RAK4631 | nRF52 | OTA-Bootloader (`wiscore_rak4631_board`), kein Rollback | 88 KB |
| RAK WisBlock RAK3401 + RAK13302 1 W | nRF52 | der OTA-Bootloader des RAK4631, kein Rollback | 88 KB |
| Heltec T114 (mit / ohne Display) | nRF52 | OTA-Bootloader (`heltec_t114`), kein Rollback | 88 KB |
| B&Q Station G3 | ESP32 | A/B-App-Slots, Rollback | etwa 56 KB |
| Heltec WiFi LoRa 32 V3 | ESP32 | A/B-App-Slots, Rollback | etwa 2 MB |
| Heltec V4 | ESP32 | A/B-App-Slots, Rollback | etwa 5 MB |

- **Kein Rollback (nRF52):** Der Bootloader schreibt das neue Image über das alte. Schlägt dieses Schreiben fehl,
  braucht der Node USB- oder Bluetooth-DFU vor Ort; aktualisiere also nur Repeater, an die jemand herankommt, mit einem Image,
  das schon auf einem Testgerät gelaufen ist. Mit dem Resume-Bootloader (`ota status` meldet `bl: ok, resumes`) wird
  ein Stromausfall während des Schreibens beim nächsten Einschalten zu Ende geführt.
- **Rollback (ESP32):** Das neue Image kommt in den anderen App-Slot. Es muss innerhalb einer Stunde bestätigt werden
  (Schritt 5), sonst kehrt der Repeater von selbst zum alten Image zurück.
- **Platz für eine `.mota`:** das größte delta, das das Board zwischenspeichern kann. Eine reine Versionsänderung sind 1 oder 2
  Blöcke; eine größere Codeänderung kann einige zehn KB groß sein (auf ESP32 hält LZMA-Kompression sie klein). Ein delta,
  das zu groß zum Zwischenspeichern ist, geht nur über USB.
- Die Details zu jedem Board (Flash-Aufteilung, Bootloader-Pins, was getestet wurde) stehen in Anhang A
  der Spezifikation.

## 1. Den Repeater auf dem Labortisch vorbereiten

1. Installiere den Bootloader und die Repeater-Software des Boards über USB (sein Release-Zip enthält `install.txt`).
2. Schalte Updates ein: `set pces.ota on` (Standard **aus**: bis dahin beantwortet der Repeater keine
   Update-Anfragen). 
3. Prüfen: `ota status` sollte `ota on, idle; boot normal;` melden und danach `slots: A/B` (ESP32) oder
   `bl: ok, resumes` (nRF52). Alles andere nach `bl:` bedeutet, dass er noch nicht installieren kann (Schritt 4).
4. Bring deinen Repeater ins Feld

## 2. Die richtige `.mota`-Delta-Datei besorgen

Ein delta wird für genau eine Kombination aus Hardware und Repeater-Firmware erstellt. Frag den Repeater, welche er ausführt. Zum Beispiel:

```
ota image
> Heltec_t114 1.18.0-pces_v1.1.2 target 517ea76a body c4714b3031e9823d len 425340
```

Für die Erstellung der .mota-Delta-Datei kommt es auf den `body`-Hash an (die Version ist für Menschen). Du hast zwei Möglichkeiten.
Nimm die .mota-Datei(en) aus der .zip-Datei des Boards oder erzeuge deine eigene Datei:

- **Mitgelieferte Deltas:** Das Zip jedes Boards hat einen Ordner `deltas/` mit einer `.mota` von jedem früheren Release-Image zum
  neuen, und `deltas/README.txt` listet sie nach Body-Hash auf. Ein Paar, das ohne `file` aufgeführt ist, ist zu groß zum Zwischenspeichern: nur USB.
- **Ein Delta erzeugen:** Unter Windows `make_delta.exe OLD NEW -o your.mota` aus dem Unterabschnitt Release->Assets. Oder
nutze`tools/mota/make_delta.py ` mit denselben Argumenten. Es prüft das delta, indem es es anwendet, und beendet sich mit Status 2, wenn
es zu groß zum Zwischenspeichern ist.

## 3. Die Delta-Datei senden

1. Stelle einen direkten Pfad zu dem Repeater her, der aktualisiert werden soll; melde dich als Admin an, um einen MeshCore-Pfad zu bekommen, oder nutze PCES Find Best Path
2. Wähle die .mota-Datei aus, die für das Upgrade deines Repeaters nötig ist
3. Wähle, wie viele Datenfenster pro Stunde (also welche Airtime-Belastung) du nutzen möchtest (60/h ist am schnellsten)
4. Klicke auf Start/Send

| **Firmware auf dem Startbildschirm** | **Die Datei ist in Ordnung** | **Repeater und Route wählen** | **Fenster pro Stunde, dann Start** |
|---|---|---|---|
| ![Firmware-Kachel](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-1-home.png) | ![Datei geprüft](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-2-file.png) | ![Repeater und Route](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-3-repeater.png) | ![Budget und Start](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-4-start.png) |
 
- Womit du über ein Relay bei SF7 / 62.5 kHz rechnen kannst: Ein delta mit 13 Blöcken brauchte bei 60 Fenstern pro Stunde etwa
26 Minuten, eines mit 20 Blöcken etwa eine Stunde.
- Jedes DATA-Fenster belegt an jedem Sender auf dem Pfad etwa 4.5 s
Sendezeit.
- Eine Übertragung übersteht einen Neustart des Senders und einen Reboot des Repeaters: Sie macht mit den
bereits zwischengespeicherten Blöcken weiter.

## 4. Den Fortschritt verfolgen

Nach dem Start durchläuft das OTA-Upgrade die folgenden Schritte:
1. Ein Manifest der benötigten Daten senden. Danach die Hashes dieser Datenblöcke („leaves“)
2. Prüfen, ob schon Datenblöcke dieses Manifests vorhanden sind (eine Fortsetzung)
3. Die Datenblöcke senden und zwischenspeichern

Den Status auf der Repeater-Seite kannst du mit `ota status` prüfen. Einige Beispielausgaben:

```
ota on, idle; boot normal; bl: ok, resumes
ota on, receiving 12/32 blocks, leaves 32, drops 0, 3CA8FC77 1.18.0-pces_v1.1.2 delta; boot normal; bl: ok, resumes
ota on, complete 32/32 blocks, leaves 32, drops 0, 3CA8FC77 1.18.0-pces_v1.1.2 delta; boot normal; bl: ok, resumes
ota on, idle; boot pending verify, 47 min left; slots: A/B
ota on, idle; boot normal, confirmed by own advert relayed; slots: A/B
```
Sie stehen für die verschiedenen Zustände, in denen dein Repeater sein kann: Leerlauf, beim Empfangen von Blöcken, vollständig zwischengespeichert und wartet auf die Installation, installiert, aber
wartet auf die Bestätigung, die das Zurückrollen verhindert, und bestätigt.

| **Blöcke werden gesendet** | **Zwischengespeichert und geprüft** | **Installieren, nachdem du bestätigt hast** | **Installiert, bestätigt** |
|---|---|---|---|
| ![Blöcke werden gesendet](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-5-sending.png) | ![Bereit zur Installation](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-6-staged.png) | ![Installieren-Schaltfläche](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-7-install.png) | ![Installiert](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-8-installed.png) |

### Was `ota status` meldet

`ota on` / `ota off` ist `set pces.ota`. Danach `idle`, wenn nichts zwischengespeichert ist, sonst
`<state> <have>/<total> blocks, leaves <n>, drops <n>, <id> <version> full|delta`:

| Zustand | Bedeutung |
|---|---|
| `idle` | nichts zwischengespeichert |
| `manifest` | ein Sender hat begonnen; die Beschreibung des Updates (Größe, Ziel, Hashes) kommt an |
| `leaves` | die Prüf-Hashes kommen an (4 Byte pro Block). Nach einem Reboot mitten in der Übertragung landet er wieder hier: Die Hashes lagen im RAM, die empfangenen Blöcke bleiben erhalten |
| `receiving` | Blöcke kommen an |
| `complete` | jeder Block ist da und geprüft: bereit für `ota install` |
| `failed` | das Update wurde abgelehnt oder verworfen; der Sender muss neu beginnen (`ota abort`, dann erneut senden) |

| Empfangsfelder | Bedeutung |
|---|---|
| `12/32 blocks` | empfangene Blöcke (je 1 KB) von der Gesamtzahl |
| `leaves 32` | empfangene Prüf-Hashes; ein Block kann erst geprüft werden, wenn sein Hash da ist |
| `drops 0` | Blöcke, die verworfen wurden, weil sie nicht zu ihrem Hash passten (unterwegs beschädigt; sie werden erneut gesendet). Ein Zähler, der immer weiter steigt, deutet auf eine schlechte Verbindung hin |
| `3CA8FC77` | die ersten 4 Byte der ID des Updates, um Übertragungen auseinanderzuhalten |
| `1.18.0-pces_v1.1.2` | die Version, die das Update installiert (`?`, solange unbekannt) |
| `delta` / `full` | eine Änderung gegenüber dem Image, das gerade läuft, oder ein vollständiges Image |

| Boot-Felder | Bedeutung |
|---|---|
| `normal` | läuft wie gewohnt |
| `normal, confirmed by <how>` | ESP32, erster Boot nach einer Installation: Das neue Image wird behalten. `<how>`: `admin login`, `own advert relayed` (ein anderer Repeater hat sein advert weitergesendet, er sendet und empfängt also) oder `ota confirm` |
| `pending verify, N min left` | ESP32: Das neue Image läuft auf Probe; ohne rechtzeitige Bestätigung kehrt er zum vorherigen Image zurück |
| `last update rolled back` | ESP32: Das letzte neue Image wurde nicht bestätigt; das vorherige läuft wieder |
| `last install failed` | nRF52: Der Bootloader hat das Update vor dem Schreiben abgelehnt; das alte Image läuft weiter |

| Installationsfelder | Bedeutung |
|---|---|
| `slots: A/B` | ESP32: kein spezieller Bootloader nötig; Rollback funktioniert |
| `bl: ok, resumes` | nRF52: der OTA-Bootloader mit Resume: Ein Stromausfall während der Installation wird beim nächsten Einschalten zu Ende geführt |
| `bl: ok` | nRF52: ein OTA-Bootloader ohne Resume (oder eine Firmware, die zu alt ist, um es zu melden): funktioniert, aber ein Stromausfall während der Installation erfordert USB |
| `bl: no OTA bootloader` | nRF52: der Standard-Bootloader; Updates werden abgelehnt, bevor ein Block gesendet wird. Installiere den OTA-Bootloader über USB |
| `bl: too old` | nRF52: ein OTA-Bootloader, der diese Art von Update nicht anwenden kann |
| `bl: built for another app start` | nRF52: Diese Firmware wurde für ein anderes SoftDevice-Layout gebaut, als das Board hat |

## 5. Installieren

**!Stell vor allem anderen sicher, dass dein Akku genug Reserve hat!**

`ota on, complete 32/32 blocks, leaves 32, drops 0, 3CA8FC77 1.18.0-pces_v1.1.2 delta; boot normal; bl: ok, resumes`

Wenn `ota status` `complete` meldet, sende `ota install`. Der Repeater prüft jeden Block noch einmal, antwortet `OK - ...` und startet neu.

Oder verfolge und installiere mit Wadamesh:

| **Zwischengespeichert und geprüft** | **Installieren, nachdem du bestätigt hast** | **Installiert, bestätigt** |
|---|---|---|
| ![Bereit zur Installation](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-6-staged.png) | ![Installieren-Schaltfläche](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-7-install.png) | ![Installiert](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-8-installed.png) |


- **nRF52:** Der Bootloader schreibt das neue Image (etwa 45 s für ein Image von 470 KB) und bootet es.
- **ESP32:** Er bootet das neue Image im Zustand **pending verify**. Es wird behalten, wenn sich innerhalb der Stunde entweder ein
  Admin über LoRa anmeldet (Wadamesh macht das von selbst etwa 90 s nach Install), oder der Repeater
  sein eigenes advert von einem Nachbarn weitergesendet hört (er sendet eines 20 s nach dem Boot, danach alle 15 Minuten), oder du
  am Node `ota confirm` eingibst. Andernfalls kehrt er zum alten Image zurück. Ein Stromausfall in dieser Stunde führt ebenfalls
  zum Rollback: Sende die .mota-Datei noch einmal.
- **Stell danach die Uhr** auf Boards ohne batteriegepufferte Uhr (die nRF52-Boards): Sie kommen
  mit dem Standarddatum von MeshCore zurück, und andere Nodes ignorieren ihre adverts, bis sie gestellt ist. Wadamesh sendet
  `time <seconds>` von selbst; sonst sende `clock sync`.
- **Prüfen:** `ver` zeigt die neue Version, `ota image` den neuen Body-Hash (aus ihm wird das nächste delta erstellt),
  `ota status` `boot normal`.

Keine Antwort auf `ota install`? Der Repeater startet gleich nach seiner Antwort neu, er hat also meistens installiert.
Warte ein, zwei Minuten und prüfe mit `ver`.

## 6. Fehlerbehebung

| du siehst | was es bedeutet / was zu tun ist |
|---|---|
| Der Sender meldet, das Manifest wurde abgelehnt (bad manifest) | die `.mota` ist für ein anderes Board oder ein anderes Image (vergleiche `ota image` mit der Basis der Datei), oder das Board kann ihren Codec nicht anwenden (nRF52 ohne den OTA-Bootloader) |
| `busy` | ein anderes Update ist zwischengespeichert; brich es zuerst mit `ota abort` ab |
| Ein Stromausfall oder Reboot während der Übertragung | nichts zu tun: Der Sender macht mit den bereits zwischengespeicherten Blöcken weiter |
| `drops` steigt immer weiter | eine schlechte Verbindung: Wähle eine andere Route oder eine niedrigere Rate |
| `Err - nothing complete staged` nach `ota install` | eine Installation ist schon gelaufen: Prüfe `ver` und `ota status` |
| `last update rolled back` (ESP32) | das neue Image wurde nicht innerhalb der Stunde bestätigt; das alte läuft. Installiere erneut und sorge dafür, dass sich ein Admin anmeldet |
| `last install failed` (nRF52) | der Bootloader hat es vor dem Schreiben abgelehnt (falsche Basis oder falscher Codec); das alte Image läuft |
| nRF52 hängt im Bootloader, keine App (LED dunkel, nur UF2-Laufwerk oder DFU) | das Schreiben ist fehlgeschlagen oder wurde auf einem Bootloader ohne Resume unterbrochen: Flashe neu über USB (UF2 oder serielles DFU) oder Bluetooth-DFU |

## 7. Abbrechen

Wenn du `ota abort` über die CLI oder ABORT aus einer Upgrade-App sendest, wird das zwischengespeicherte Update verworfen. Ein vollständiges Update liegt bereits im Flash und ist nach einem Reboot wieder da, bis es installiert oder abgebrochen wird.

## CLI

| Befehl | |
|---|---|
| `get pces.ota` / `set pces.ota on\|off` | Updates über das Mesh ein oder aus. Standard **aus**|
| `ota status` | das Update, der Boot-Zustand und der Installer (Schritt 4) |
| `ota image` | das laufende Image: `<hw_id> <version> target <target_id> body <body hash> len <body length>`; ein delta wird für diesen Body-Hash erstellt |
| `ota install` | das vollständig zwischengespeicherte Update installieren und neu starten |
| `ota abort` | das zwischengespeicherte Update verwerfen |
| `ota confirm` | ESP32: ein neues Image behalten, das auf pending verify steht |

## Eigene vollständige Firmware-Images bauen

- `pio run -e <env>` für die `*_pces_ota`-env eines Boards:

  | Board | env |
  |---|---|
  | Seeed SenseCAP Solar | `SenseCap_Solar_repeater_pces_ota` |
  | Heltec MeshTower S1 V2 | `Heltec_tower_v2_repeater_pces_ota` |
  | RAK WisBlock RAK4631 | `RAK_4631_repeater_pces_ota` |
  | RAK WisBlock RAK3401 + RAK13302 1 W | `RAK_3401_repeater_pces_ota` |
  | Heltec T114 (mit / ohne Display) | `Heltec_t114_repeater_pces_ota`, `Heltec_t114_without_display_repeater_pces_ota` |
  | B&Q Station G3 | `Station_G3_ESP32_repeater_pces_ota` |
  | Heltec WiFi LoRa 32 V3 | `Heltec_v3_repeater_pces_ota` |
  | Heltec V4 | `heltec_v4_repeater_pces_ota` |

  Der `EndF`-Hook (`tools/mota/pio_endf.py`) hängt
  die Identität des Images an; auf nRF52 braucht er `intelhex` im eigenen Python von PlatformIO (`<platformio python> -m
  pip install intelhex`, oder `<venv>/bin/pip install intelhex` bei einer venv-Installation); ohne es bricht der Build
  beim `.hex` ab.
- Nur Images aus derselben env werden angenommen (die Target-ID wird aus dem env-Namen abgeleitet). Eine OTA-env
  ist die Repeater-env des Boards plus `-D PCES_OTA -D OTA_FLASH_STORE -D MOTA_HW_ID='"<board>"'`,
  `src/helpers/ota/` und der `EndF`-Post-Build-Hook; der SenseCAP fügt
  `-D MOTA_NRF52_APP_BASE_ADDR=0x27000` hinzu (sein SoftDevice ist S140 7.3.0).
- nRF52-Bootloader: `make BOARD=<board>` im Bootloader-Repo (vk496/Adafruit_nRF52_Bootloader_OTAFIX,
  Branch `feature/ota-delta-apply`, mit den Patches in `tools/bootloader/`): `sensecap_solar_p1`,
  `heltec_t114` (der T114 und der MeshTower), `wiscore_rak4631_board` (der RAK4631 und der RAK3401).
  Installiere ihn über USB (seine `update-*.uf2` auf das UF2-Laufwerk). Das Release enthält sie fertig gebaut.
- **Baue reproduzierbar.** Ein delta wird aus genau dem Image erstellt, das ein Node ausführt. Bibliotheken kompilieren
  `__DATE__ __TIME__` in das Image (RadioLib, der RNG von Crypto: 11 Byte), setze also `SOURCE_DATE_EPOCH` für
  jeden Build: Dieselbe Quelle und derselbe Wert ergeben dann dasselbe Image, Byte für Byte, und ein delta
  kann aus einem Neubau erstellt werden. Ohne das behalte jede geflashte `firmware.hex` (oder die `.bin` im DFU-`.zip`,
  die `EndF` enthält) und erstelle das nächste delta daraus.
- **Releases.** Die `PCES Release`-Action (`.github/workflows/pces-release.yml`, bei einem gepushten Tag oder über Run
  workflow) baut jedes Board in `tools/release/boards.json` mit dem Tag als Version und
  `SOURCE_DATE_EPOCH` auf den Zeitpunkt des letzten Commits gesetzt, der etwas außerhalb von `docs/`, `tools/`,
  `.github/` und `*.md` geändert hat (ein annotierter Tag kann ihn mit einer Zeile `source-date-epoch: <seconds>` festlegen). Für
  jedes Board mit Updates über das Mesh erstellt sie ein Zip mit den Images, dem nRF52-OTA-Bootloader,
  `install.txt`, `about.txt`, `SHA256SUMS` und `deltas/` (eine `.mota` von jedem früheren Release-Image,
  jede durch Anwenden geprüft; eine, die zu groß zum Zwischenspeichern ist, wird als nur USB aufgeführt), dazu `images.json` für das
  Release. Der nRF52-Bootloader wird aus dem neuesten früheren Zip übernommen, sonst aus
`tools/release/bootloaders/` genommen. Boards sind in `boards.json` nach Art aufgeführt: `nrf52_ota` und `esp32_ota`
haben Updates über das Mesh, `nrf52` und `esp32` nicht und bekommen ein `<env>_NO_OTA-<tag>.zip` mit ihren USB-,
Bluetooth- oder Wi-Fi-Images. `tools/release/release.py` stellt alles zusammen. Das Release bleibt als Entwurf zum Prüfen
  und Veröffentlichen liegen. Tests: `pytest tools/mota tools/release`.
