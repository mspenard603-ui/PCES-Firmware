# nRF52 OTA bootloader: resume after a reset during the install

The nRF52 boards with updates over the mesh install with the OTA bootloader
(vk496/Adafruit_nRF52_Bootloader_OTAFIX, branch `feature/ota-delta-apply`, commit 21c8a9c). Its
in-place write of a new image takes about 45 s for a 470 KB image. A reset or power cut during that
write used to leave a half-written app that no longer started: detools kept its progress in RAM only.

`0001-ota-resume.patch` (on 21c8a9c) makes the write resume. Every step detools completes is logged
in flash, in the page just below the staged `.mota`, after the step's writes are flushed. At the next
boot, whatever woke the board, an unfinished log for the same `.mota` carries the write on from its
last logged step. Details: `docs/pces/ota_protocol_spec.md`, "Resume after a reset during the install".
`0002-resume-sim-double-cut.patch` fixes a check in the host test only (the bootloader is unchanged).

`0003-wake-from-off-not-dfu.patch` (the `-resume2` build, 2026-12-27): MeshCore powers some boards off
(System OFF) with a long press of the user button, and a press of the same button wakes them. On the
SenseCAP Solar that button is also the bootloader's DFU button, still held when the bootloader looks,
so every such wake started Bluetooth DFU (reported 2026-12-27). A wake from System OFF that isn't a
reset-pin reset is no longer taken as a DFU request. Holding the button while pressing reset, double
reset, the app's DFU requests and an invalid app still enter DFU.

## Build

```
git clone https://github.com/vk496/Adafruit_nRF52_Bootloader_OTAFIX
cd Adafruit_nRF52_Bootloader_OTAFIX
git checkout 21c8a9c
git submodule update --init
git am /path/to/PCES-Firmware/tools/bootloader/0001-ota-resume.patch \
       /path/to/PCES-Firmware/tools/bootloader/0002-resume-sim-double-cut.patch \
       /path/to/PCES-Firmware/tools/bootloader/0003-wake-from-off-not-dfu.patch
make -C test check       # host tests, including the power-cut test (resume_sim)
make BOARD=sensecap_solar_p1 GIT_VERSION=0.9.2-OTAFIX2.2-BP1.3-8-g21c8a9c-resume2 all
```

Boards: `sensecap_solar_p1` (SenseCAP Solar), `heltec_t114` (MeshTower S1 V2, Heltec T114), `wiscore_rak4631_board`
(RAK4631). `GIT_VERSION` names the build: without it the version is taken from `git describe`, which
names the local commit. The file to install is `_build/build-<board>/update-<board>_bootloader-<version>_nosd.uf2`
(copy it onto the board's UF2 drive). `INFO_UF2.TXT` then shows the version, and the repeater's
`ota status` says `bl: ok, resumes`.

## Checks (2026-12-27, -resume2)

- `make -C test check` passes. The three boards build: SenseCAP 34,456 B, T114 37,240 B, RAK4631 34,648 B.
- Not yet run on a device: the wake by the button after a long-press power-off, and DFU by
  button + reset, are to be checked on a SenseCAP Solar.

## Checks (2026-12-09, -resume1)

- `make -C test check`: the committed vector, the readback test and `resume_sim`.
- `resume_sim` with real RAK4631 builds: v1.1.1 -> v1.1.2 (925 flash operations) and v1.1.2 -> a
  build with `MESH_DEBUG` and packet logging (937): a power cut at every operation, whole and half
  done, then a boot; double cuts; DFU after a cut. Each install either completed or, cut before the
  app region was touched, left the old image and the approved `.mota` as they were. With the cache
  flush before each logged step removed, 1,858 of the checks fail.
- Sizes: SenseCAP 34,368 B, T114 37,152 B (93 % of the 39 KB region), RAK4631 34,560 B.
