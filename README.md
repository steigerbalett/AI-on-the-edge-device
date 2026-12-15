<h1 align="center">AI on the Edge Device: Digitizing Your non-digital meters with an ESP32-CAM</h1>
<br>
<br>

<p align="center">
  <img src="images/icon/watermeter.svg" width="150px">
</p>

<p align="center">

[![made-with-c++](https://img.shields.io/badge/Made%20with-C++-1f425f.svg)](code)
[![Doc](https://img.shields.io/badge/Doc-MkDocs-526CFE.svg)](https://jomjol.github.io/AI-on-the-edge-device-docs/)
[![GitHub release](https://img.shields.io/github/v/release/steigerbalett/AI-on-the-edge-device?include_prereleases)](https://github.com/steigerbalett/AI-on-the-edge-device/releases)
[![Upstream](https://img.shields.io/badge/Fork%20of-jomjol%2FAI--on--the--edge--device-lightgrey.svg)](https://github.com/jomjol/AI-on-the-edge-device)

</p>

## Table of Contents

- [Why this fork? 🔀](#why-this-fork-)
- [Key Features 🚀](#key-features-)
- [Workflow 🔧](#workflow-)
- [Impressions 📷](#impressions-)
  - [AI-on-the-edge-device on a Water Meter 💧](#ai-on-the-edge-device-on-a-water-meter-)
  - [Web Interface (Water Meter) 💻](#web-interface-water-meter-)
  - [AI-on-the-edge-device on an Electrical Power Meter ⚡](#ai-on-the-edge-device-on-an-electrical-power-meter-)
- [Setup 🛠️](#setup-%EF%B8%8F)
- [Download 🔽](#download-)
- [Flashing the ESP32 💾](#flashing-the-esp32-)
- [Flashing the SD Card 💾](#flashing-the-sd-card-)
- [Casing 🛠️](#casing-%EF%B8%8F)
- [Support 💬](#support-)
- [Changes and History 📜](#changes-and-history-)
- [Build It Yourself 🔨](#build-it-yourself-)
- [Additional Ideas 💡](#additional-ideas-)
- [Contributors ❤️](#contributors-%EF%B8%8F)

Artificial intelligence is everywhere, from speech to image recognition. While most AI systems rely on powerful processors or cloud computing, **edge computing** brings AI closer to the end user by utilizing the capabilities of modern processors.  
This project demonstrates edge computing using the **ESP32**, a low-cost, AI-capable device, to digitize your analog meters—whether water, gas, or electricity. With affordable hardware and simple instructions, you can turn any standard meter into a smart device.

Let's explore how to make **AI on the Edge** a reality! 🌟

> [!NOTE]
> This is a fork of [jomjol/AI-on-the-edge-device](https://github.com/jomjol/AI-on-the-edge-device) (ESP-IDF 6.1.1, faster rounds, crash dump, optional MQTT raw value and more, see the [Changelog](Changelog.md)). It uses its own partition table with a `coredump` partition, so the first installation has to be flashed over USB. Releases of this fork are on the [Releases page](https://github.com/steigerbalett/AI-on-the-edge-device/releases).

All you need is an [ESP32 board with a supported camera](https://jomjol.github.io/AI-on-the-edge-device-docs/Hardware-Compatibility/) and some practical skills. 🛠️

---

<br>

## Why this fork? 🔀
The original firmware works well for reading a meter a few times per hour. This fork was made to read a water meter much more often and more reliably, so that the consumption can be followed closely (e.g. to see single taps, the toilet flush or a small leak) instead of only a few points per hour.

### 🛡️ Stability
- **Watchdog**: a flow step that hangs or fails several times in a row is detected and the device recovers on its own. Every planned reboot is logged with its cause and shown after the restart ("State before last reset").
- **Crash dump**: after a crash the log shows task, program counter and backtrace, the full dump can be downloaded via `/coredump` (own partition table with a `coredump` partition).
- **Safe updates and settings**: an OTA update checks the file before touching anything and keeps the old web UI if the new one cannot be unpacked, `wlan.ini` is written atomically, most settings are applied without a reboot.
- **Network**: WiFi modem sleep off by default, MQTT errors name their cause, Home Assistant discovery is sent again after every reconnect, a failed MQTT round is no longer reported as success.
- **Current base**: ESP-IDF 6.1.1 with up-to-date components and libraries.

### ⚡ Speed
- **Skip unchanged ROIs**: digits and pointers whose image did not change keep their last result, the neural network only runs for the ROIs that changed.
- **Models stay in PSRAM**, only a size/date check per round instead of reading them from the SD card every time.
- **Faster image processing**: initial rotation, marker search and alignment in one pass, image processing and the TFLite wrapper built with `-O2`, the flow runs on its own CPU core.
- **Faster default model** `dig-class100-0182` (about 3x faster than `dig-cont_0900`), 240 MHz CPU clock.
- **Fast mode** (`[AutoTimer] FastMode`): short wait before the picture, alignment only transforms the ROIs, preview images only on request.

### 🎯 More data points, more precise consumption
| | Original | This fork |
|---|---|---|
| Default interval | 5 min (12 readings per hour) | 0.5 min (120 readings per hour) |
| Shortest interval in the web UI | 1 min | 0.1 min = 6 s, or `Continuous`: next round right after the previous one |

- More readings per hour give a finer consumption curve and a flow rate that reacts within seconds instead of minutes, short consumers and small leaks become visible.
- **Better readings at digit transitions**: `DigitToDigitTransitionStart` per number, unreadable digits (`N`) are calculated from their neighbours, the previous value and the trend, covered analog pointers can be calculated from the other pointers.
- **Plausibility check per minute** (`MaxRateType = RateChange`): before, the allowed change grew after rejected rounds until every reading was rejected.
- **Optional raw value** (`[MQTT] PublishRawValue`, off by default): only checked values reach Home Assistant.

See the [Changelog](Changelog.md) for the full list.

---

<br>

## Key Features 🚀
- 🔗 **Tensorflow Lite (TFLite) integration** – including an easy-to-use wrapper.
- 📸 **Inline image processing** (feature detection, alignment, ROI extraction).
- 💡 **Small** and **affordable** device (3 x 4.5 x 2 cm³, less than 10 EUR).
- 📷 Integrated camera and illumination.
- 🌐 Web interface for administration and control.
- 🔄 OTA interface for updating directly via the web interface.
- 🏠 Full integration with Home Assistant.
- 📊 Support for **Influx DB 1** and **2**.
- 📡 **MQTT protocol** support.
- 📥 **REST API** available for data access.

<br>

## Workflow 🔧
The device captures a photo of your meter at set intervals. It then extracts the Regions of Interest (ROIs) from the image and runs them through artificial intelligence. As a result, you get the digitized value of your meter.

There are several options for what to do with that value:
- 📤 Send it to a **MQTT broker**.
- 📝 Write it to an **InfluxDb**.
- 🔗 Provide access via a **REST API**.

<p align="center">
  <img src="images/idea.jpg" width="600"> 
</p>

---

<br>

## Impressions 📷

+ ### AI-on-the-edge-device on a Water Meter 💧
  <p align="center">
    <img src="images/watermeter_all.jpg" width="200"><img 
  src="images/main.jpg" width="200"><img 
  src="images/size.png" width="200"> 
  </p>

+ ### Web Interface (Water Meter) 💻
  <p align="center">
    <img src="images/watermeter.jpg" width="600"> 
  </p>

+ ### AI-on-the-edge-device on an Electrical Power Meter ⚡
  <p align="center">
    <img src="images/powermeter.jpg" width="600"> 
  </p>

---

<br>

## Setup 🛠️
There is growing [documentation](https://jomjol.github.io/AI-on-the-edge-device-docs/) which provides you with a lot of information. Head there to get started, set it up, and configure it.

There are also articles in the German Heise magazine "make:" about the setup and technical background (behind a paywall): [DIY - Setup](https://www.heise.de/select/make/2021/2/2103513300897420296) 📰

A lot of people have created useful YouTube videos that might help you get started:
- 🎥 [youtube.com/watch?v=HKBofb1cnNc](https://www.youtube.com/watch?v=HKBofb1cnNc)
- 🎥 [youtube.com/watch?v=yyf0ORNLCk4](https://www.youtube.com/watch?v=yyf0ORNLCk4)
- 🎥 [youtube.com/watch?v=XxmTubGek6M](https://www.youtube.com/watch?v=XxmTubGek6M)
- 🎥 [youtube.com/watch?v=mDIJEyElkAU](https://www.youtube.com/watch?v=mDIJEyElkAU)
- 🎥 [youtube.com/watch?v=SssiPkyKVVs](https://www.youtube.com/watch?v=SssiPkyKVVs)
- 🎥 [youtube.com/watch?v=MAHE_QyHZFQ](https://www.youtube.com/watch?v=MAHE_QyHZFQ)
- 🎥 [youtube.com/watch?v=Uap_6bwtILQ](https://www.youtube.com/watch?v=Uap_6bwtILQ)

For further background information, head to:
- [Neural Networks](https://www.heise.de/select/make/2021/6/2126410443385102621)
- [Training Neural Networks](https://www.heise.de/select/make/2022/1/2134114065999161585)
- [Programming on the ESP32](https://www.heise.de/select/make/2022/2/2204010051597422030)

---

<br>

## Download 🔽
The latest available version can be found on the [Releases page](https://github.com/steigerbalett/AI-on-the-edge-device/releases). Every release contains:

| File | Use |
|---|---|
| `AI-on-the-edge-device__usb-flash-0x0__<version>.bin` | first installation over USB, written to address `0x0` |
| `AI-on-the-edge-device__update__<version>.zip` | update via *System → OTA Update* (firmware, Web UI, models) |
| `AI-on-the-edge-device__sd-karte-komplett__<version>.zip` | content of a new SD card |
| `AI-on-the-edge-device__firmware/bootloader/partitions__<version>.bin` | single images (`0x10000`, `0x1000`, `0x8000`) |
| `AI-on-the-edge-device__firmware-elf__<version>.elf` | debug symbols for the `/coredump` backtrace |

---

<br>

## Flashing the ESP32 💾
Initially, you will have to flash the ESP32 via a USB connection. Later updates are possible directly over the air (OTA using Wi-Fi).

There are two ways to flash your ESP32:
- [Online in the browser](#flashing-online-in-the-browser-recommended) with Espressif's ESP Tool, nothing to install (recommended)
- [With esptool on the command line](#flashing-with-esptool-command-line)

The [Web Installer of this fork](https://steigerbalett.github.io/AI-on-the-edge-device/) installs the newest firmware of `main` with one click (choose *Erase device* when the original firmware was installed before). The [Web Installer](https://jomjol.github.io/AI-on-the-edge-device/index.html) of the original project installs the upstream firmware with the old partition table, not this fork.

### Flashing online in the browser (recommended)
[ESP Tool](https://espressif.github.io/esptool-js/) is Espressif's browser version of esptool. It talks to the ESP32 directly over USB (Web Serial), so nothing has to be installed and no file is uploaded anywhere.

**What you need**
- **Google Chrome, Microsoft Edge or Opera** on Windows, Linux or macOS. Firefox and Safari do not support Web Serial. Smartphones and tablets do not work.
- The ESP32-CAM with an **ESP32-CAM-MB USB board** or a **USB-serial adapter** (3.3 V logic, 5 V supply for the board).
- A USB **data** cable (charging-only cables do not show up as a serial port).
- Windows: the driver of the USB chip, if the board does not show up as a COM port: [CH340](https://www.wch-ic.com/downloads/CH341SER_EXE.html) (ESP32-CAM-MB) or [CP210x](https://www.silabs.com/developers/usb-to-uart-bridge-vcp-drivers).
- The file `AI-on-the-edge-device__usb-flash-0x0__<version>.bin` from the [Releases page](https://github.com/steigerbalett/AI-on-the-edge-device/releases). It contains bootloader, partition table and firmware in one image.

**Step by step**
1. **Download** `AI-on-the-edge-device__usb-flash-0x0__<version>.bin` (and `AI-on-the-edge-device__sd-karte-komplett__<version>.zip` for the SD card) from the [Releases page](https://github.com/steigerbalett/AI-on-the-edge-device/releases). Do not unpack the `.bin`.
2. **Remove the SD card** from the ESP32-CAM while flashing (some boards do not enter download mode with a card inserted).
3. **Connect the board** to the PC and put it into **download mode**:
   - ESP32-CAM-MB: hold the **IO0** button, press and release **RST**, release **IO0**. Many MB boards do this automatically, then nothing has to be pressed.
   - USB-serial adapter: connect **GPIO0 to GND**, then power up or press RST.
4. Open **[espressif.github.io/esptool-js](https://espressif.github.io/esptool-js/)** in Chrome or Edge.
5. In the **Program** area, leave **Baudrate** at `921600` and click **Connect**.
6. The browser shows a list of serial ports. Choose the board (e.g. `USB-SERIAL CH340 (COM5)` or `CP2102 USB to UART`) and click **Connect**. The log below shows `Chip is ESP32-D0WD…` and the flash size when the connection works.
7. **First installation, or coming from the original firmware:** click **Erase Flash** and wait for `Flash erased`. This removes the old partition table and the OTA selection. Without it, the bootloader may keep starting an old firmware. Your settings are on the SD card and are not affected.
8. In the file table, set **Flash Address** to **`0x0`** (the default is `0x1000`, which is wrong for the merged image). Click **Choose File** and select `AI-on-the-edge-device__usb-flash-0x0__<version>.bin`. If more rows are shown, delete them so that only this one remains.
9. Click **Program**. Writing takes about one minute. It is finished when the log shows `Hash of data verified.` and `Leaving...`.
10. Click **Disconnect**, remove the GPIO0–GND bridge if you used one and press **RST** (or unplug and replug the board).
11. Check the start (optional): in the **Console** area of the same page click **Connect**, choose the port again, set `115200` baud and press **RST** on the board. The boot log of the firmware appears.

Then prepare the SD card, see [Flashing the SD Card](#flashing-the-sd-card-), insert it and power the board.

**If it does not work**
- *No port in the list:* driver missing (Windows), charging-only cable, or the port is used by another program (close Arduino IDE, PlatformIO, serial monitors). Linux: your user needs to be in the `dialout` group.
- *`Failed to connect` / `Timed out waiting for packet header`:* the board is not in download mode (step 3). Repeat step 3 and click **Connect** again.
- *`Invalid head of packet (0x80)` or errors in the middle of writing:* reload the page and use Baudrate `115200` in step 5, or a shorter cable / another USB port.
- *Boot loop or brownout after flashing:* the ESP32-CAM needs a stable 5 V supply with at least 500 mA; PC front USB ports and thin cables often are not enough.
- *The old firmware still starts:* step 7 (Erase Flash) was skipped.

Instead of the merged image the three single files can be added as separate rows (**Add File**): `bootloader` at `0x1000`, `partitions` at `0x8000`, `firmware` at `0x10000`.

Later updates do not need USB: *System → OTA Update* with `AI-on-the-edge-device__update__<version>.zip`.

### Flashing with esptool (command line)
[esptool](https://docs.espressif.com/projects/esptool/en/latest/esp32/) is Espressif's official flash tool. It needs Python 3.

**1. Install esptool**

| System | Command |
|---|---|
| Windows (PowerShell) | `py -m pip install --upgrade esptool` |
| Linux / macOS | `python3 -m pip install --upgrade esptool` |

The commands below are written for esptool 5 (`write-flash`, `erase-flash`). On Windows, start every command with `py -m esptool` instead of `esptool`; on Linux/macOS `python3 -m esptool` works if `esptool` is not on the PATH. esptool 4 uses `write_flash` and `erase_flash` with underscores.

**2. Find the serial port**
- Windows: Device Manager → *Ports (COM & LPT)*, e.g. `COM5` (CH340 or CP210x adapter, the ESP32-CAM-MB board shows up as CH340)
- Linux: `/dev/ttyUSB0` (your user needs to be in the `dialout` group)
- macOS: `/dev/cu.usbserial-*` or `/dev/cu.wchusbserial*`

**3. Put the ESP32-CAM into download mode**
- With the ESP32-CAM-MB USB board: hold the **IO0** button, press and release **RST**, then release IO0. Many MB boards do this automatically.
- With a USB-serial adapter: connect **GPIO0 to GND**, then power up or reset. Remove the bridge after flashing and reset again.

**4. Get the files**

Download the files from the [Releases page](https://github.com/steigerbalett/AI-on-the-edge-device/releases):

| File | Address | Content |
|---|---|---|
| `AI-on-the-edge-device__usb-flash-0x0__<version>.bin` | `0x0` | merged image: bootloader, partition table and firmware |
| `AI-on-the-edge-device__bootloader__<version>.bin` | `0x1000` | 2nd stage bootloader |
| `AI-on-the-edge-device__partitions__<version>.bin` | `0x8000` | partition table |
| `AI-on-the-edge-device__firmware__<version>.bin` | `0x10000` | the firmware (first OTA slot) |
| `AI-on-the-edge-device__sd-karte-komplett__<version>.zip` | – | content of the SD card, see [Flashing the SD Card](#flashing-the-sd-card-) |

Either the merged image or the three single files are needed, not both.

**5. Erase the flash (recommended for the first installation and after a partition table change)**

```
esptool --chip esp32 --port COM5 erase-flash
```

Erasing also removes the OTA selection of an older installation. Without it, the bootloader may keep starting an old firmware from the second OTA slot.

**6. Write the firmware**

The merged image is written to address `0x0`:

```
esptool --chip esp32 --port COM5 --baud 460800 write-flash 0x0 AI-on-the-edge-device__usb-flash-0x0__<version>.bin
```

Or the single files (renamed to `bootloader.bin`, `partitions.bin` and `firmware.bin`):

```
esptool --chip esp32 --port COM5 --baud 460800 write-flash --flash-mode dio --flash-freq 40m --flash-size 4MB 0x1000 bootloader.bin 0x8000 partitions.bin 0x10000 firmware.bin
```

Replace `COM5` with your port. After `Hash of data verified.` press **RST** (and remove the GPIO0–GND bridge).

**7. Check the start (optional)**

The boot log can be read with any serial monitor at 115200 baud, e.g. the console of [ESP Tool](https://espressif.github.io/esptool-js/) or `py -m serial.tools.miniterm COM5 115200` (Windows; installed together with esptool).

**Troubleshooting**
- `Failed to connect to ESP32: No serial data received`: the board is not in download mode (step 3), or the port is wrong or used by another program (close serial monitors).
- Errors in the middle of writing: use a lower speed, `--baud 115200`, a shorter USB cable or a different USB port.
- Brownout or boot loops after flashing: the ESP32-CAM needs a stable 5 V supply with at least 500 mA, PC USB ports and thin cables often are not enough.

---

<br>

## Flashing the SD Card 💾
The SD card holds the Web UI, the models and the configuration, the device does not work without it. It is prepared on a PC:

1. Use a microSD card with up to 32 GB and format it with **FAT32** (Windows: *Format* → *FAT32*; for cards larger than 32 GB use a tool like *guiformat* or the *SD Card Formatter*, exFAT is not supported).
2. Download `AI-on-the-edge-device__sd-karte-komplett__<version>.zip` from the [Releases page](https://github.com/steigerbalett/AI-on-the-edge-device/releases) and unpack it **directly into the root folder** of the card. The card must then contain the folders `config`, `html`, `log`, ... and the file `wlan.ini` at the top level, not inside another folder.
3. Enter your WLAN in `wlan.ini` (`ssid = "..."`, `password = "..."`, optional `hostname = "..."`) and save it.
4. Insert the card into the ESP32-CAM and power it. The device connects to the WLAN, its IP address can be found in your router. Open it in the browser and run the initial setup (reference image, alignment marks, ROIs), see the [documentation](https://jomjol.github.io/AI-on-the-edge-device-docs/initial-setup/).

**WLAN setup without editing `wlan.ini`:** if `wlan.ini` is missing or `ssid` is empty, the device opens the access point **`AI-on-the-Edge`** (no password). Connect your phone or laptop to it, the setup page opens by itself (otherwise open `http://192.168.4.1`). Enter SSID, password and optionally a hostname, the device writes `wlan.ini` and restarts. The access point only sets up the WLAN, the rest of the SD card content has to be copied as described above.

Later updates of the Web UI and the models are part of the update zip (*System → OTA Update*), the SD card does not have to be removed again.

---

<br>

## Casing 🛠️
Various 3D-printable housings can be found here:
- 💧 [Water Meter](https://www.thingiverse.com/thing:4573481)
- ⚡ [Power Meter](https://www.thingiverse.com/thing:5028229)
- 🔥 [Gas Meter](https://www.thingiverse.com/thing:5224101)
- 📷 [ESP32-cam housing only](https://www.thingiverse.com/thing:4571627)
- 📡 [Top cover and Antenna Holder](https://www.printables.com/model/452139-cover-for-esp32-cam-water-meter)

---

<br>

## Support 💬
Problems and feature requests that concern only this fork (see the [Changelog](Changelog.md)) go to the [issues of this fork](https://github.com/steigerbalett/AI-on-the-edge-device/issues). For general questions about setup and configuration, search the [discussions](https://github.com/jomjol/AI-on-the-edge-device/discussions) of the original project.

---

<br>

## Changes and History 📜
See the [Changelog](Changelog.md) for detailed information.

---

<br>

## Build It Yourself 🔨
See the [Build Instructions](code/README.md) for step-by-step guidance.

---

<br>

## Additional Ideas 💡
There are some ideas and feature requests which are not currently being pursued—mainly due to capacity constraints on the part of the developers. These features are collected in the [issues](https://github.com/jomjol/AI-on-the-edge-device/issues) of the original project and in [FeatureRequest.md](FeatureRequest.md).

---

<br>

## Contributors ❤️
This fork is based on the work of everyone who contributed to [jomjol/AI-on-the-edge-device](https://github.com/jomjol/AI-on-the-edge-device). See [CONTRIBUTORS.md](CONTRIBUTORS.md) for the full list.

---

<div align="center">
    <a href="#top">
        <img src="https://img.shields.io/badge/Back%20to%20Top-000000?style=for-the-badge&logo=github&logoColor=white" alt="Back to Top">
    </a>
</div>
