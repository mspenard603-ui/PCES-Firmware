🌐 [English](ota-using.md) · **Français (traduction automatique)**
<!-- Machine translation of ota-using.md at 70d6f1af, made by tools/release/translate_docs.py. Edit the English page, not this one. -->

# LoRa-OTA : mettre à jour le firmware d'un répéteur par le mesh 

## Présentation 
Avec le firmware de répéteur PCES, un répéteur peut recevoir une mise à jour de firmware par LoRa : une station connectée en tant
qu'administrateur lui envoie un fichier `.mota` bloc par bloc, le répéteur vérifie et conserve chaque bloc, et il
ne l'installe que lorsque l'administrateur tape `ota install`. La station envoie ces blocs **en direct** le long d'une route qu'elle choisit,
**jamais en flood**, et **règle elle-même son rythme** sur un budget de temps d'antenne que vous fixez (des « fenêtres »).

Cette page présente le côté opérateur : ce qu'il vous faut, comment envoyer une mise à jour, comment lire les
réponses du répéteur et que faire quand quelque chose tourne mal. Le protocole lui-même, pour qui écrit un émetteur ou un
récepteur, se trouve dans [`ota_protocol_spec.md`](ota_protocol_spec.md).


## Matériel pris en charge

| Carte | Plateforme | Mode d'installation | Place pour un `.mota` |
|---|---|---|---|
| Seeed SenseCAP Solar | nRF52 | bootloader OTA (`sensecap_solar_p1`), sans rollback | 84 Ko |
| Heltec MeshTower S1 V2 | nRF52 | bootloader OTA (`heltec_t114`), sans rollback | 88 Ko |
| RAK WisBlock RAK4631 | nRF52 | bootloader OTA (`wiscore_rak4631_board`), sans rollback | 88 Ko |
| RAK WisBlock RAK3401 + RAK13302 1 W | nRF52 | le bootloader OTA du RAK4631, sans rollback | 88 Ko |
| Heltec T114 (avec / sans écran) | nRF52 | bootloader OTA (`heltec_t114`), sans rollback | 88 Ko |
| B&Q Station G3 | ESP32 | emplacements d'application A/B, rollback | environ 56 Ko |
| Heltec WiFi LoRa 32 V3 | ESP32 | emplacements d'application A/B, rollback | environ 2 Mo |
| Heltec V4 | ESP32 | emplacements d'application A/B, rollback | environ 5 Mo |

- **Sans rollback (nRF52) :** le bootloader écrit la nouvelle image par-dessus l'ancienne. Si cette écriture échoue,
  le nœud nécessite un DFU par USB ou Bluetooth sur place ; ne mettez donc à jour que des répéteurs accessibles à quelqu'un, avec une image
  qui a déjà tourné sur une unité de banc. Avec le bootloader à reprise (`ota status` indique `bl: ok, resumes`), une
  coupure de courant pendant l'écriture est rattrapée à la mise sous tension suivante.
- **Rollback (ESP32) :** la nouvelle image va dans l'autre emplacement d'application. Elle doit être confirmée dans l'heure
  (étape 5), sinon le répéteur revient de lui-même à l'ancienne image.
- **Place pour un `.mota` :** le plus gros delta que la carte peut mettre en attente. Un simple changement de version tient en 1 ou 2
  blocs ; une modification de code plus importante peut atteindre des dizaines de Ko (sur ESP32, la compression LZMA le garde petit). Un delta
  trop gros pour être mis en attente ne peut passer que par USB.
- Les détails de chaque carte (organisation de la flash, broches du bootloader, ce qui a été testé) figurent dans l'annexe A
  de la spécification.

## 1. Préparer le répéteur sur le banc

1. Installez le bootloader de la carte et le logiciel de répéteur par USB (le zip de sa version contient `install.txt`).
2. Activez les mises à jour : `set pces.ota on` (par défaut **désactivé** : jusque-là, le répéteur ne répond à aucune requête
   de mise à jour). 
3. Vérifiez : `ota status` doit indiquer `ota on, idle; boot normal;` puis `slots: A/B` (ESP32) ou
   `bl: ok, resumes` (nRF52). Toute autre chose après `bl:` signifie qu'il ne peut pas encore installer (étape 4).
4. Déployez votre répéteur sur le terrain

## 2. Obtenir le bon fichier delta `.mota`

Un delta est fait pour une combinaison exacte de matériel et de firmware de répéteur. Demandez au répéteur laquelle il exécute. Par exemple :

```
ota image
> Heltec_t114 1.18.0-pces_v1.1.2 target 517ea76a body c4714b3031e9823d len 425340
```

C'est le hash `body` qui compte pour la génération du fichier delta .mota (la version est destinée aux humains). Vous avez deux possibilités.
Utilisez le ou les fichiers .mota fournis dans le fichier .zip de la carte, ou générez votre propre fichier :

- **Deltas inclus :** le zip de chaque carte contient un dossier `deltas/`, un `.mota` depuis chaque image de version antérieure vers la
  nouvelle, et `deltas/README.txt` les liste par hash de body. Une paire listée sans `file` est trop grosse pour être mise en attente : USB uniquement.
- **Générer un delta :** sous Windows, `make_delta.exe OLD NEW -o your.mota`, depuis la sous-section release->assets de la page. Ou bien,
utilisez`tools/mota/make_delta.py ` avec les mêmes arguments. Il vérifie le delta en l'appliquant, et se termine avec le code de sortie 2 lorsqu'il
est trop gros pour être mis en attente.

## 3. Envoyer le fichier delta

1. Établissez une route directe vers le répéteur à mettre à jour ; connectez-vous en administrateur pour une route MeshCore ou utilisez PCES Find Best Path
2. Sélectionnez le fichier .mota nécessaire à la mise à jour de votre répéteur
3. Sélectionnez le nombre de fenêtres de données par heure (c'est-à-dire la charge en temps d'antenne) que vous souhaitez utiliser (60/h est le plus rapide)
4. Cliquez sur Start/Send

| **Firmware sur l'écran d'accueil** | **Le fichier est validé** | **Choisir le répéteur et la route** | **Fenêtres par heure, puis Start** |
|---|---|---|---|
| ![Tuile Firmware](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-1-home.png) | ![Fichier vérifié](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-2-file.png) | ![Répéteur et route](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-3-repeater.png) | ![Budget et Start](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-4-start.png) |
 
- À quoi s'attendre via un relais à SF7 / 62,5 kHz : un delta de 13 blocs à 60 fenêtres par heure a pris environ
26 minutes, un delta de 20 blocs environ une heure.
- Chaque fenêtre DATA représente environ 4,5 s d'émission à chaque émetteur de
la route.
- Un transfert survit au redémarrage de l'émetteur et au redémarrage du répéteur : il reprend à partir des
blocs déjà mis en attente.

## 4. Suivre la progression

Une fois lancée, la mise à jour OTA progresse selon les étapes suivantes :
1. Envoi d'un manifeste des données nécessaires. Puis des hashs de ces blocs de données (les « feuilles »)
2. Vérification de la présence éventuelle de blocs de données de ce manifeste (une reprise)
3. Envoi et mise en attente des blocs de données

L'état côté répéteur peut être consulté avec `ota status`. Quelques exemples de sortie :

```
ota on, idle; boot normal; bl: ok, resumes
ota on, receiving 12/32 blocks, leaves 32, drops 0, 3CA8FC77 1.18.0-pces_v1.1.2 delta; boot normal; bl: ok, resumes
ota on, complete 32/32 blocks, leaves 32, drops 0, 3CA8FC77 1.18.0-pces_v1.1.2 delta; boot normal; bl: ok, resumes
ota on, idle; boot pending verify, 47 min left; slots: A/B
ota on, idle; boot normal, confirmed by own advert relayed; slots: A/B
```
Ils représentent les différents états dans lesquels votre répéteur peut se trouver : inactif, en cours de réception de blocs, entièrement mis en attente et en attente d'installation, installé mais
en attente de confirmation pour éviter le retour arrière, et confirmé.

| **Envoi des blocs** | **Mis en attente et vérifié** | **Installation, après votre confirmation** | **Installé, confirmé** |
|---|---|---|---|
| ![Envoi des blocs](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-5-sending.png) | ![Prêt à installer](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-6-staged.png) | ![Bouton d'installation](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-7-install.png) | ![Installé](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-8-installed.png) |

### Interpréter ce que rapporte `ota status`

`ota on` / `ota off` correspond à `set pces.ota`. Vient ensuite `idle` quand rien n'est en attente, sinon
`<state> <have>/<total> blocks, leaves <n>, drops <n>, <id> <version> full|delta` :

| État | Signification |
|---|---|
| `idle` | rien en attente |
| `manifest` | un émetteur a commencé ; la description de la mise à jour (taille, cible, hashs) est en cours d'arrivée |
| `leaves` | les hashs de vérification arrivent (4 octets par bloc). Après un redémarrage en cours de transfert, l'état revient ici : les hashs étaient en RAM, les blocs reçus sont conservés |
| `receiving` | les blocs arrivent |
| `complete` | tous les blocs sont arrivés et vérifiés : prêt pour `ota install` |
| `failed` | la mise à jour a été refusée ou abandonnée ; l'émetteur doit recommencer (`ota abort`, puis renvoyer) |

| Champs de réception | Signification |
|---|---|
| `12/32 blocks` | blocs (1 Ko chacun) reçus, sur le total |
| `leaves 32` | hashs de vérification reçus ; un bloc ne peut être vérifié qu'une fois son hash arrivé |
| `drops 0` | blocs rejetés parce qu'ils ne correspondaient pas à leur hash (endommagés en route ; ils sont renvoyés). Un compteur qui ne cesse de monter signale une mauvaise liaison |
| `3CA8FC77` | les 4 premiers octets de l'id de la mise à jour, pour distinguer les transferts |
| `1.18.0-pces_v1.1.2` | la version que la mise à jour installe (`?` tant qu'elle n'est pas connue) |
| `delta` / `full` | une modification par rapport à l'image actuellement exécutée, ou une image complète |

| Champs de démarrage | Signification |
|---|---|
| `normal` | fonctionnement habituel |
| `normal, confirmed by <how>` | ESP32, premier démarrage après une installation : la nouvelle image est conservée. `<how>` : `admin login`, `own advert relayed` (un autre répéteur a répété son advert, donc il émet et reçoit) ou `ota confirm` |
| `pending verify, N min left` | ESP32 : la nouvelle image est à l'essai ; sans confirmation à temps, il revient à l'image précédente |
| `last update rolled back` | ESP32 : la dernière nouvelle image n'a pas été confirmée ; la précédente tourne de nouveau |
| `last install failed` | nRF52 : le bootloader a refusé la mise à jour avant d'écrire ; l'ancienne image tourne toujours |

| Champs d'installation | Signification |
|---|---|
| `slots: A/B` | ESP32 : aucun bootloader spécial nécessaire ; le rollback fonctionne |
| `bl: ok, resumes` | nRF52 : le bootloader OTA avec reprise : une coupure de courant pendant l'installation est rattrapée à la mise sous tension suivante |
| `bl: ok` | nRF52 : un bootloader OTA sans reprise (ou un firmware trop ancien pour l'indiquer) : fonctionne, mais une coupure de courant pendant l'installation nécessite l'USB |
| `bl: no OTA bootloader` | nRF52 : le bootloader d'origine ; les mises à jour sont refusées avant l'envoi du moindre bloc. Installez le bootloader OTA par USB |
| `bl: too old` | nRF52 : un bootloader OTA qui ne sait pas appliquer ce type de mise à jour |
| `bl: built for another app start` | nRF52 : ce firmware a été compilé pour une autre organisation SoftDevice que celle de la carte |

## 5. Installer

**!Avant tout, assurez-vous d'avoir une bonne marge sur votre batterie !**

`ota on, complete 32/32 blocks, leaves 32, drops 0, 3CA8FC77 1.18.0-pces_v1.1.2 delta; boot normal; bl: ok, resumes`

Quand `ota status` indique `complete`, envoyez `ota install`. Le répéteur vérifie de nouveau chaque bloc, répond `OK - ...` et redémarre.

Ou bien, suivez et installez avec Wadamesh :

| **Mis en attente et vérifié** | **Installation, après votre confirmation** | **Installé, confirmé** |
|---|---|---|
| ![Prêt à installer](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-6-staged.png) | ![Bouton d'installation](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-7-install.png) | ![Installé](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-8-installed.png) |


- **nRF52 :** le bootloader écrit la nouvelle image (environ 45 s pour une image de 470 Ko) et la démarre.
- **ESP32 :** il démarre la nouvelle image en **pending verify**. Elle est conservée si, dans l'heure, soit un
  administrateur se connecte par LoRa (Wadamesh le fait de lui-même environ 90 s après Install), soit le répéteur entend
  son propre advert relayé par un voisin (il en envoie un 20 s après le démarrage, puis toutes les 15 minutes), soit vous
  tapez `ota confirm` sur le nœud. Sinon, il revient à l'ancienne image. Une coupure de courant pendant cette heure provoque aussi
  un retour arrière : renvoyez de nouveau le fichier .mota.
- **Réglez l'horloge** ensuite sur les cartes sans horloge sauvegardée par pile (les cartes nRF52) : elles
  redémarrent à la date par défaut de MeshCore, et les autres nœuds ignorent leurs adverts tant qu'elle n'est pas réglée. Wadamesh envoie
  `time <seconds>` de lui-même ; sinon, envoyez `clock sync`.
- **Vérifiez :** `ver` affiche la nouvelle version, `ota image` le nouveau hash de body (le prochain delta est fait à partir de celui-ci),
  `ota status` `boot normal`.

Pas de réponse à `ota install` ? Le répéteur redémarre juste après avoir répondu, il a donc généralement installé.
Attendez une minute ou deux et vérifiez avec `ver`.

## 6. Dépannage

| ce que vous voyez | ce que cela signifie / que faire |
|---|---|
| L'émetteur indique que le manifeste a été refusé (bad manifest) | le `.mota` est destiné à une autre carte ou à une autre image (comparez `ota image` à la base du fichier), ou la carte ne sait pas appliquer son codec (nRF52 sans le bootloader OTA) |
| `busy` | une autre mise à jour est en attente ; annulez-la d'abord avec `ota abort` |
| Une coupure de courant ou un redémarrage pendant le transfert | rien à faire : l'émetteur reprend à partir des blocs déjà mis en attente |
| `drops` ne cesse de monter | une mauvaise liaison : choisissez une autre route ou un débit plus faible |
| `Err - nothing complete staged` après `ota install` | une installation a déjà eu lieu : vérifiez `ver` et `ota status` |
| `last update rolled back` (ESP32) | la nouvelle image n'a pas été confirmée dans l'heure ; l'ancienne tourne. Réinstallez et assurez-vous qu'un administrateur se connecte |
| `last install failed` (nRF52) | le bootloader l'a refusée avant d'écrire (mauvaise base ou mauvais codec) ; l'ancienne image tourne |
| nRF52 bloqué dans le bootloader, sans application (LED éteinte, lecteur UF2 ou DFU uniquement) | l'écriture a échoué, ou a été interrompue sur un bootloader sans reprise : reflashez par USB (UF2 ou DFU série) ou par DFU Bluetooth |

## 7. Annuler

Envoyer `ota abort` via la CLI ou ABORT depuis une application de mise à jour abandonne la mise à jour en attente. Une mise à jour complète est déjà en flash et revient après un redémarrage jusqu'à ce qu'elle soit installée ou annulée.

## CLI

| Commande | |
|---|---|
| `get pces.ota` / `set pces.ota on\|off` | mises à jour par le mesh activées ou désactivées. Par défaut **désactivé**|
| `ota status` | la mise à jour, l'état de démarrage et l'installeur (étape 4) |
| `ota image` | l'image en cours d'exécution : `<hw_id> <version> target <target_id> body <body hash> len <body length>` ; un delta est fait pour ce hash de body |
| `ota install` | installer la mise à jour complète en attente et redémarrer |
| `ota abort` | abandonner la mise à jour en attente |
| `ota confirm` | ESP32 : conserver une nouvelle image en pending verify |

## Compiler vos propres images de firmware complètes

- `pio run -e <env>` pour l'env `*_pces_ota` d'une carte :

  | carte | env |
  |---|---|
  | Seeed SenseCAP Solar | `SenseCap_Solar_repeater_pces_ota` |
  | Heltec MeshTower S1 V2 | `Heltec_tower_v2_repeater_pces_ota` |
  | RAK WisBlock RAK4631 | `RAK_4631_repeater_pces_ota` |
  | RAK WisBlock RAK3401 + RAK13302 1 W | `RAK_3401_repeater_pces_ota` |
  | Heltec T114 (avec / sans écran) | `Heltec_t114_repeater_pces_ota`, `Heltec_t114_without_display_repeater_pces_ota` |
  | B&Q Station G3 | `Station_G3_ESP32_repeater_pces_ota` |
  | Heltec WiFi LoRa 32 V3 | `Heltec_v3_repeater_pces_ota` |
  | Heltec V4 | `heltec_v4_repeater_pces_ota` |

  Le hook `EndF` (`tools/mota/pio_endf.py`) ajoute
  l'identité de l'image ; sur nRF52, il nécessite `intelhex` dans le Python propre à PlatformIO (`<platformio python> -m
  pip install intelhex`, ou `<venv>/bin/pip install intelhex` pour une installation en venv) ; sans lui, la compilation
  s'arrête au `.hex`.
- Seules les images issues du même env sont acceptées (l'id de cible est dérivé du nom de l'env). Un env
  OTA est l'env de répéteur de la carte, plus `-D PCES_OTA -D OTA_FLASH_STORE -D MOTA_HW_ID='"<board>"'`,
  `src/helpers/ota/` et le hook post-compilation `EndF` ; le SenseCAP ajoute
  `-D MOTA_NRF52_APP_BASE_ADDR=0x27000` (son SoftDevice est le S140 7.3.0).
- Bootloaders nRF52 : `make BOARD=<board>` dans le dépôt du bootloader (vk496/Adafruit_nRF52_Bootloader_OTAFIX,
  branche `feature/ota-delta-apply`, avec les patchs de `tools/bootloader/`) : `sensecap_solar_p1`,
  `heltec_t114` (le T114 et le MeshTower), `wiscore_rak4631_board` (le RAK4631 et le RAK3401).
  Installez-le par USB (son `update-*.uf2` sur le lecteur UF2). La version les fournit déjà compilés.
- **Compilez de façon reproductible.** Un delta est fait à partir de l'image exacte qu'exécute un nœud. Des bibliothèques compilent
  `__DATE__ __TIME__` dans l'image (RadioLib, le RNG de Crypto : 11 octets) ; définissez donc `SOURCE_DATE_EPOCH` pour
  chaque compilation : la même source et la même valeur donnent alors la même image, octet pour octet, et un delta
  peut être fait à partir d'une recompilation. Sans cela, conservez chaque `firmware.hex` flashé (ou le `.bin` du `.zip`
  DFU, qui porte `EndF`) et faites le delta suivant à partir de celui-ci.
- **Versions.** L'Action `PCES Release` (`.github/workflows/pces-release.yml`, sur un tag poussé ou via Run
  workflow) compile chaque carte de `tools/release/boards.json` avec le tag comme version et
  `SOURCE_DATE_EPOCH` réglé sur l'heure du dernier commit ayant modifié quoi que ce soit hors de `docs/`, `tools/`,
  `.github/` et `*.md` (un tag annoté peut le fixer avec une ligne `source-date-epoch: <seconds>`). Pour
  chaque carte prenant en charge les mises à jour par le mesh, elle produit un zip avec les images, le bootloader OTA nRF52,
  `install.txt`, `about.txt`, `SHA256SUMS` et `deltas/` (un `.mota` depuis chaque image de version antérieure,
  chacun vérifié en l'appliquant ; un delta trop gros pour être mis en attente est listé comme USB uniquement), plus `images.json` pour la
  version. Le bootloader nRF52 est repris du zip antérieur le plus récent, sinon pris dans
`tools/release/bootloaders/`. Les cartes sont listées par type dans `boards.json` : `nrf52_ota` et `esp32_ota`
prennent en charge les mises à jour par le mesh, `nrf52` et `esp32` non, et reçoivent un `<env>_NO_OTA-<tag>.zip` avec leurs images USB,
Bluetooth ou Wi-Fi. `tools/release/release.py` assemble le tout. La version est laissée en brouillon, à vérifier
  et à publier. Tests : `pytest tools/mota tools/release`.
