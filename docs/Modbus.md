# Modbus TCP server for OpenDTU

This branch adds a **Modbus TCP server** to OpenDTU so that energy managers and
other Modbus clients (for example a Smart1 EMS, Home Assistant, evcc) can read the
aggregated inverter data without MQTT.

The server code originates from the upstream pull request
[tbnobody/OpenDTU#1893](https://github.com/tbnobody/OpenDTU/pull/1893) by Bobby Noelte
(inspired by [ArekKubacki/OpenDTU](https://github.com/ArekKubacki/OpenDTU)).
This fork brings it onto a current OpenDTU `master` and fixes several problems, see
[What is different from PR #1893](#what-is-different-from-pr-1893).

> **Status:** compiles for all environments in CI (`generic`, `generic_esp32`,
> `generic_esp32s3`, `generic_esp32s3_usb`). It is **not merged upstream** and has
> only had limited testing on real hardware. Use at your own risk.

## Enable it

1. Flash a firmware built from this branch (see [Build](#build)).
2. Open the web UI, *Settings → Modbus*.
3. Enable Modbus TCP, choose the number of clients (1 to 8) and the unit IDs, save.

| Setting | Default | Allowed |
|---|---|---|
| Modbus TCP enabled | off | on/off |
| TCP port | 502 | only changeable in the config file (`modbus.port`), not in the web UI |
| Max. clients | 1 | 1 to 8 |
| Unit ID "DTU Pro" | 1 | 1 to 247 |
| Unit ID "Total" (SunSpec inverter) | 125 | 1 to 247 |
| Unit ID "Meter" (SunSpec meter) | 243 | 1 to 247 |

The three unit IDs must be different. The web UI rejects invalid values.

## Supported functions

* Only function code **0x03 (read holding registers)**. The server is read only.
* One request may read **at most 125 registers** (Modbus specification limit).
  Anything else gets exception 0x03 (illegal data value).
* Addresses outside the maps below get exception 0x02 (illegal data address).
* 32 bit values (float32, uint32) are sent **high word first**.

## Register maps

### Unit "Total" (default ID 125), SunSpec inverter

Starts at register 40000 (SunSpec base). The values are the sum over all enabled inverters.

| Registers | Content |
|---|---|
| 40000 to 40069 | SunSpec model 1 (common): manufacturer `OpenDTU`, model `OpenDTU Total`, options (pin mapping), version (git hash), serial number, device address |
| 40070 to 40169 | SunSpec model 12 (IPv4): MAC, IP, netmask, gateway, DNS 1/2, host name |
| 40170 to 40231 | SunSpec model 113 (three phase inverter, float) |
| 40232 | End of models marker (0) |

Model 113 values that are filled, all float32:

| Registers | Value | Unit |
|---|---|---|
| 40192 to 40193 | AC power | W |
| 40202 to 40203 | AC lifetime energy | Wh |
| 40208 to 40209 | DC power | W |

All other float points of the model are NaN, status registers are 0.

### Unit "Meter" (default ID 243), SunSpec meter

| Registers | Content |
|---|---|
| 40000 to 40069 | SunSpec model 1 (common), model `OpenDTU Meter` |
| 40070 to 40197 | SunSpec model 211 (single phase meter, float) |
| 40198 | End of models marker (0) |

| Registers | Value | Unit |
|---|---|---|
| 40098 to 40099 | Total real power, **negative** (power is fed in) | W |
| 40130 to 40131 | Total real energy exported | Wh |

### Unit "DTU Pro" (default ID 1), Hoymiles DTU-Pro compatible

* `0x2000` serial number list: 3 registers per entry. Entry 0 is the DTU serial,
  then one entry per inverter, then an all-zero entry as end marker (up to 99 entries).
* `0x1000` data list: **20 registers per DC channel**, in inverter order. A zero block marks the end.

Offsets inside one 20 register block:

| Offset | Value | Scaling |
|---|---|---|
| 0 to 3 | Inverter serial number and port number | |
| 4 | PV voltage | 0.1 V |
| 5 | PV current | 0.01 A |
| 6 | Grid voltage | 0.1 V |
| 7 | Grid frequency | 0.01 Hz |
| 8 | PV power | 0.1 W |
| 9 | Production today | Wh, uint16 |
| 10 to 11 | Production total | Wh, uint32 (see known limitations) |
| 12 | Temperature | 0.1 °C |
| 13 | Operating status | fixed value 3 |
| 14 | Alarm code | 130 if the inverter is offline |
| 15 | Alarm count | |
| 16 | Link status | fixed value 0x0107 |
| 17 to 19 | Reserved | 0 |

## Home Assistant example

```yaml
modbus:
  - type: tcp
    name: opendtu
    host: 192.168.x.x
    port: 502
    delay: 5
    timeout: 10
    sensors:
      - name: "OpenDTU Total AC Power"
        unique_id: opendtu_total_ac_power
        slave: 125
        address: 40192
        data_type: float32
        unit_of_measurement: W
        device_class: power
        state_class: measurement
        scan_interval: 10
```

## What is different from PR #1893

Commits on branch `feature/modbus-tcp`:

1. **Add Modbus TCP server (based on PR #1893), rebased onto current master.**
   * Rebased onto OpenDTU `master` of 2026-11-11 (the PR was 39 commits behind).
   * Merge conflicts resolved in `platformio.ini` (kept `MycilaNTP 6.0.6` from master)
     and in the pre-built web app `webapp_dist/js/app.js.gz`, which was rebuilt from source.
   * The eModbus library is **pinned to `v1.7.6.stable`**. The PR referenced the
     unpinned git master, which can break the build without any change in OpenDTU.
2. **Modbus: validate requests, fix IP string truncation, unregister stale workers, validate web settings.**
   * *Request validation:* the number of requested registers was taken from the
     request without any check. A broken or hostile client asking for e.g. 65535
     registers made the device build a huge response and run out of heap. Requests
     must now be exactly 6 bytes long and ask for 1 to 125 registers
     (`ModbusDTUParseReadRequest` in `src/ModbusDtu.cpp`).
   * *IP strings:* IP, netmask, gateway and DNS were cut off after 12 characters
     (for example `192.168.178.1` became `192.168.178.`). The buffer is now 16 bytes
     and the conversion is no longer cached (the cache was overwritten by the other
     helpers anyway).
   * *Stale workers:* after changing the unit IDs in the web UI the old IDs stayed
     registered because the server was stopped using the new IDs. The registered IDs
     are now remembered in `ModbusSettingsClass` and unregistered correctly.
   * *Web API validation* (`src/WebApi_modbus.cpp`): clients 1 to 8, unit IDs 1 to 247
     and unique. The configuration write guard now only covers the changes
     themselves, not the sending of the response.
3. **Modbus: eModbus accessors are not const, fix helper signatures.** Fixes the
   first CI build.
4. **CI:** `workflow_dispatch` was added to `.github/workflows/build.yml` so the
   build can be started manually from the Actions tab. The workflow ignores
   pushes that only change `docs/**` or `*.md`.

5. **Web UI: remove the firmware update check, add fork notice.**
   * The *System Info* page asked `api.github.com` (upstream `tbnobody/OpenDTU`) for
     new commits on the firmware's branch. For a fork build this showed an error and
     is meaningless, so the whole check was removed: the switch and status badge in
     *System Info → Firmware Information*, the request in `SystemInfoView.vue`, the
     `update_*` fields in `types/SystemStatus.ts` and the related texts in all
     locale files. No request to GitHub is made by the web UI anymore. The git hash
     link in the same table now points to this fork.
   * A footer on every page and a new entry *Fork by GmbH07* on the *About* page
     state that this is a fork with Modbus TCP and not an official OpenDTU release.
   * The web app was rebuilt (`webapp_dist/`), which the firmware embeds.

Not changed: the register maps and the general design of the PR.

## Known limitations

* The Modbus handlers run in the async TCP task and read inverter data while the
  main loop may update it. There is no locking. This is the same pattern the
  rest of OpenDTU's web API uses, but it is a possible source of rare problems.
* "DTU Pro" register 10 to 11 (production total) is converted through a `uint16_t`
  cast in `src/ModbusDtuPro.cpp`, so the value wraps at 65535 Wh. Not fixed yet.
* Whether the crashes reported with the original PR build are fixed is **not
  confirmed**. The request validation removes one plausible cause. If the device
  still resets, please attach a serial log with the backtrace to an issue.
* The TCP port can only be changed in the configuration file.

## Build

Locally with PlatformIO:

```
git clone -b feature/modbus-tcp https://github.com/gmbh07/OpenDTU
cd OpenDTU
pio run -e generic_esp32s3_usb
```

The firmware is created in `.pio/build/<environment>/firmware.bin`.
The environment depends on your board, for the OpenDTU Fusion board see
the [OpenDTU Fusion documentation](https://www.opendtu.solar/3rd_party/opendtu_fusion/).

Without a local setup: enable GitHub Actions in your fork, start the workflow
*OpenDTU Build* (Actions tab → *Run workflow*) and download the artifact of your
environment from the finished run.

## License

OpenDTU is GPL-2.0-or-later. The Modbus code keeps the copyright of its author
Bobby Noelte, see the file headers.
