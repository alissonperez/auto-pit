# auto-pit

Firmware for the well pump automation project. The ESP32 controls the pump contactor, runs the shut-off timer, shows status, and reads current. The project is built with **ESP-IDF** (plain C, no Arduino).

The current state is a **hello world**: it blinks the board's on-board LED and logs over USB.

## Hardware

| Item | Value |
|------|-------|
| Board | **ESP32-C3 SuperMini (Tenstar Robot)** |
| SoC | ESP32-C3, single-core RISC-V, silicon revision v0.4 |
| Flash | 2 MB (external) |
| USB | USB-C wired to the chip's **built-in USB Serial/JTAG** (no CH340/CP2102 bridge) |
| On-board LED | Blue, **GPIO8**, **active LOW** (`0` = on) |
| Boot button | GPIO9 (`BOOT`) |

> **Pin conflict:** in the project design, GPIO8/GPIO9 are the I2C bus (SDA/SCL) shared by the LCD and the ADS1115. GPIO8 also drives the on-board LED, so the LED will flicker with I2C traffic once the bus is in use. Treat the blink as a bring-up test only. GPIO8 and GPIO9 are also strapping pins, so keep their pull-ups in place and don't hold them LOW at reset.

## Project layout

```
.
├── CMakeLists.txt        # top-level ESP-IDF project
├── sdkconfig.defaults    # board defaults (target, 2 MB flash, USB console)
├── main/
│   ├── CMakeLists.txt    # component registration
│   └── main.c            # app_main(): LED blink + log
└── eim_config.toml       # ESP-IDF Installation Manager (EIM) config used to install the toolchain
```

`sdkconfig` is generated and git-ignored. The settings that matter are in `sdkconfig.defaults`:

- `CONFIG_IDF_TARGET="esp32c3"`
- `CONFIG_ESPTOOLPY_FLASHSIZE_2MB=y`: matches the board's real flash size
- `CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG=y`: logs and console input go through the USB-C port

## 1. Install ESP-IDF

The toolchain is **ESP-IDF v6.1**, installed with the [ESP-IDF Installation Manager (EIM)](https://docs.espressif.com/projects/idf-im-ui/en/latest/). The config used is `eim_config.toml`. It installs to `~/.espressif` and puts IDF at `~/.espressif/v6.1/esp-idf`.

To reproduce it on a new machine:

```bash
eim install --config eim_config.toml
```

(Or install v6.1 another way: the EIM GUI, or a manual `git clone` plus `install.sh esp32c3`.)

## 2. Activate the environment

Run this in every new shell before using `idf.py`:

```bash
source ~/.espressif/tools/activate_idf_v6.1.sh
```

Check it:

```bash
idf.py --version   # ESP-IDF v6.1
```

## 3. Build

The build reads the Wi-Fi credentials from `dados-acesso-wifi.txt` at the project root. This file is git-ignored, so create it before the first build:

```
ID:<ssid>
PASSWORD:<password>
```

The build generates `build/.../wifi_credentials.h` from it, so the credentials never enter the source tree. If you change the file, the next build reconfigures automatically.

```bash
idf.py set-target esp32c3   # only needed once, or after deleting sdkconfig/build
idf.py build
```

## 4. Connect the board

### Native Linux

The board shows up as `/dev/ttyACM0`. If you get a permission error, add your user to the `dialout` group and log in again:

```bash
sudo usermod -aG dialout $USER
```

### WSL2 (Windows)

WSL can't see USB devices by default, so forward the board with [usbipd-win](https://github.com/dorssel/usbipd-win).

Run all the Windows steps in **PowerShell as Administrator**.

**a) Install usbipd-win (once)**

```powershell
winget install --exact dorssel.usbipd-win
```

Then **close and reopen PowerShell**. Windows that were already open don't pick up the new `PATH` and keep failing with `The term 'usbipd' is not recognized...`. If `winget` isn't available, install the `.msi` from the [releases page](https://github.com/dorssel/usbipd-win/releases).

**b) Find the board's BUSID**

The BUSID identifies the **physical USB port** the board is plugged into (format `X-Y`). It changes if you move the board to another port.

```powershell
usbipd list
```

```
Connected:
BUSID  VID:PID    DEVICE                                                        STATE
1-4    14cd:1212  USB Mass Storage Device                                       Not shared
7-2    046d:c08f  G403 HERO, USB Input Device, ...                              Not shared
7-4    303a:1001  USB Serial Device (COM4), USB JTAG/serial debug unit          Not shared
```

The board is the line with **VID:PID `303a:1001`** (Espressif's USB Serial/JTAG). Here that's `7-4`. If you're unsure which line it is, run `usbipd list` with the board unplugged and then plugged in. The line that appears is the board.

**c) Bind (once per board/port)**

```powershell
usbipd bind --busid 7-4
```

This marks the device as shareable: STATE becomes `Shared`. The binding survives reboots. Run it again only if you plug the board into a different USB port.

**d) Attach to WSL (every session)**

```powershell
usbipd attach --wsl --busid 7-4
```

STATE becomes `Attached`, and Windows loses access to the device while it's attached (COM4 disappears).

Flashing resets the chip, and USB reconnects. If `/dev/ttyACM0` disappears after flashing, use auto-attach instead and keep that PowerShell window open:

```powershell
usbipd attach --wsl --busid 7-4 --auto-attach
```

**e) Check in WSL**

```bash
lsusb | grep 303a                 # 303a:1001 Espressif USB JTAG/serial debug unit
ls /dev/ttyACM*                   # /dev/ttyACM0
```

If you get a permission error on the port, run `sudo usermod -aG dialout $USER`, then `wsl --shutdown` from Windows and reopen WSL.

**f) Give the board back to Windows (optional)**

```powershell
usbipd detach --busid 7-4         # back to Windows, binding kept
usbipd unbind --busid 7-4         # remove the binding entirely
```

## 5. Flash and monitor

```bash
idf.py -p /dev/ttyACM0 flash monitor
```

Expected output (exit the monitor with `Ctrl+]`):

```
I (xxx) auto-pit: Hello world from ESP32-C3 SuperMini!
I (xxx) auto-pit: LED ON
I (xxx) auto-pit: LED OFF
...
```

The blue LED should blink at 1 Hz (500 ms on, 500 ms off).

### Flashing problems

If flashing fails with "No serial data received" or the port keeps disappearing, put the chip into download mode by hand:

1. Hold **BOOT**.
2. Press and release **RESET**.
3. Release **BOOT**.
4. Run `idf.py -p /dev/ttyACM0 flash` again, then press **RESET** to start the app.

## MQTT development broker

The firmware publishes to an MQTT broker (default `mqtt://192.168.15.77:1883`; change it in `idf.py menuconfig` → auto-pit):

- `auto-pit/status`: `online` / `offline`, retained (offline is the last will)
- `auto-pit/irms`: one JSON reading per second, e.g. `{"irms":1.417,"irms_raw":1.417,"offset_mv":-304.8,"samples":316,"uptime_ms":173595}`. `irms` has the no-load noise floor (`CONFIG_AUTO_PIT_IRMS_NOISE_FLOOR_MA`) removed; `irms_raw` is the unfiltered value, used to calibrate that floor

A development broker (Mosquitto, plain MQTT, no auth, LAN only) runs in docker:

```bash
cd tools/mqtt && docker compose up -d
docker exec auto-pit-mqtt mosquitto_sub -t 'auto-pit/#' -v   # watch messages
```

On WSL2 in NAT mode the LAN can't reach the broker directly. Forward the port on Windows once, in an admin PowerShell (replace the IP with the PC's LAN IP):

```powershell
netsh interface portproxy add v4tov4 listenaddress=192.168.15.77 listenport=1883 connectaddress=127.0.0.1 connectport=1883
New-NetFirewallRule -DisplayName "auto-pit MQTT" -Direction Inbound -Protocol TCP -LocalPort 1883 -RemoteAddress LocalSubnet,192.168.68.0/24 -Action Allow
```

## Useful commands

| Command | What it does |
|---------|--------------|
| `idf.py menuconfig` | Edit the configuration interactively |
| `idf.py size` | Show the firmware memory usage |
| `idf.py erase-flash` | Wipe the whole flash |
| `idf.py fullclean` | Remove the build directory |
| `idf.py monitor` | Serial monitor only |

To apply changes from `sdkconfig.defaults`, delete `sdkconfig` and rebuild. The defaults are only read when `sdkconfig` doesn't exist.

## Roadmap

v1, the minimum scope:

- [x] Toolchain and board bring-up (LED blink)
- [ ] Pump control: `start_pump()` / `stop_pump()` / timer check, with an open-drain output to the opto-isolated relay that drives the 2-pole contactor
- [ ] Physical button (GPIO4, internal pull-up)
- [ ] Red/green status LEDs
- [ ] 16x2 LCD over I2C (SDA=GPIO8, SCL=GPIO9)
- [ ] Current sensing: SCT-013 into an ADS1115 on the same I2C bus, to detect a dry-running or stalled pump

Later (v2+): flow sensor (YF-S201) and LoRa telemetry to the remote node.
