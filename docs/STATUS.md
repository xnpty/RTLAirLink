# RTLAirLink 1.0.0 Verification

Live hardware verification was completed on a **Realtek RTL8852BE (`10ec:b852`, BT `0x0BDA:0x4853`)** running **macOS Tahoe 26.7.1 (build 25G241)** and **OpenCore 1.0.9**, paired with an **iPhone 13 (`iPhone14,5`)**, covering two-way AirDrop v2 (HTTP/3 QUIC & HTTP/1.1 TCP, both with Wi-Fi 6 / 802.11ac routers and routerless standalone P2P), 5 GHz WPA3 Instant Hotspot, full Apple Continuity, and S3 Sleep/Wake. Other Realtek PCIe `rtw89` cards (`RTL8852BTE`, `RTL8852CE`, `RTL8851BE`, `RTL8852AE`, `RTL8922AE`, `RTL8922DE`) are covered by our multi-chip host test suite and still require real-hardware verification from community testers.

## Final v1.0.0 Live Hardware Matrix (2026-12-06, 8/8 AirDrop + Hotspot + S3 Sleep/Wake)

*All measurements were taken in a crowded everyday RF environment (~10–20 surrounding 5 GHz routers and numerous 2.4 GHz networks), not a shielded/ideal lab environment.*

- **AirDrop Mac → iPhone (HTTP/3 QUIC, 802.11ac router `Chu Dat_5G`, `awdl0`):** **`60.14 MB/s`** and **`60.84 MB/s`** end-to-end (`500M` bucket, `3.89–3.94 s` outbound), **`0` QUIC PTOs**, **`0` QUIC blackholes**, **`0` peer DELBAs**, **`0` `device_done=0`**, `768,169 / 256,320 = 2.997 / 3.000` A-MSDU packing, HE-SU locked at `MCS 7–11` (`720.6–1,200.9 Mbps`), `0` HE→VHT fallbacks.
- **AirDrop Mac → iPhone (HTTP/3 QUIC, AX router peak):** **`65.40 MB/s` end-to-end** (`523 Mbps`, `4.116 s` total / `3.531 s` outbound), **`76.2 MB/s` payload wire / `77.9 MB/s` QUIC wire**, **`0 / 192,070` lost packets**, **`0` PTOs**.
- **AirDrop Mac → iPhone (HTTP/1.1 TCP):** **`62.69 MB/s` end-to-end** (`73.1 MB/s` wire, `4.293 s`), **`1 / 196,329` lost packets**, **`99.96%` 3-subframe A-MSDU** (`2.999`/MPDU).
- **AirDrop Mac → iPhone (HTTP/3 QUIC, routerless standalone P2P):** **`43.86 – 61.34 MB/s` end-to-end** (`58.6+ MB/s` wire, **`0` PTOs**, **`0` DELBAs**, `RTT 8 ms`).
- **AirDrop iPhone → Mac (HTTP/3 QUIC, router & routerless):** **`42.90 – 61.06 MB/s` end-to-end** on `awdl0` (**`0` PTOs**, **`0` `Ierrs`**, **`0` out-of-order**).
- **Instant Hotspot (5 GHz WPA3 SAE + PMF, outside iPhone Hotspot settings):** Connected cleanly on the first attempt (`bi=300 local=1`, 5745 MHz / 80 MHz, SAE + PMF) in **`482 ms`**, and returned cleanly to infrastructure Wi-Fi in **`198 ms`**.
- **S3 Sleep & Wake:** Full `PMRD: System Sleep` → `System Wake` → `kIOMessageSystemHasPoweredOn` verified; `en1` reconnected cleanly (`650.0 Mb/s` TX / `468.0 Mb/s` RX), and `TetheringAgent` rediscovered iPhone Continuity within **`~2 s`** of wake.
- **Sustained stability counters (`ioreg` & `rtlairlinkctl status`):** **`0` `RTW89 TX Dropped`**, **`0` `RTW89 Rejoins`**, **`0` `RTW89 Beacon Losses`**, **`0` `RTW89 Beacon Updates`**, **`0` `RTW89 RX Undecrypted`**, **`0` `RTW89 RX Replayed`**, **`0` `RTW89 RX Reorder Timeouts`**, and **`RTW89ScansHeldBusy = 5`** (blocking background scans during active AirDrop transfers).

## iPhone Mirroring & Continuity

- `RTLAirBridge.kext` verified active with the **14-rule BT 5.0 `bluetoothd` HCI/RPA patch** and **`wifip2pd` D2D AAAA guard**.
- `RTLAirLinkFront` (`OwlyNativePeerDataRevision = 8`) verified serving `GET 130`, `SET 143`, and expedited `0x33` / UMI `0x45` indications.
- `rtlairlink-rtgd` auto-detects `iPhone Mirroring` TCP connections on `awdl0`, enables AWDL RTG (`shared_slots = 0xffff`, 16/16 slots), and cleanly releases RTG on disconnect.

## Automated Host, Sanitizer & ABI Gates

All release gates pass in normal and ASan/UBSan modes:
- `make hosttest` (26 targets including RTL8852BE `00`/`ff`/fakechip, `selftest` with 802.11k/v/r FT crypto & parser checks, 160 MHz/EHT wide rounds, SAE kernel crypto, Apple Personal Hotspot & beacon-debounce tests, and all 11 other Realtek PCI chip IDs)
- `Bridge-Source` source SHA-256 verification, lifecycle audit, and all **7** host test suites (`hosttest-sanitize`, `bootstrap-hosttest`, `target-hosttest`, `entitlement-hosttest`, `native-adapter-hosttest`, `bt5-patch-hosttest`, `p2p-dns-patch-hosttest`)
- `tests/native_link_test.c` (**`9,902`** normal + ASan/UBSan checks including dot-slot `.` TX gating, `owly_link_should_coalesce`, and TLV 17 VHT + HE Capabilities IE decoding)
- `tests/check_raw_tx.py` (`71/71`), `tests/check_ht.py` (`GET 154`/`214`/`570`), `tests/check_block_ack.py` (`6/6`, including HE→VHT fallback, 128-MPDU HE RX BA, and dynamic BA CAM clamp), `tests/check_standalone.py`, `tests/check_data_host.py` (`262`), `tests/check_radio_timing.py`, `tests/check_unicast.py`, `tests/check_service.py`, `tests/check_platform.py` (`4` cross-TU ABI cases)
- `tests/check_p2p_abi.py` (323 vtable words), `check_kpi.py` (515/515 KPI imports), `bind_bridge.py --check`, and `codesign --verify --deep --strict`
