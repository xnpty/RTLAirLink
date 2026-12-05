# RTLAirLink 1.0.0 Verification

The live hardware RF baseline below was verified on a **Realtek RTL8852BE (`10ec:b852`)** running **macOS Tahoe 26 (build 25G241)** and **OpenCore 1.0.9**, paired with an **iPhone 13 (`iPhone14,5`)**, using a ~269 MB test file across HTTP/3 QUIC and HTTP/1.1 TCP, both with router (`en1` on ch 149) and routerless peer-to-peer. **v1.0.0** builds directly on that verified baseline with zero-allocation RX fast-path, tighter `16 ms` RX BA hole recovery, AWDL RX HE Capabilities (`GET 570`) + safe 128-MPDU RX BlockAck (`EID 159`, static-CAM verified + hole-watchdog fallback), AWDL TX traffic telemetry, 14-slot contiguous multichannel AWDL (`0x7F7F`), S3 wake fast reconnect, idle `APPLE80211_IOC_POWERSAVE` LPS wiring, and full Mesh Roaming (`802.11k`/`802.11v`/`802.11r` + seamless macOS `IOC_ROAM`) — all verified through the full host, ASan/UBSan, ABI, and KPI test suites.

## AirDrop (`awdl0`, `transport: "awdl"`, ch 149 802.11ax HE-SU 80 MHz 2×2)

- **Mac → iPhone (HTTP/3 QUIC, with router):** Peak **`65.40 MB/s` end-to-end** (`523 Mbps`, `4.116 s` total / `3.531 s` outbound), **`76.2 MB/s` payload wire / `77.9 MB/s` QUIC wire** (`~650 Mbps` L2), **`0 / 192,070` lost packets**, **`0` PTOs**. Firmware TX rate verified ramping to **`HE MCS 11` (`1,200.9 Mbps` PHY)** with `HE-SU verified` locked on `reports=3 mcs=9`.
- **Mac → iPhone (HTTP/1.1 TCP, with router):** Peak **`62.69 MB/s` end-to-end** (`501 Mbps`, `4.293 s` total / `3.686 s` outbound), **`73.1 MB/s` wire**, **`1 / 196,329` lost packets** (`1,412 B` retransmitted), `390,769 / 130,305 = 2.999` subframes/MPDU (**`99.96%` 3-subframe A-MSDU**).
- **Mac → iPhone (HTTP/3 QUIC, routerless P2P):** Up to **`52.47 MB/s` end-to-end** (`420 Mbps`, `5.130 s` total / `4.595 s` outbound, `58.6 MB/s` payload wire / `59.9 MB/s` QUIC wire, `RTT 8 ms`).
- **iPhone → Mac (HTTP/3 QUIC, router & routerless):** **`44.62 MB/s` end-to-end** (`49.9 MB/s` QUIC wire, `6.035 s` with router vs `6.033 s` routerless, `0` out-of-order, `0` `Ierrs`; up to **`61.06 MB/s` e2e** / `70.6 MB/s` QUIC wire on peak RX MCS), confirming `180 µs` TX micro-coalescing bypasses small QUIC ACK packets (`< 1024 B`) immediately.
- **Sustained hardware stability:** Across >`2.3 GB` of consecutive live transfers (`awdl0`), **`0` `RTW89 TX Dropped`**, **`0` `awdl0 Oerrs`**, **`0` `awdl0 Ierrs`**, **`0` TXBD/DMA errors**, and clean `HE EDCA` burst/restore transitions on peer idle.

## iPhone Mirroring (AWDL RTG + `rtlairlink-rtgd`)

- `RTLAirLinkFront` (`OwlyNativePeerDataRevision = 8`) verified serving `GET 130`, `SET 143`, and expedited `0x33` / UMI `0x45` indications.
- `rtlairlink-rtgd` auto-detects `iPhone Mirroring` TCP connections on `awdl0`, enables AWDL RTG (`shared_slots = 0xffff`, 16/16 slots), and cleanly releases RTG on disconnect.

## Automated Host & ABI Gates

All release gates pass in normal and ASan/UBSan modes:
- `make hosttest` (RTL8852BE `00`/`ff`/fakechip, `selftest` including 802.11k/v/r FT crypto & parser checks, 160 MHz/EHT wide rounds, SAE kernel crypto, and all 11 other Realtek chip IDs)
- `Bridge-Source` source verification, lifecycle audits, and all 5 host test suites
- `tests/check_raw_tx.py`
- `tests/check_ht.py` (normal + ASan/UBSan + dispatch + feature_off, verifying `GET 154` HT, `GET 214` VHT, and 40-byte `GET 570` HE capability ABI)
- `tests/native_link_test.c` (`9,899` ASan/UBSan checks including `owly_link_should_coalesce` and TLV 17 VHT + HE Capabilities IE decoding) + `tests/check_platform.py` (`4` cross-TU ABI cases)
- `tests/check_block_ack.py` (6/6 normal + ASan/UBSan, including chip-aware A-MSDU cap, `500 ms` vs `5 s` ADDBA cooldown, default HE-SU boot state, all 5 per-peer `HE -> VHT80` auto-fallback scenarios, 128-MPDU HE RX BA with ADDBA Extension IE, dynamic BA CAM 64-MPDU clamp, and 8-timeout hole watchdog fallback)
- `tests/check_p2p_abi.py` (322 vtable words), `check_kpi.py` (515/515 KPI imports), `bind_bridge.py --check`, and `codesign --verify --strict`
