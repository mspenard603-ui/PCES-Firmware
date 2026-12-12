> ## PCES repeater firmware (beta)
>
> This repo is **official MeshCore v1.18.0** plus what a repeater needs for PCES, the Path Computation
> Element Service (a best-path service for MeshCore). It **sends nothing on its own**: everything below
> answers only a request that comes direct. Everything else is stock MeshCore: it repeats, adverts and
> takes CLI commands like any repeater, and keeps its settings when you update.
>
> What it adds:
>
> - **Link stats:** how well it hears each neighboring repeater (SNR, spread, weight, age), from the
>   packets it receives anyway. Anonymous request `0x1C`; CLI `linkstats`. On by default.
> - **Channel load:** how busy its channel is (TX, decoded RX and busy shares, TX queue) per minute
>   and hour. Anonymous request `0x1D`; CLI `load`. On by default.
> - **PCES marker:** its adverts carry feature 1 = `0xC5xx`, so PCES can tell which repeaters answer.
> - **Airtime reserve for region codes** (from PCES v1.1.1): `set pces.reserve <percent>` keeps that share of
>   a repeater's airtime for region-scoped floods; under load it stops repeating unscoped floods first.
>   Off (0) by default, local only. Idea from ACETyr's forward filter. [Details](docs/pces/region_reserve.md).
> - **Per-source fairness for floods** (next release): `set pces.fair <load %>`: once the channel is loaded past
>   that line, each flood source is forwarded at most twice what the other sources average, so one chatty node
>   can't crowd out the rest. Floods only, off (0) by default, local only. [Details](docs/pces/fairness.md).
>   Both, step by step: [managing a busy channel](docs/pces/airtime-using.md).
> - **TX LED switch** (SenseCAP Solar): `set txled off` keeps the blue LED dark while transmitting.
> - **Firmware updates over the mesh** (beta; in the SenseCAP Solar, MeshTower S1 V2 and Station G3 downloads,
>   the Heltec V3, RAK4631 and T114 from the next release, the Heltec V4 and RAK3401 too but not yet tested on one): an admin's
>   station sends a firmware delta (`.mota`) to the repeater over LoRa, direct along a route it chooses,
>   never flooded; the repeater stages and checks it, and installs it only on `ota install`. Request
>   `0x1E`, admin login required, off until `set pces.ota on`. Built for the Station G3, Heltec V3 and V4
>   (ESP32: two app slots, rollback until the new image is confirmed), SenseCAP Solar, MeshTower S1 V2, RAK4631, RAK3401 and T114
>   (nRF52; these need the OTA bootloader, installed once over USB, and have no rollback). Run on air on
>   the SenseCAP Solar, MeshTower S1 V2, Station G3, Heltec V3, RAK4631 and T114, power cuts mid-transfer and
>   rollback included; not yet on the V4 or the RAK3401. Any station can send: each release ships a delta from every earlier
>   release image of the board (`deltas/` in its zip, `images.json`), `ota image` names the image a
>   repeater runs, and `tools/mota/make_delta.py` (Windows: `make_delta.exe` on the release page) makes a delta between any two builds. Specs:
>   [how to use it](docs/pces/ota-using.md), [the protocol](docs/pces/ota_protocol_spec.md).
>
> - **Download:** [release v1.18.0-pces_v1.1.0](https://github.com/mspenard603-ui/PCES-Firmware/releases/tag/v1.18.0-pces_v1.1.0):
>   one zip per board (SenseCAP Solar, MeshTower S1 V2; Heltec V3, V4, T114; RAK4631, RAK3401 1 W;
>   Station G2, G3), with `install.txt` for that board. The SenseCAP Solar and MeshTower S1 V2 zips include
>   firmware updates over the mesh and the OTA bootloader, the Station G3 zip updates over the mesh; the others
>   are marked `NO_OTA` (USB, Bluetooth or Wi-Fi only).
> - **What it is, install, CLI:** [PCES.md](PCES.md). **About PCES:** [PCES_about.md](docs/pces/PCES_about.md). **Specs:** [link stats](docs/pces/link-stats.md),
>   [channel load](docs/pces/load.md), [firmware updates over the mesh](docs/pces/ota-using.md) ([protocol](docs/pces/ota_protocol_spec.md)).
> - **Beta testers wanted:** tell us how it runs on your board:
>   [open a beta report](https://github.com/mspenard603-ui/PCES-Firmware/issues/new?template=beta-report.yml).
> - **Off switch:** `set pces.linkstats off`, `set pces.load off`, `set pces.ota off`. **Back to stock:** install stock
>   MeshCore v1.18.0 the same way.
>
> The source is on branch `main`; `git diff 81dbae5 main` shows every change.
> The rest of this README is MeshCore's own.

## About MeshCore

MeshCore is a lightweight, portable C++ library that enables multi-hop packet routing for embedded projects using LoRa and other packet radios. It is designed for developers who want to create resilient, decentralized communication networks that work without the internet.

## 🔍 What is MeshCore?

MeshCore now supports a range of LoRa devices, allowing for easy flashing without the need to compile firmware manually. Users can flash a pre-built binary using tools like Adafruit ESPTool and interact with the network through a serial console.
MeshCore provides the ability to create wireless mesh networks, similar to Meshtastic and Reticulum but with a focus on lightweight multi-hop packet routing for embedded projects. Unlike Meshtastic, which is tailored for casual LoRa communication, or Reticulum, which offers advanced networking, MeshCore balances simplicity with scalability, making it ideal for custom embedded solutions, where devices (nodes) can communicate over long distances by relaying messages through intermediate nodes. This is especially useful in off-grid, emergency, or tactical situations where traditional communication infrastructure is unavailable.

## ⚡ Key Features

* Multi-Hop Packet Routing
  * Devices can forward messages across multiple nodes, extending range beyond a single radio's reach.
  * Supports up to a configurable number of hops to balance network efficiency and prevent excessive traffic.
  * Nodes use fixed roles where "Companion" nodes are not repeating messages at all to prevent adverse routing paths from being used.
* Supports LoRa Radios – Works with Heltec, RAK Wireless, and other LoRa-based hardware.
* Decentralized & Resilient – No central server or internet required; the network is self-healing.
* Low Power Consumption – Ideal for battery-powered or solar-powered devices.
* Simple to Deploy – Pre-built example applications make it easy to get started.

## 🎯 What Can You Use MeshCore For?

* Off-Grid Communication: Stay connected even in remote areas.
* Emergency Response & Disaster Recovery: Set up instant networks where infrastructure is down.
* Outdoor Activities: Hiking, camping, and adventure racing communication.
* Tactical & Security Applications: Military, law enforcement, and private security use cases.
* IoT & Sensor Networks: Collect data from remote sensors and relay it back to a central location.

## 🚀 How to Get Started

- Watch the [MeshCore QuickStart Playlist](https://www.youtube.com/watch?v=iaFltojJrAc&list=PLshzThxhw4O4WU_iZo3NmNZOv6KMrUuF9) by The Comms Channel
- Watch the [MeshCore Technical Presentation](https://www.youtube.com/watch?v=OwmkVkZQTf4) by Liam Cottle.
- Read through our [Frequently Asked Questions](./docs/faq.md) and [Documentation](https://docs.meshcore.io).
- Flash the MeshCore firmware on a supported device.
- Connect with a supported client.

For developers:

- Install [PlatformIO](https://docs.platformio.org) in [Visual Studio Code](https://code.visualstudio.com).
- Clone and open the MeshCore repository in Visual Studio Code.
- See the example applications you can modify and run:
  - [Companion Radio](./examples/companion_radio) - For use with an external chat app, over BLE, USB or Wi-Fi.
  - [KISS Modem](./examples/kiss_modem) - Serial KISS protocol bridge for host applications. ([protocol docs](./docs/kiss_modem_protocol.md))
  - [Simple Repeater](./examples/simple_repeater) - Extends network coverage by relaying messages.
  - [Simple Room Server](./examples/simple_room_server) - A simple BBS server for shared Posts.
  - [Simple Secure Chat](./examples/simple_secure_chat) - Secure terminal based text communication between devices.
  - [Simple Sensor](./examples/simple_sensor) - Remote sensor node with telemetry and alerting.

The Simple Secure Chat example can be interacted with through the Serial Monitor in Visual Studio Code, or with a Serial USB Terminal on Android.

## ⚡️ MeshCore Flasher

We have prebuilt firmware ready to flash on supported devices.

- Launch https://meshcore.io/flasher
- Select a supported device
- Flash one of the firmware types:
  - Companion, Repeater or Room Server
- Once flashing is complete, you can connect with one of the MeshCore clients below.

## 📱 MeshCore Clients

**Companion Firmware**

The companion firmware can be connected to via BLE, USB or Wi-Fi depending on the firmware type you flashed.

- Web: https://app.meshcore.nz
- Android: https://play.google.com/store/apps/details?id=com.liamcottle.meshcore.android
- iOS: https://apps.apple.com/us/app/meshcore/id6742354151?platform=iphone
- NodeJS: https://github.com/liamcottle/meshcore.js
- Python: https://github.com/fdlamotte/meshcore-cli

**Repeater and Room Server Firmware**

The repeater and room server firmware can be set up via USB in the web config tool.

- https://config.meshcore.io

They can also be managed via LoRa in the mobile app by using the Remote Management feature.

## 🛠 Hardware Compatibility

MeshCore is designed for devices listed in the [MeshCore Flasher](https://meshcore.io/flasher)

## 📜 License

MeshCore is open-source software released under the MIT License. You are free to use, modify, and distribute it for personal and commercial projects.

## Contributing

Please submit PR's using 'dev' as the base branch!
For minor changes just submit your PR and we'll try to review it, but for anything more 'impactful' please open an Issue first and start a discussion. It is better to sound out what it is you want to achieve first, and try to come to a consensus on what the best approach is, especially when it impacts the structure or architecture of this codebase.

Here are some general principles you should try to adhere to:
* Keep it simple. Please, don't think like a high-level lang programmer. Think embedded, and keep code concise, without any unnecessary layers.
* No dynamic memory allocation, except during setup/begin functions.
* Use the same brace and indenting style that's in the core source modules. (A .clang-format is probably going to be added soon, but please do NOT retroactively re-format existing code. This just creates unnecessary diffs that make finding problems harder)

Help us prioritize! Please react with thumbs-up to issues/PRs you care about most. We look at reaction counts when planning work.

### Running unit tests

To run unit tests, run the following command:

```bash
pio test --environment native --verbose
```

## Road-Map / To-Do

There are a number of fairly major features in the pipeline, with no particular time-frames attached yet. In very rough chronological order:
- [X] Companion radio: UI redesign
- [X] Repeater + Room Server: add ACL's (like Sensor Node has)
- [X] Standardise Bridge mode for repeaters
- [ ] Repeater/Bridge: Standardise the Transport Codes for zoning/filtering
- [X] Core + Repeater: enhanced zero-hop neighbour discovery
- [ ] Core: round-trip manual path support
- [ ] Companion + Apps: support for multiple sub-meshes (and 'off-grid' client repeat mode)
- [ ] Core + Apps: support for LZW message compression
- [ ] Core: dynamic CR (Coding Rate) for weak vs strong hops
- [ ] Core: new framework for hosting multiple virtual nodes on one physical device
- [ ] V2 protocol spec: discussion and consensus around V2 packet protocol, including path hashes, new encryption specs, etc

## 📞 Get Support

- Report bugs and request features on the [GitHub Issues](https://github.com/meshcore-dev/meshcore/issues) page.
- Find additional guides and components on [my site](https://buymeacoffee.com/ripplebiz).
- Join [MeshCore Discord](https://meshcore.gg) to chat with the developers and get help from the community.
