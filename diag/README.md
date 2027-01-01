# Diagnostics: a fault-memory page for the BMW CIC HIGH

A plugin of its own (`DGPlugin`, menu **Vehicle information > Diagnostics**), next to CarPlay and independent of it.
It asks the car's control units for their fault memories through the CIC's own "MOST over IP" service and lists units,
faults, and one fault with its text and state. Russian when the CIC's menus are Russian, else English.

- **Read only.** Two requests exist, `1A 80` and `18 02 FF FF` (`dg_request_ok` in `src/dg_moip.h`). No clearing.
- **Only on a button press.** Nothing is sent at start, when a page opens, or in the background.
- Status: an experiment. In an E60 with a retrofitted CIC High (23 Dec 2026) the units on K-CAN answered; the engine, the gearbox
  and the DSC did not, from any of the tester addresses tried, with the engine running. The gateway (KGM) probably does not
  pass the requests on; that was not measured on the bus.
- Version -3 (1 Jan 2027, not in a car yet) asks the engine, the gearbox, the DSC and the fuel pump four times through
  tester F2, which was asked only once before: josemalm32's cic-live-monitor reaches the engine that way on an E60 LCI
  (its issue 46).

| Path | |
|---|---|
| `src/dg_moip.h` | the service's protocol, the two requests |
| `src/dg_core.h` | units, answers, fault texts |
| `src/DGPlugin.cpp`, `.xml`, `.manifest` | pages, HmiMain glue |
| `src/dg_sock.h` | sockets, files, log (`/mnt/hbdebug/diag/log.txt`) |
| `tools/catalog.py` | fault texts from the owner's own SGBDs: **BMW's data, never commit the result** |
| `tools/build.py` | `python diag/tools/build.py --catalog DIR --out DIR` |
| `tests/run.py CATALOG` | plugin against a simulated service, car and HmiMain |
| `tests/ksh_test.py` | the installer under QNX's own PD KSH, the CIC's shell |
| `tests/run_linux.py USB_DIR` | sockets and installer in a container |

The protocol was described by josemalm32 (cic-plugin-framework, `docs/develop/moip-api.md`); the code here is our own.
Glue code follows `cpl/src/plugin/CPPlugin.cpp`. Licence: GPL-3.0, as `cpl/`.
