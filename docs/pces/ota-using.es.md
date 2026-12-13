🌐 [English](ota-using.md) · **Español (traducción automática)**
<!-- Machine translation of ota-using.md at 70d6f1af, made by tools/release/translate_docs.py. Edit the English page, not this one. -->

# LoRa-OTA: actualizar el firmware de un repetidor a través de la malla 

## Descripción general 
Con el firmware de repetidor PCES, un repetidor puede recibir una actualización de firmware por LoRa: una estación con sesión iniciada como
su administrador le envía un archivo `.mota` bloque a bloque, el repetidor comprueba y guarda cada bloque, y
solo instala cuando el administrador escribe `ota install`. La estación envía estos bloques en modo **direct** por una ruta que elige,
**nunca hace flood** y **regula su ritmo** según un presupuesto de tiempo en el aire que tú fijas ("ventanas").

Esta página cubre la parte del operador: qué necesitas, cómo enviar una actualización, cómo leer las
respuestas del repetidor y qué hacer cuando algo sale mal. El protocolo en sí, para quien escriba un emisor o un
receptor, está en [`ota_protocol_spec.md`](ota_protocol_spec.md).


## Hardware compatible

| Placa | Plataforma | Cómo se instala | Espacio para un `.mota` |
|---|---|---|---|
| Seeed SenseCAP Solar | nRF52 | Bootloader OTA (`sensecap_solar_p1`), sin rollback | 84 KB |
| Heltec MeshTower S1 V2 | nRF52 | Bootloader OTA (`heltec_t114`), sin rollback | 88 KB |
| RAK WisBlock RAK4631 | nRF52 | Bootloader OTA (`wiscore_rak4631_board`), sin rollback | 88 KB |
| RAK WisBlock RAK3401 + RAK13302 1 W | nRF52 | el bootloader OTA de la RAK4631, sin rollback | 88 KB |
| Heltec T114 (con / sin pantalla) | nRF52 | Bootloader OTA (`heltec_t114`), sin rollback | 88 KB |
| B&Q Station G3 | ESP32 | Ranuras de aplicación A/B, rollback | unos 56 KB |
| Heltec WiFi LoRa 32 V3 | ESP32 | Ranuras de aplicación A/B, rollback | unos 2 MB |
| Heltec V4 | ESP32 | Ranuras de aplicación A/B, rollback | unos 5 MB |

- **Sin rollback (nRF52):** el bootloader escribe la nueva imagen sobre la anterior. Si esa escritura falla,
  el nodo necesita DFU por USB o Bluetooth in situ, así que actualiza solo repetidores a los que alguien pueda llegar, con una imagen
  que ya haya funcionado en una unidad de banco. Con el bootloader con reanudación (`ota status` dice `bl: ok, resumes`), un
  corte de alimentación durante la escritura se completa en el siguiente encendido.
- **Rollback (ESP32):** la nueva imagen va a la otra ranura de aplicación. Debe confirmarse en menos de una hora
  (paso 5), o el repetidor vuelve por sí solo a la imagen anterior.
- **Espacio para un `.mota`:** el delta más grande que la placa puede preparar. Un cambio solo de versión ocupa 1 o 2
  bloques; un cambio de código mayor puede ocupar decenas de KB (en ESP32, la compresión LZMA lo mantiene pequeño). Un delta
  demasiado grande para prepararse es solo por USB.
- Los detalles de cada placa (distribución de la flash, pines del bootloader, qué se probó) están en el
  apéndice A de la especificación.

## 1. Preparar el repetidor en el banco

1. Instala el bootloader de la placa y el software de repetidor por USB (su zip de la versión trae `install.txt`).
2. Activa las actualizaciones: `set pces.ota on` (por defecto **off**: hasta entonces el repetidor no responde a ninguna solicitud de
   actualización). 
3. Comprueba: `ota status` debe decir `ota on, idle; boot normal;` y luego `slots: A/B` (ESP32) o
   `bl: ok, resumes` (nRF52). Cualquier otra cosa después de `bl:` significa que todavía no puede instalar (paso 4).
4. Despliega tu repetidor en campo

## 2. Obtener el archivo delta `.mota` correcto

Un delta se crea para una combinación exacta de hardware y firmware de repetidor. Pregúntale al repetidor cuál ejecuta. Por ejemplo:

```
ota image
> Heltec_t114 1.18.0-pces_v1.1.2 target 517ea76a body c4714b3031e9823d len 425340
```

El hash `body` es lo que importa para generar el archivo delta .mota (la versión es para las personas). Tienes dos opciones.
Usa el o los archivos .mota incluidos en el archivo .zip de la placa o genera tu propio archivo:

- **Deltas incluidos:** el zip de cada placa tiene una carpeta `deltas/`, un `.mota` desde cada imagen de versión anterior hasta la
  nueva, y `deltas/README.txt` los lista por hash de body. Un par listado sin `file` es demasiado grande para prepararse: solo por USB.
- **Generar un delta:** en Windows, `make_delta.exe OLD NEW -o your.mota`, de la subsección de la página de la versión->assets. O bien,
usa `tools/mota/make_delta.py ` con los mismos argumentos. Comprueba el delta aplicándolo y termina con el estado 2 cuando
es demasiado grande para prepararse.

## 3. Enviar el archivo delta

1. Establece una ruta directa al repetidor que vas a actualizar; inicia sesión como administrador para obtener una ruta MeshCore o usa PCES Find Best Path
2. Selecciona el archivo .mota necesario para actualizar tu repetidor
3. Selecciona cuántas ventanas de datos por hora (es decir, la carga de tiempo en el aire) quieres usar (60/h es lo más rápido)
4. Haz clic en Start/Send

| **Firmware en la pantalla de inicio** | **El archivo pasa la comprobación** | **Selecciona repetidor y ruta** | **Ventanas por hora, luego Start** |
|---|---|---|---|
| ![Mosaico de Firmware](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-1-home.png) | ![Archivo comprobado](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-2-file.png) | ![Repetidor y ruta](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-3-repeater.png) | ![Presupuesto y Start](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-4-start.png) |
 
- Qué esperar a través de un relé a SF7 / 62.5 kHz: un delta de 13 bloques a 60 ventanas por hora tardó unos
26 minutos, uno de 20 bloques alrededor de una hora.
- Cada ventana DATA dura unos 4.5 s en el aire en cada transmisor de
la ruta.
- Una transferencia sobrevive a que el emisor se reinicie y a que el repetidor se reinicie: continúa a partir de los
bloques ya preparados.

## 4. Supervisar el progreso

Una vez iniciada, la actualización OTA avanzará con los siguientes pasos:
1. Enviar un manifiesto de los datos necesarios. Luego los hashes de esos bloques de datos ("leaves")
2. Comprobar si ya hay bloques de datos de este manifiesto disponibles (una reanudación)
3. Enviar y preparar los bloques de datos

El estado en el lado del repetidor se puede comprobar con `ota status`. Algunos ejemplos de salida:

```
ota on, idle; boot normal; bl: ok, resumes
ota on, receiving 12/32 blocks, leaves 32, drops 0, 3CA8FC77 1.18.0-pces_v1.1.2 delta; boot normal; bl: ok, resumes
ota on, complete 32/32 blocks, leaves 32, drops 0, 3CA8FC77 1.18.0-pces_v1.1.2 delta; boot normal; bl: ok, resumes
ota on, idle; boot pending verify, 47 min left; slots: A/B
ota on, idle; boot normal, confirmed by own advert relayed; slots: A/B
```
Estos representan los distintos estados en los que puede estar tu repetidor: inactivo, recibiendo bloques, totalmente preparado y a la espera de instalación, instalado pero
a la espera de confirmación para evitar el rollback, y confirmado.

| **Enviando bloques** | **Preparado y comprobado** | **Instalar, tras confirmar** | **Instalado, confirmado** |
|---|---|---|---|
| ![Enviando bloques](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-5-sending.png) | ![Listo para instalar](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-6-staged.png) | ![Botón de instalar](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-7-install.png) | ![Instalado](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-8-installed.png) |

### Interpretar lo que informa `ota status`

`ota on` / `ota off` es `set pces.ota`. Luego `idle` cuando no hay nada preparado; si no,
`<state> <have>/<total> blocks, leaves <n>, drops <n>, <id> <version> full|delta`:

| Estado | Significado |
|---|---|
| `idle` | no hay nada preparado |
| `manifest` | un emisor ha empezado; está llegando la descripción de la actualización (tamaño, destino, hashes) |
| `leaves` | están llegando los hashes de comprobación (4 bytes por bloque). Tras un reinicio a mitad de la transferencia vuelve aquí: los hashes estaban en RAM, los bloques recibidos se conservan |
| `receiving` | están llegando bloques |
| `complete` | todos los bloques han llegado y están comprobados: listo para `ota install` |
| `failed` | la actualización fue rechazada o descartada; el emisor tiene que empezar de nuevo (`ota abort`, y luego enviar otra vez) |

| Campos de recepción | Significado |
|---|---|
| `12/32 blocks` | bloques (de 1 KB cada uno) recibidos, del total |
| `leaves 32` | hashes de comprobación recibidos; un bloque solo se puede comprobar cuando ha llegado su hash |
| `drops 0` | bloques descartados porque no coincidían con su hash (dañados por el camino; se envían de nuevo). Un contador que no deja de subir indica un enlace malo |
| `3CA8FC77` | los primeros 4 bytes del id de la actualización, para distinguir transferencias |
| `1.18.0-pces_v1.1.2` | la versión que instala la actualización (`?` hasta que se conoce) |
| `delta` / `full` | un cambio respecto a la imagen que ejecuta ahora, o una imagen completa |

| Campos de arranque | Significado |
|---|---|
| `normal` | funcionando con normalidad |
| `normal, confirmed by <how>` | ESP32, primer arranque tras una instalación: la nueva imagen se conserva. `<how>`: `admin login`, `own advert relayed` (otro repetidor repitió su advert, así que transmite y recibe) u `ota confirm` |
| `pending verify, N min left` | ESP32: la nueva imagen está a prueba; sin una confirmación a tiempo vuelve a la imagen anterior |
| `last update rolled back` | ESP32: la última imagen nueva no se confirmó; se vuelve a ejecutar la anterior |
| `last install failed` | nRF52: el bootloader rechazó la actualización antes de escribir; la imagen anterior sigue en ejecución |

| Campos de instalación | Significado |
|---|---|
| `slots: A/B` | ESP32: no se necesita un bootloader especial; el rollback funciona |
| `bl: ok, resumes` | nRF52: el bootloader OTA con reanudación: un corte de alimentación durante la instalación se completa en el siguiente encendido |
| `bl: ok` | nRF52: un bootloader OTA sin reanudación (o un firmware demasiado antiguo para informarlo): funciona, pero un corte de alimentación durante la instalación requiere USB |
| `bl: no OTA bootloader` | nRF52: el bootloader de fábrica; las actualizaciones se rechazan antes de enviar ningún bloque. Instala el bootloader OTA por USB |
| `bl: too old` | nRF52: un bootloader OTA que no puede aplicar este tipo de actualización |
| `bl: built for another app start` | nRF52: este firmware se compiló para una distribución de SoftDevice distinta de la que tiene la placa |

## 5. Instalar

**!Ante todo, asegúrate de tener un buen margen de batería!**

`ota on, complete 32/32 blocks, leaves 32, drops 0, 3CA8FC77 1.18.0-pces_v1.1.2 delta; boot normal; bl: ok, resumes`

Cuando `ota status` diga `complete`, envía `ota install`. El repetidor vuelve a comprobar cada bloque, responde `OK - ...` y se reinicia.

O bien, supervisa e instala con Wadamesh:

| **Preparado y comprobado** | **Instalar, tras confirmar** | **Instalado, confirmado** |
|---|---|---|
| ![Listo para instalar](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-6-staged.png) | ![Botón de instalar](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-7-install.png) | ![Instalado](https://raw.githubusercontent.com/mspenard603-ui/wadamesh-PCES/d4c792c9778d85a1d31b42f96b69f772b7c461fb/docs/pces/ota-8-installed.png) |


- **nRF52:** el bootloader escribe la nueva imagen (unos 45 s para una imagen de 470 KB) y arranca con ella.
- **ESP32:** arranca la nueva imagen en **pending verify**. Se conserva si, dentro de la hora, un
  administrador inicia sesión por LoRa (Wadamesh lo hace por sí solo unos 90 s después de Install), o el repetidor oye
  su propio advert retransmitido por un vecino (envía uno 20 s después del arranque y luego cada 15 minutos), o
  escribes `ota confirm` en el nodo. Si no, vuelve a la imagen anterior. Un corte de alimentación en esa hora también
  provoca el rollback: vuelve a enviar el archivo .mota.
- **Ajusta el reloj** después, en las placas sin reloj respaldado por batería (las placas nRF52): vuelven
  con la fecha por defecto de MeshCore, y los demás nodos ignoran sus adverts hasta que se ajusta. Wadamesh envía
  `time <seconds>` por sí solo; si no, envía `clock sync`.
- **Comprueba:** `ver` muestra la nueva versión, `ota image` el nuevo hash de body (el siguiente delta se crea a partir de él),
  `ota status` `boot normal`.

¿No hay respuesta a `ota install`? El repetidor se reinicia justo después de responder, así que normalmente ya ha instalado.
Espera uno o dos minutos y comprueba con `ver`.

## 6. Solución de problemas

| ves | qué significa / qué hacer |
|---|---|
| El emisor dice que el manifiesto fue rechazado (manifiesto incorrecto) | el `.mota` es para otra placa u otra imagen (compara `ota image` con la base del archivo), o la placa no puede aplicar su códec (nRF52 sin el bootloader OTA) |
| `busy` | hay otra actualización preparada; primero hazle `ota abort` |
| Un corte de alimentación o un reinicio durante la transferencia | no hay nada que hacer: el emisor continúa a partir de los bloques ya preparados |
| `drops` no deja de subir | un enlace malo: elige otra ruta o un ritmo menor |
| `Err - nothing complete staged` después de `ota install` | ya se ejecutó una instalación: comprueba `ver` y `ota status` |
| `last update rolled back` (ESP32) | la nueva imagen no se confirmó dentro de la hora; se ejecuta la anterior. Vuelve a instalar y asegúrate de que un administrador inicie sesión |
| `last install failed` (nRF52) | el bootloader la rechazó antes de escribir (base o códec incorrectos); se ejecuta la imagen anterior |
| nRF52 atascado en el bootloader, sin aplicación (LED apagado, solo unidad UF2 o DFU) | la escritura falló, o se interrumpió en un bootloader sin reanudación: vuelve a flashear por USB (UF2 o DFU por serie) o por DFU Bluetooth |

## 7. Abortar

Enviar `ota abort` por CLI o ABORT desde una aplicación de actualización descarta la actualización preparada. Una actualización completa ya está en la flash y vuelve tras un reinicio hasta que se instala o se aborta.

## CLI

| Comando | |
|---|---|
| `get pces.ota` / `set pces.ota on\|off` | actualizaciones a través de la malla activadas o desactivadas. Por defecto **off**|
| `ota status` | la actualización, el estado de arranque y el instalador (paso 4) |
| `ota image` | la imagen en ejecución: `<hw_id> <version> target <target_id> body <body hash> len <body length>`; un delta se crea para ese hash de body |
| `ota install` | instala la actualización preparada completa y reinicia |
| `ota abort` | descarta la actualización preparada |
| `ota confirm` | ESP32: conserva una nueva imagen que está en pending verify |

## Compilar tus propias imágenes de firmware completas

- `pio run -e <env>` para el env `*_pces_ota` de una placa:

  | placa | env |
  |---|---|
  | Seeed SenseCAP Solar | `SenseCap_Solar_repeater_pces_ota` |
  | Heltec MeshTower S1 V2 | `Heltec_tower_v2_repeater_pces_ota` |
  | RAK WisBlock RAK4631 | `RAK_4631_repeater_pces_ota` |
  | RAK WisBlock RAK3401 + RAK13302 1 W | `RAK_3401_repeater_pces_ota` |
  | Heltec T114 (con / sin pantalla) | `Heltec_t114_repeater_pces_ota`, `Heltec_t114_without_display_repeater_pces_ota` |
  | B&Q Station G3 | `Station_G3_ESP32_repeater_pces_ota` |
  | Heltec WiFi LoRa 32 V3 | `Heltec_v3_repeater_pces_ota` |
  | Heltec V4 | `heltec_v4_repeater_pces_ota` |

  El hook `EndF` (`tools/mota/pio_endf.py`) añade
  la identidad de la imagen; en nRF52 necesita `intelhex` en el Python propio de PlatformIO (`<platformio python> -m
  pip install intelhex`, o `<venv>/bin/pip install intelhex` para una instalación en venv); sin él la compilación
  se detiene en el `.hex`.
- Solo se aceptan imágenes del mismo env (el id de destino se deriva del nombre del env). Un env
  OTA es el env de repetidor de la placa más `-D PCES_OTA -D OTA_FLASH_STORE -D MOTA_HW_ID='"<board>"'`,
  `src/helpers/ota/` y el hook posterior a la compilación `EndF`; la SenseCAP añade
  `-D MOTA_NRF52_APP_BASE_ADDR=0x27000` (su SoftDevice es S140 7.3.0).
- Bootloaders nRF52: `make BOARD=<board>` en el repositorio del bootloader (vk496/Adafruit_nRF52_Bootloader_OTAFIX,
  rama `feature/ota-delta-apply`, con los parches de `tools/bootloader/`): `sensecap_solar_p1`,
  `heltec_t114` (la T114 y la MeshTower), `wiscore_rak4631_board` (la RAK4631 y la RAK3401).
  Instálalo por USB (su `update-*.uf2` en la unidad UF2). La versión publicada los incluye ya compilados.
- **Compila de forma reproducible.** Un delta se crea a partir de la imagen exacta que ejecuta un nodo. Las bibliotecas compilan
  `__DATE__ __TIME__` dentro de la imagen (RadioLib, el RNG de Crypto: 11 bytes), así que fija `SOURCE_DATE_EPOCH` en
  cada compilación: el mismo código fuente y el mismo valor dan entonces la misma imagen, byte a byte, y se puede crear un delta
  a partir de una recompilación. Sin ello, guarda cada `firmware.hex` flasheado (o el `.bin` del `.zip` de DFU,
  que lleva `EndF`) y crea el siguiente delta a partir de él.
- **Versiones publicadas.** La Action `PCES Release` (`.github/workflows/pces-release.yml`, al hacer push de una etiqueta o con Run
  workflow) compila cada placa de `tools/release/boards.json` con la etiqueta como versión y
  `SOURCE_DATE_EPOCH` fijado a la hora del último commit que cambió algo fuera de `docs/`, `tools/`,
  `.github/` y `*.md` (una etiqueta anotada puede fijarlo con una línea `source-date-epoch: <seconds>`). Para
  cada placa con actualizaciones a través de la malla crea un zip con las imágenes, el bootloader OTA nRF52,
  `install.txt`, `about.txt`, `SHA256SUMS` y `deltas/` (un `.mota` desde cada imagen de versión anterior,
  cada uno comprobado aplicándolo; uno demasiado grande para prepararse se lista como solo USB), más `images.json` para la
  versión. El bootloader nRF52 se toma del zip anterior más reciente o, si no, de
`tools/release/bootloaders/`. Las placas se listan por tipo en `boards.json`: `nrf52_ota` y `esp32_ota`
tienen actualizaciones a través de la malla, `nrf52` y `esp32` no, y reciben un `<env>_NO_OTA-<tag>.zip` con sus imágenes para USB,
Bluetooth o Wi-Fi. `tools/release/release.py` lo ensambla todo. La versión queda como borrador para revisarla
  y publicarla. Pruebas: `pytest tools/mota tools/release`.
