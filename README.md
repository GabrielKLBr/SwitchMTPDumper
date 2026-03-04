# DumpSwitch

Nintendo Switch homebrew that exposes all installed games, updates, and DLCs as `.nsp` files via USB MTP. Connect the cable, open Explorer on your PC, and copy the files — no extra software required.

## Features

- **Native MTP** — The Switch appears as a portable device in Windows (like an Android phone)
- **Complete list** — Base games, updates, and DLCs installed on NAND and SD card
- **Direct dump** — Drag and drop `.nsp` files to your PC
- **Progress bar** — Displayed on the Switch screen during copy operations

## Requirements

- Nintendo Switch with [Atmosphere](https://github.com/Atmosphere-NX/Atmosphere) (or other CFW)
- USB-C cable
- **Title override mode** — Hold **R** when launching any game for full service access

## How to use

1. **Build** (requires [devkitPro](https://devkitpro.org/) with libnx):
   ```bash
   make
   ```

2. **Install** — Copy `DumpSwitch.nro` to `/switch/` on the SD card

3. **Run** — Launch via hbmenu in **title override mode** (hold R when launching a game)

4. **Connect** — Plug the USB cable into your PC

5. **Copy** — The Switch appears in Explorer; open the "Installed Titles" folder and drag `.nsp` files to your PC

6. **Exit** — Press **+** on the controller (needs a fix)

## Deploy via nxlink

To send the `.nro` directly to the Switch over the network:

```bash
make deploy
# or with a specific IP:
make deploy NXLINK_ARGS="-a 192.168.1.XXX"
```

With nxlink connected, the PC terminal shows the game list with colors and real-time transfer status.

## Credits and licenses

### DumpSwitch

DumpSwitch is an independent project that uses the MTP protocol for dumping installed titles.

### mtp-server-nx

The MTP core (protocol, USB, server) is based on **[mtp-server-nx](https://github.com/retronx-team/mtp-server-nx)**:

- **Port author:** Gillou68310
- **License:** Apache License 2.0
- **Repository:** https://github.com/retronx-team/mtp-server-nx

mtp-server-nx is a port of the Ubuntu [mtp-server](https://manpages.ubuntu.com/manpages/xenial/man1/mtp-server.1.html) to Nintendo Switch.

### Android Open Source Project (AOSP)

The original MTP code (MtpServer, MtpPacket, MtpDatabase, etc.) comes from the **Android Open Source Project**:

- **License:** Apache License 2.0
- Copyright (C) 2010 The Android Open Source Project

### libnx

- [devkitPro](https://devkitpro.org/) / [libnx](https://github.com/switchbrew/libnx) — SDK for Nintendo Switch homebrew

---

## License

Code derived from mtp-server-nx and AOSP remains under Apache License 2.0. See the [LICENSE](LICENSE) file for details.