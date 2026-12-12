# ldn_mitm_overlay

ldn_mitm with a Tesla overlay for configuration. The sysmodule is the original
work of [DefenderOfHyrule](https://github.com/DefenderOfHyrule/ldn_mitm).

Configuration is handled entirely by the Tesla overlay. No standalone
configuration applet is shipped.

## Contents

- `ldn_mitm` sysmodule 1.22.3 for Atmosphère 1.12.3 / firmware 23.6.0.
- Tesla overlay for status, system information and log export.

## Overlay features

- Toggle ldn_mitm and logging.
- Show the sysmodule version, Atmosphère, firmware and current IP.
- Export `sdmc:/ldn_mitm.log` to `sdmc:/ldn_mitm_export.log`.

## Requirements

- Atmosphère 1.12.3 / firmware 23.6.0.
- Tesla environment (nx-ovlloader with Tesla Menu or Ultrahand).

## Install

Copy `atmosphere` and `switch` to the SD card root, then restart the console.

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
