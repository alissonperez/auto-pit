# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project

This is the firmware for the well pump automation project (the "bomba de poço" at the family's rural property). It is written in plain C on **ESP-IDF v6.1**, without Arduino, and targets the **ESP32-C3 SuperMini (Tenstar Robot)**.

Right now the firmware is a bring-up hello world that blinks the on-board LED. The v1 goal is: a button or command starts the pump, a timer stops it, status shows on LEDs and an LCD, and current sensing detects a dry-running or stalled pump.

### Source of truth: Obsidian notes

The hardware design, decisions and wiring live in the user's Obsidian vault (Portuguese), accessed through the Obsidian MCP tools. Read these notes before making design or pin decisions:

- `Notas/Projetos/Automacao Bomba de Agua/Automacao Bomba de Agua com ESP32 - Redesign Simples e Escalavel.md`: the main project note, covering scope, hardware decisions (2-pole contactor, opto-isolated relay), components, and the earlier Arduino sketches that show the intended pins.
- `Notas/Projetos/Automacao Bomba de Agua/Firmware ESP32 - Bomba de Poco.md`: the note about this repository, covering the dev environment, flashing workflow and firmware roadmap. **Keep it updated** when the firmware gains features, roadmap items are completed, or the workflow changes.
- `Atomos/IT/IoT/Placas/ESP32 C3 Supermini (Tenstar Robot).md`: the board specs.
- `Atomos/IT/IoT/Ferramentas/usbipd-win - USB no WSL2.md`: USB passthrough to WSL. This note has `publish: true` and appears on a public site, so keep it free of anything personal.
- `Notas/Projetos/Automacao Bomba de Agua/Automacao e Monitoramento LoRa - Bomba de Poco.md`: the long-term plan for v2+ (LoRa, flow sensor).

## Commands

Activate the IDF environment once per shell. It is installed by EIM in `~/.espressif`; the config is in `eim_config.toml`.

```bash
source ~/.espressif/tools/activate_idf_v6.1.sh
idf.py build
idf.py -p /dev/ttyACM0 flash          # board must be attached to WSL via usbipd first
idf.py -p /dev/ttyACM0 monitor        # interactive; exit with Ctrl+]
```

`idf.py monitor` is interactive. To check the board's output non-interactively, read the port with pyserial from the IDF venv:

```bash
~/.espressif/tools/python/v6.1/venv/bin/python -c "import serial,time;s=serial.Serial('/dev/ttyACM0',115200,timeout=0.2);t=time.time()
while time.time()-t<3:
  l=s.readline()
  l and print(l.decode(errors='replace').rstrip())"
```

There are no tests or linters yet.

The firmware publishes Irms over MQTT to a dev broker (Mosquitto in docker, `tools/mqtt/compose.yaml`, container `auto-pit-mqtt`). Watch it with `docker exec auto-pit-mqtt mosquitto_sub -t 'auto-pit/#' -v`. The board reaches it through a Windows portproxy on `192.168.15.77:1883` (WSL is in NAT mode); see the README.

## Environment notes

- Development happens in **WSL2**. The board appears in WSL only after the user runs `usbipd attach --wsl --busid <BUSID>` in Windows PowerShell; on this machine the BUSID depends on the USB port used (seen as `7-4` and `5-4`; check `usbipd list`), VID:PID `303a:1001`. If `/dev/ttyACM0` is missing, ask the user to attach. `/dev/ttyACM0` requires membership in the `dialout` group.
- Wi-Fi credentials come from the git-ignored `dados-acesso-wifi.txt` (`ID:<ssid>` / `PASSWORD:<password>`); `main/CMakeLists.txt` turns it into a generated header in `build/`. Never commit it or print the password.
- On IDF v6, MQTT is the managed component `espressif/mqtt` (`main/idf_component.yml`), not part of the IDF core.
- `sdkconfig` is generated and git-ignored. Persistent config changes go in `sdkconfig.defaults`, which is applied only when `sdkconfig` doesn't exist, so delete `sdkconfig` to re-apply it.

## Board constraints

- 2 MB flash: `CONFIG_ESPTOOLPY_FLASHSIZE_2MB`. Don't use partition tables or OTA layouts that need more.
- The USB-C port is the chip's built-in USB Serial/JTAG; there is no UART bridge. The console is set to USB Serial/JTAG, so logs appear on `/dev/ttyACM0`.
- The ESP32-C3 has a single I2C controller. GPIO8 (SDA) and GPIO9 (SCL) are shared by the 16x2 LCD (0x27) and the ADS1115 (0x48).
- GPIO8 is also the on-board blue LED (active LOW), and GPIO8/GPIO9 are strapping pins. The LED blink is only a bring-up test; once I2C is in use, the LED can't be used for status.
- PCB pin map (full map in the "Mapa de ligações" section of the main Obsidian project note):
  - GPIO4: button, with an external 10k pull-up (R6); pressed = LOW
  - GPIO5: relay/contactor signal, driven open-drain; LOW = on
  - GPIO6: green LED
  - GPIO7: red LED
  - GPIO8/GPIO9: I2C SDA/SCL. The LCD sits behind a 5V level shifter; the ADS1115 is at 3.3V, ADDR tied to GND.
  - The ADS1115 reads the current sensor differentially on A0−A1 (A1 = ~1.65V bias).
  - Unused: GPIO0–3, GPIO10, GPIO20, GPIO21.

## Code structure

- The app lives in the single `main` component. Add new IDF component dependencies to `REQUIRES` in `main/CMakeLists.txt`; for example, the GPIO driver is `esp_driver_gpio`.
- Planned design from the project note: keep pump control isolated behind `start_pump()` / `stop_pump()` / a timer check. That way future triggers and cutoffs (LoRa command, current sensor, flow sensor) plug in without touching the core logic.

## Conventions

- Code, comments, README and commit messages are in English. Obsidian notes are in Portuguese.
