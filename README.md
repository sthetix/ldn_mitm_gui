# ldn_mitm_overlay

Tesla overlay for [ldn_mitm](https://github.com/DefenderOfHyrule/ldn_mitm), the
local wireless LAN bridge for Atmosphère.

## Features

- Toggle ldn_mitm and logging.
- Show the sysmodule version, Atmosphère, firmware and current IP.
- Export `sdmc:/ldn_mitm.log` to `sdmc:/ldn_mitm_export.log`.

## Requirements

- Atmosphère 1.12.3 / firmware 23.6.0.
- ldn_mitm 1.22.3 sysmodule installed.
- Tesla environment (nx-ovlloader with Tesla Menu or Ultrahand).

## Install

Copy `switch/.overlays/ldnmitm_config.ovl` to the SD card and restart the
console. Open the overlay from the Tesla menu.

## Build

Initialize the libtesla submodule, then run `make`:

```bash
git submodule update --init --recursive
make
```

The build requires devkitPro with `switch-dev` and `libnx`.

## Credits

The ldn_mitm sysmodule is the work of
[DefenderOfHyrule](https://github.com/DefenderOfHyrule/ldn_mitm).
Tesla is by WerWolv and contributors.

## License

GPLv2. See `LICENSE`.
