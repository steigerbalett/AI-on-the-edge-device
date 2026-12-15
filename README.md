<h1 align="center">AI on the Edge Device: Digitizing Your non-digital meters with an ESP32-CAM</h1>
<br>
<br>
## Table of Contents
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
- [Our Contributors ❤️](#our-contributors-%EF%B8%8F)

<p align="center">
    <a href="#top">
        <img src="https://img.shields.io/badge/Back%20to%20Top-000000?style=for-the-badge&logo=github&logoColor=white" alt="Back to Top">
    </a>
</p>




[![made-with-c++](https://img.shields.io/badge/Made%20with-C++-1f425f.svg)](code)
[![Doc](https://img.shields.io/badge/Doc-MkDocs-526CFE.svg)](https://jomjol.github.io/AI-on-the-edge-device-docs/)
[![GitHub release](https://img.shields.io/github/v/release/steigerbalett/AI-on-the-edge-device?include_prereleases)](https://github.com/steigerbalett/AI-on-the-edge-device/releases)
[![Upstream](https://img.shields.io/badge/Fork%20of-jomjol%2FAI--on--the--edge--device-lightgrey.svg)](https://github.com/jomjol/AI-on-the-edge-device)

<p align="center" id="top">
  <img src="images/icon/watermeter.svg" width="150px">
</p>

Artificial intelligence is everywhere, from speech to image recognition. While most AI systems rely on powerful processors or cloud computing, **edge computing** brings AI closer to the end user by utilizing the capabilities of modern processors.  
This project demonstrates edge computing using the **ESP32**, a low-cost, AI-capable device, to digitize your analog meters—whether water, gas, or electricity. With affordable hardware and simple instructions, you can turn any standard meter into a smart device.

Let's explore how to make **AI on the Edge** a reality! 🌟

> [!NOTE]
> This is a fork of [jomjol/AI-on-the-edge-device](https://github.com/jomjol/AI-on-the-edge-device) (ESP-IDF 6.1.1, faster rounds, crash dump, optional MQTT raw value and more, see the [Changelog](Changelog.md)). It uses its own partition table with a `coredump` partition, so the first installation has to be flashed over USB. Releases of this fork are on the [Releases page](https://github.com/steigerbalett/AI-on-the-edge-device/releases).

All you need is an [ESP32 board with a supported camera](https://jomjol.github.io/AI-on-the-edge-device-docs/Hardware-Compatibility/) and some practical skills. 🛠️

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

The [Web Installer](https://jomjol.github.io/AI-on-the-edge-device/index.html) of the original project installs the upstream firmware with the old partition table, not this fork. Do not use it to install this firmware.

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
The SD card can be set up automatically after the firmware is installed. See the [documentation](https://jomjol.github.io/AI-on-the-edge-device-docs/Installation/#remote-setup-using-the-built-in-access-point) for details. For this to work, the SD card must be FAT formatted (which is the default on a new SD card).

Alternatively, the SD card can still be set up manually. See the [documentation](https://jomjol.github.io/AI-on-the-edge-device-docs/Installation/#3-sd-card) for details.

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

## Our Contributors ❤️
<!-- Do not manually edit this section! It should get updated using the Github action "Manually update contributors list" -->
<!-- readme: contributors -start -->
<table>
	<tbody>
		<tr>
            <td align="center">
                <a href="https://github.com/jomjol">
                    <img src="https://avatars.githubusercontent.com/u/30766535?v=4" width="100;" alt="jomjol"/>
                    <br />
                    <sub><b>jomjol</b></sub>
                </a>
            </td>
            <td align="center">
                <a href="https://github.com/caco3">
                    <img src="https://avatars.githubusercontent.com/u/1783586?v=4" width="100;" alt="caco3"/>
                    <br />
                    <sub><b>CaCO3</b></sub>
                </a>
            </td>
            <td align="center">
                <a href="https://github.com/haverland">
                    <img src="https://avatars.githubusercontent.com/u/412645?v=4" width="100;" alt="haverland"/>
                    <br />
                    <sub><b>Frank Haverland</b></sub>
                </a>
            </td>
            <td align="center">
                <a href="https://github.com/SybexX">
                    <img src="https://avatars.githubusercontent.com/u/587201?v=4" width="100;" alt="SybexX"/>
                    <br />
                    <sub><b>michael</b></sub>
                </a>
            </td>
            <td align="center">
                <a href="https://github.com/Slider0007">
                    <img src="https://avatars.githubusercontent.com/u/115730895?v=4" width="100;" alt="Slider0007"/>
                    <br />
                    <sub><b>Slider0007</b></sub>
                </a>
            </td>
            <td align="center">
                <a href="https://github.com/nliaudat">
                    <img src="https://avatars.githubusercontent.com/u/6782613?v=4" width="100;" alt="nliaudat"/>
                    <br />
                    <sub><b>Nicolas Liaudat</b></sub>
                </a>
            </td>
		</tr>
		<tr>
            <td align="center">
                <a href="https://github.com/Zwer2k">
                    <img src="https://avatars.githubusercontent.com/u/10438794?v=4" width="100;" alt="Zwer2k"/>
                    <br />
                    <sub><b>Zwer2k</b></sub>
                </a>
            </td>
            <td align="center">
                <a href="https://github.com/phlupp">
                    <img src="https://avatars.githubusercontent.com/u/6304863?v=4" width="100;" alt="phlupp"/>
                    <br />
                    <sub><b>phlupp</b></sub>
                </a>
            </td>
            <td align="center">
                <a href="https://github.com/jasaw">
                    <img src="https://avatars.githubusercontent.com/u/721280?v=4" width="100;" alt="jasaw"/>
                    <br />
                    <sub><b>jasaw</b></sub>
                </a>
            </td>
            <td align="center">
                <a href="https://github.com/dockSquadron">
                    <img src="https://avatars.githubusercontent.com/u/11964767?v=4" width="100;" alt="dockSquadron"/>
                    <br />
                    <sub><b>dockSquadron</b></sub>
                </a>
            </td>
            <td align="center">
                <a href="https://github.com/rdmueller">
                    <img src="https://avatars.githubusercontent.com/u/1856308?v=4" width="100;" alt="rdmueller"/>
                    <br />
                    <sub><b>Ralf D. Müller</b></sub>
                </a>
            </td>
            <td align="center">
                <a href="https://github.com/cristianmitran">
                    <img src="https://avatars.githubusercontent.com/u/36613624?v=4" width="100;" alt="cristianmitran"/>
                    <br />
                    <sub><b>cristianmitran</b></sub>
                </a>
            </td>
		</tr>
		<tr>
            <td align="center">
                <a href="https://github.com/michaeljoos72">
                    <img src="https://avatars.githubusercontent.com/u/20517474?v=4" width="100;" alt="michaeljoos72"/>
                    <br />
                    <sub><b>michaeljoos72</b></sub>
                </a>
            </td>
            <td align="center">
                <a href="https://github.com/henrythasler">
                    <img src="https://avatars.githubusercontent.com/u/6277203?v=4" width="100;" alt="henrythasler"/>
                    <br />
                    <sub><b>Henry Thasler</b></sub>
                </a>
            </td>
            <td align="center">
                <a href="https://github.com/amantyagiprojects">
                    <img src="https://avatars.githubusercontent.com/u/174239452?v=4" width="100;" alt="amantyagiprojects"/>
                    <br />
                    <sub><b>Naman Tyagi</b></sub>
                </a>
            </td>
            <td align="center">
                <a href="https://github.com/pixeldoc2000">
                    <img src="https://avatars.githubusercontent.com/u/376715?v=4" width="100;" alt="pixeldoc2000"/>
                    <br />
                    <sub><b>pixel::doc</b></sub>
                </a>
            </td>
            <td align="center">
                <a href="https://github.com/mad2xlc">
                    <img src="https://avatars.githubusercontent.com/u/37449746?v=4" width="100;" alt="mad2xlc"/>
                    <br />
                    <sub><b>Stefan</b></sub>
                </a>
            </td>
            <td align="center">
                <a href="https://github.com/jochenchrist">
                    <img src="https://avatars.githubusercontent.com/u/2930448?v=4" width="100;" alt="jochenchrist"/>
                    <br />
                    <sub><b>jochenchrist</b></sub>
                </a>
            </td>
		</tr>
		<tr>
            <td align="center">
                <a href="https://github.com/parhedberg">
                    <img src="https://avatars.githubusercontent.com/u/13777521?v=4" width="100;" alt="parhedberg"/>
                    <br />
                    <sub><b>parhedberg</b></sub>
                </a>
            </td>
            <td align="center">
                <a href="https://github.com/fsck-block">
                    <img src="https://avatars.githubusercontent.com/u/58307481?v=4" width="100;" alt="fsck-block"/>
                    <br />
                    <sub><b>fsck-block</b></sub>
                </a>
            </td>
            <td align="center">
                <a href="https://github.com/slovdahl">
                    <img src="https://avatars.githubusercontent.com/u/1417619?v=4" width="100;" alt="slovdahl"/>
                    <br />
                    <sub><b>Sebastian Lövdahl</b></sub>
                </a>
            </td>
            <td align="center">
                <a href="https://github.com/RaHehl">
                    <img src="https://avatars.githubusercontent.com/u/7577984?v=4" width="100;" alt="RaHehl"/>
                    <br />
                    <sub><b>Raphael Hehl</b></sub>
                </a>
            </td>
            <td align="center">
                <a href="https://github.com/LordGuilly">
                    <img src="https://avatars.githubusercontent.com/u/13271835?v=4" width="100;" alt="LordGuilly"/>
                    <br />
                    <sub><b>LordGuilly</b></sub>
                </a>
            </td>
            <td align="center">
                <a href="https://github.com/muggenhor">
                    <img src="https://avatars.githubusercontent.com/u/484066?v=4" width="100;" alt="muggenhor"/>
                    <br />
                    <sub><b>Giel van Schijndel</b></sub>
                </a>
            </td>
		</tr>
		<tr>
            <td align="center">
                <a href="https://github.com/bilalmirza74">
                    <img src="https://avatars.githubusercontent.com/u/84387676?v=4" width="100;" alt="bilalmirza74"/>
                    <br />
                    <sub><b>Bilal Mirza</b></sub>
                </a>
            </td>
            <td align="center">
                <a href="https://github.com/AngryApostrophe">
                    <img src="https://avatars.githubusercontent.com/u/89547888?v=4" width="100;" alt="AngryApostrophe"/>
                    <br />
                    <sub><b>AngryApostrophe</b></sub>
                </a>
            </td>
            <td align="center">
                <a href="https://github.com/ralf1307">
                    <img src="https://avatars.githubusercontent.com/u/46164027?v=4" width="100;" alt="ralf1307"/>
                    <br />
                    <sub><b>Ralf Rachinger</b></sub>
                </a>
            </td>
            <td align="center">
                <a href="https://github.com/Ranjana761">
                    <img src="https://avatars.githubusercontent.com/u/129291313?v=4" width="100;" alt="Ranjana761"/>
                    <br />
                    <sub><b>Ranjana761</b></sub>
                </a>
            </td>
            <td align="center">
                <a href="https://github.com/SURYANSH-RAI">
                    <img src="https://avatars.githubusercontent.com/u/79277130?v=4" width="100;" alt="SURYANSH-RAI"/>
                    <br />
                    <sub><b>SURYANSH RAI</b></sub>
                </a>
            </td>
            <td align="center">
                <a href="https://github.com/SkylightXD">
                    <img src="https://avatars.githubusercontent.com/u/16561545?v=4" width="100;" alt="SkylightXD"/>
                    <br />
                    <sub><b>SkylightXD</b></sub>
                </a>
            </td>
		</tr>
		<tr>
            <td align="center">
                <a href="https://github.com/ottk3">
                    <img src="https://avatars.githubusercontent.com/u/5236802?v=4" width="100;" alt="ottk3"/>
                    <br />
                    <sub><b>Sven Rojek</b></sub>
                </a>
            </td>
            <td align="center">
                <a href="https://github.com/Turbo87">
                    <img src="https://avatars.githubusercontent.com/u/141300?v=4" width="100;" alt="Turbo87"/>
                    <br />
                    <sub><b>Tobias Bieniek</b></sub>
                </a>
            </td>
            <td align="center">
                <a href="https://github.com/tkopczuk">
                    <img src="https://avatars.githubusercontent.com/u/101632?v=4" width="100;" alt="tkopczuk"/>
                    <br />
                    <sub><b>Tomek Kopczuk</b></sub>
                </a>
            </td>
            <td align="center">
                <a href="https://github.com/yonz2">
                    <img src="https://avatars.githubusercontent.com/u/13886257?v=4" width="100;" alt="yonz2"/>
                    <br />
                    <sub><b>Yonz</b></sub>
                </a>
            </td>
            <td align="center">
                <a href="https://github.com/Yveaux">
                    <img src="https://avatars.githubusercontent.com/u/7716005?v=4" width="100;" alt="Yveaux"/>
                    <br />
                    <sub><b>Yveaux</b></sub>
                </a>
            </td>
            <td align="center">
                <a href="https://github.com/flooxo">
                    <img src="https://avatars.githubusercontent.com/u/93255373?v=4" width="100;" alt="flooxo"/>
                    <br />
                    <sub><b>flox_x</b></sub>
                </a>
            </td>
		</tr>
		<tr>
            <td align="center">
                <a href="https://github.com/gneluka">
                    <img src="https://avatars.githubusercontent.com/u/32097881?v=4" width="100;" alt="gneluka"/>
                    <br />
                    <sub><b>gneluka</b></sub>
                </a>
            </td>
            <td align="center">
                <a href="https://github.com/kalwados">
                    <img src="https://avatars.githubusercontent.com/u/11840444?v=4" width="100;" alt="kalwados"/>
                    <br />
                    <sub><b>kalwados</b></sub>
                </a>
            </td>
            <td align="center">
                <a href="https://github.com/kub3let">
                    <img src="https://avatars.githubusercontent.com/u/95883234?v=4" width="100;" alt="kub3let"/>
                    <br />
                    <sub><b>kub3let</b></sub>
                </a>
            </td>
            <td align="center">
                <a href="https://github.com/pfeifferch">
                    <img src="https://avatars.githubusercontent.com/u/73090220?v=4" width="100;" alt="pfeifferch"/>
                    <br />
                    <sub><b>pfeifferch</b></sub>
                </a>
            </td>
            <td align="center">
                <a href="https://github.com/rstephan">
                    <img src="https://avatars.githubusercontent.com/u/8532364?v=4" width="100;" alt="rstephan"/>
                    <br />
                    <sub><b>rstephan</b></sub>
                </a>
            </td>
            <td align="center">
                <a href="https://github.com/smartboart">
                    <img src="https://avatars.githubusercontent.com/u/38385805?v=4" width="100;" alt="smartboart"/>
                    <br />
                    <sub><b>smartboart</b></sub>
                </a>
            </td>
		</tr>
		<tr>
            <td align="center">
                <a href="https://github.com/wetneb">
                    <img src="https://avatars.githubusercontent.com/u/309908?v=4" width="100;" alt="wetneb"/>
                    <br />
                    <sub><b>Antonin Delpeuch</b></sub>
                </a>
            </td>
            <td align="center">
                <a href="https://github.com/adarazs">
                    <img src="https://avatars.githubusercontent.com/u/6269603?v=4" width="100;" alt="adarazs"/>
                    <br />
                    <sub><b>Attila Darazs</b></sub>
                </a>
            </td>
            <td align="center">
                <a href="https://github.com/austindrenski">
                    <img src="https://avatars.githubusercontent.com/u/21338699?v=4" width="100;" alt="austindrenski"/>
                    <br />
                    <sub><b>Austin Drenski</b></sub>
                </a>
            </td>
            <td align="center">
                <a href="https://github.com/PLCHome">
                    <img src="https://avatars.githubusercontent.com/u/29116097?v=4" width="100;" alt="PLCHome"/>
                    <br />
                    <sub><b>PLCHome</b></sub>
                </a>
            </td>
            <td align="center">
                <a href="https://github.com/CFenner">
                    <img src="https://avatars.githubusercontent.com/u/9592452?v=4" width="100;" alt="CFenner"/>
                    <br />
                    <sub><b>Christopher Fenner</b></sub>
                </a>
            </td>
            <td align="center">
                <a href="https://github.com/dkneisz">
                    <img src="https://avatars.githubusercontent.com/u/43378003?v=4" width="100;" alt="dkneisz"/>
                    <br />
                    <sub><b>Dave</b></sub>
                </a>
            </td>
		</tr>
		<tr>
            <td align="center">
                <a href="https://github.com/FarukhS52">
                    <img src="https://avatars.githubusercontent.com/u/129654632?v=4" width="100;" alt="FarukhS52"/>
                    <br />
                    <sub><b>Farookh Zaheer Siddiqui</b></sub>
                </a>
            </td>
            <td align="center">
                <a href="https://github.com/hex7c0">
                    <img src="https://avatars.githubusercontent.com/u/4419146?v=4" width="100;" alt="hex7c0"/>
                    <br />
                    <sub><b>Francesco Carnielli</b></sub>
                </a>
            </td>
            <td align="center">
                <a href="https://github.com/040medien">
                    <img src="https://avatars.githubusercontent.com/u/115072?v=4" width="100;" alt="040medien"/>
                    <br />
                    <sub><b>Frederik Kemner</b></sub>
                </a>
            </td>
            <td align="center">
                <a href="https://github.com/eltociear">
                    <img src="https://avatars.githubusercontent.com/u/22633385?v=4" width="100;" alt="eltociear"/>
                    <br />
                    <sub><b>Ikko Eltociear Ashimine</b></sub>
                </a>
            </td>
            <td align="center">
                <a href="https://github.com/queeek">
                    <img src="https://avatars.githubusercontent.com/u/9533371?v=4" width="100;" alt="queeek"/>
                    <br />
                    <sub><b>Ina</b></sub>
                </a>
            </td>
            <td align="center">
                <a href="https://github.com/joergrosenkranz">
                    <img src="https://avatars.githubusercontent.com/u/310438?v=4" width="100;" alt="joergrosenkranz"/>
                    <br />
                    <sub><b>Joerg Rosenkranz</b></sub>
                </a>
            </td>
		</tr>
		<tr>
            <td align="center">
                <a href="https://github.com/Innovatorcloudy">
                    <img src="https://avatars.githubusercontent.com/u/183274513?v=4" width="100;" alt="Innovatorcloudy"/>
                    <br />
                    <sub><b>KrishCode</b></sub>
                </a>
            </td>
            <td align="center">
                <a href="https://github.com/myxor">
                    <img src="https://avatars.githubusercontent.com/u/1397377?v=4" width="100;" alt="myxor"/>
                    <br />
                    <sub><b>Marco H</b></sub>
                </a>
            </td>
            <td align="center">
                <a href="https://github.com/rainman110">
                    <img src="https://avatars.githubusercontent.com/u/3213107?v=4" width="100;" alt="rainman110"/>
                    <br />
                    <sub><b>Martin Siggel</b></sub>
                </a>
            </td>
            <td align="center">
                <a href="https://github.com/mkelley88">
                    <img src="https://avatars.githubusercontent.com/u/5567324?v=4" width="100;" alt="mkelley88"/>
                    <br />
                    <sub><b>Matthew T. Kelley</b></sub>
                </a>
            </td>
            <td align="center">
                <a href="https://github.com/toolsfactory">
                    <img src="https://avatars.githubusercontent.com/u/7744975?v=4" width="100;" alt="toolsfactory"/>
                    <br />
                    <sub><b>Michael Geissler</b></sub>
                </a>
            </td>
            <td align="center">
                <a href="https://github.com/ppisljar">
                    <img src="https://avatars.githubusercontent.com/u/13629809?v=4" width="100;" alt="ppisljar"/>
                    <br />
                    <sub><b>Peter Pisljar</b></sub>
                </a>
            </td>
		</tr>
	<tbody>
</table>
<!-- readme: contributors -end -->

---

<div align="center">
    <a href="#top">
        <img src="https://img.shields.io/badge/Back%20to%20Top-000000?style=for-the-badge&logo=github&logoColor=white" alt="Back to Top">
    </a>
</div>
