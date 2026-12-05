# RTLAirLink v1.0.0

Native AWDL research, design, and implementation by Anh Tài (xnpty) in Owly/RTLAirLink. [Credits and source history](../CREDITS.md)

## What's New in v1.0.0 (Final RTL8852BE Release)

- **Zero-Allocation AWDL RX Fast Path & Faster BlockAck Hole Recovery (`iPhone → Mac`):**
  - Eliminated `40,000+` per-second `kzalloc` / `sta_statistics()` / `kfree` heap allocations on the AWDL receive worker by introducing a zero-allocation `rtw89_mlme_get_rx_channel_status()` snapshot for `owly_awdl_deliver_rx()`.
  - Added an atomic fast-path guard to `RTLAirLinkFront::owlyFinishDeferredStop()`, removing a redundant mutex acquisition on every IPv6 subframe delivered to `awdl0` (`-33%` hot-path lock traffic).
  - Tightened RX BlockAck reorder hole recovery (`OWLY_BA_HOLE_US`: `32 ms → 16 ms`, active hole sweep: `4 ms → 2 ms` with zero idle overhead) to halve worst-case QUIC RX stalls.
- **Routerless P2P & Traffic-Driven Hardware/Firmware Tuning:**
  - Accumulated AWDL unicast TX traffic into `rtwdev->stats` / `rtwvif->stats` so `rtw89_track_work` activates PCIe RX interrupt mitigation (`rtw89_pci_recalc_int_mit`), firmware throughput offload (`rtw89_fw_h2c_tp_offload`), CFO tracking, and BT coexistence busy signaling during both routerless P2P and SCC AirDrop transfers.
- **High-Throughput Multichannel AWDL (`owly_mc`):**
  - Upgraded active-transfer slot selection from interleaved 12-slot (`0x7777`, 8 channel switches/s, 196 ms bursts) to a contiguous two-burst 14-slot schedule (`0x7F7F`, slots `0..6` & `8..14`, checking the AP at slots `7` & `15` every ~524 ms) — cutting channel switches in half (`8 → 4/s`), increasing AWDL airtime (`75% → 87.5%`), and extending contiguous QUIC bursts `2.3×` (`196 ms → 458 ms`).
  - Selects 5 GHz social channels (`ch 149` / `44`) first when associated to a 5 GHz non-social AP (faster intra-band switching), triggers multichannel immediately on association, and reduces idle repoll wakeups `4×` (`250 ms → 1000 ms`).
- **Daily-Driver Polish — S3 Wake Reconnect, Idle Power Save, & Cross-Band BT Coex:**
  - Clears stale pre-sleep scan state on S3 wake (`nativePowerChanged()`) so macOS reconnects immediately, shortens initial rejoin delay (`500 ms → 150 ms`), and probes the last associated channel (`~100 ms`) before falling back to a full scan.
  - Wires `APPLE80211_IOC_POWERSAVE` to `rtw89` `BSS_CHANGED_PS` (`-rtw89nops` opt-out), saving battery on idle single-VIF station links while automatically keeping LPS disabled whenever AWDL is active.
  - Switches PTA/antenna to 5 GHz FDD (`BTC_WLINK_V0_5G`) when a 2.4 GHz station visits 5 GHz multichannel AWDL (`ch 149`/`44`), preventing Bluetooth TDD chopping during 5 GHz AirDrop with zero H2C overhead on 5 GHz ↔ 5 GHz switches.
- **Cold-Boot `wifip2pd` Suspend / Event-Pipe Race Fix (`RTLAirLinkFront` + `RTLAirBridge`):**
  - Tracks `APPLE80211_IOC_AWDL_OPER_MODE` (`SET 217`: suspend/resume) and `OwlyAirLinkUserClient` event-pipe registration (`OwlyNativeEventReady` / `OwlyNativeEventGeneration`), deferring `enableAWDL()` while `wifip2pd` is suspended during Wi-Fi `Assoc`/`WaitForIP` or still initializing and resyncing `50 ms` after resume — eliminating cold-boot `awdlEnabled=false` wedges (`No route to host` on `awdl0`, `en1` fallback, or Mac → iPhone `missingEndpoint` failures on APs without early 802.11d Country IEs).
- **AWDL RX HE Capabilities (`GET 570`) & Safe 128-MPDU RX BlockAck (`EID 159`):**
  - Exposes binary-verified 40-byte `APPLE80211_IOC_HE_CAPABILITY` (`570`) to `wifip2pd` on AWDL (`80 MHz`, `2SS`, `MCS 0–11`) and parses optional HE Capabilities IEs (`EID 255 / Ext 35`) inside peer TLV 17 frames.
  - Upgrades AWDL RX BlockAck to IEEE 802.11ax ADDBA Extension IE (`EID 159`) with a 256-MPDU reorder ring capped safely at `128 MPDU` on RTL8852B (`192 KB` DLE FIFO), strict static-BA-CAM verification (clamping to `64 MPDU` if hardware falls back to a 64-bit dynamic BA CAM slot), and an automatic 8-timeout hole watchdog falling back to `64 MPDU`.
- **Seamless Mesh Roaming (`802.11k` / `802.11v` / `802.11r` + macOS `IOC_ROAM`):**
  - Implements **802.11k** Neighbor Reports (`EID 70` / `EID 52` 16-AP cache), **802.11v** BSS Transition Management (`EID 127` bit 19, BTM Request/Response with AWDL transfer protection), and **802.11r** Over-the-Air Fast BSS Transition (`FT-PSK` & `FT-SAE`, zero-EAPOL 4-frame handoff with automatic non-FT fallback).
  - Wires macOS native `APPLE80211_IOC_ROAM` (`107`), `ROAM_THRESH` (`80`, 12-byte ABI), and `ROAMING` (`190`), keeps BSD `en1` UP across same-ESS roams so TCP/SSH/calls stay alive, tracks live connected-AP beacon RSSI via EWMA, uses smart multi-AP (20 s targeted channel scan) vs single-AP (120 s backoff) scanning, supports `-rtw89noroam` opt-out, and exposes full roaming telemetry in `ioreg`.

## Highlights Carried from v0.5.1 & v0.5.0

- **Strict 5 GHz Regulatory Compliance (`TR`, `IL`, `JP`, ETSI/CEPT — [#1](https://github.com/xnpty/RTLAirLink/issues/1)):**
  - Automatically disables **ch 144 (`5720 MHz`)** and **U-NII-3 (`5745–5825 MHz`, ch 149–165)** in `TR`/`IL` (and U-NII-3 in `JP`, plus ch 144 across ETSI/CEPT), keeps 5 GHz AWDL strictly on **ch 44 (`5220 MHz`, 80 MHz)** in non-ch149 domains, and preserves full `ch 149` + `ch 44` operation in FCC/APAC regions (`VN`, `US`, `CA`, `SG`, `KR`, `AU`, etc.).

- **Native 802.11ax HE-SU AWDL AirDrop (enabled by default at boot):**
  - Upgrades 5 GHz 80 MHz 2×2 AWDL peer TX to **802.11ax HE-SU** (`MCS 0–11`, ramping up to **`1,200.9 Mbps` PHY** / 1024-QAM on RTL8852BE ↔ iPhone 13) with automatic `AC_BE` TXOP burst (`aifs=2 cw=7..63 txop=4096us`) while an HE peer is active and automatic EDCA restoration (`aifs=3 cw=15..1023 txop=0`) on idle.
  - Achieves **`65.40 MB/s` end-to-end (`76.2 MB/s` payload wire / `77.9 MB/s` QUIC wire, `0 / 192,070` lost packets)** over HTTP/3 QUIC, **`62.69 MB/s` end-to-end (`73.1 MB/s` wire, `1 / 196,329` lost)** over HTTP/1.1 TCP, and **`52.47 MB/s` end-to-end (`58.6 MB/s` payload wire)** in routerless peer-to-peer mode.
- **Automatic Per-Peer HE (Wi-Fi 6) → VHT80 (Wi-Fi 5 / 802.11ac) Fallback:**
  - Automatically verifies Wi-Fi 6 peers (`HE-SU verified`, zero hot-path locking/overhead once confirmed).
  - Automatically demotes older 802.11ac-only Apple peers (e.g. iPhone X/XS/8, Intel Macs) to full **`VHT80` (802.11ac, `866.7 Mbps`, 64-MPDU BA + `4,900 B` A-MSDU)** if firmware RA collapses to legacy OFDM / bottom MCS or sustained un-ACKed HE frames span `>= 150 ms` at good signal (`>= -78 dBm`), while staying immune to brief channel hops and weak RSSI and isolating Wi-Fi 5 peers from concurrent Wi-Fi 6 peers.
- **HTTP/3 QUIC TX Micro-Coalescing (`180 µs`, default ON):**
  - Uses a `thread_call`-backed microsecond coalescer (`owly_link_should_coalesce`) to pack single-packet userspace QUIC sends into full 3-subframe A-MSDUs (`2.984–2.999` subframes/MPDU) while immediately bypassing small ACKs/control (`< 1024 B`), multicast, multi-peer, and aged frames — lifting HTTP/3 QUIC AirDrop from ~`24.5 MB/s` to **`65.40 MB/s`**.
- **Chip-Aware A-MSDU Cap & Zero-Hang TXBD Protection:**
  - Caps automatic A-MSDU size against `rtwdev->chip->max_amsdu_limit` (`4,900 B` / 3 subframes on `192 KB` small-FIFO `RTL8852BE`, automatically scaling up to `7,800 B` / 5 subframes on large-FIFO chips like RTL8852C/8922A).
  - Reserves `16` TXBD slots for concurrent `en1` traffic, paces `small_fifo` bursts/doorbells, and flushes pending PCI doorbells before every TXBD reclaim (including `-ENOSPC`), eliminating `no available TXBD` / `timed out to flush pci txch: 0` hangs (**`0` TX drops / `0` `Oerrs`** across >`2.3 GB` of consecutive transfers).
- **Fast `500 ms` ADDBA Timeout Recovery & New `rtlairlinkctl` Controls:**
  - Splits TX ADDBA retry cooldown into **`500 ms`** on timeout vs **`5 s`** on explicit peer decline, and limits `win=128` ADDBA Extension IE probe to `try=1` before falling back to standard 33-byte `64-MPDU`, eliminating 5-second legacy fallback stalls (`< 0.1%` legacy frames).
  - Adds runtime toggles `rtlairlinkctl awdl-he on|off`, `awdl-amsdu auto|3|4|5`, `awdl-txop on|off`, `awdl-coalesce off|0..500`, and lock-free A-MSDU / coalescing / ring-stall telemetry in `ioreg`.

## Live Benchmarks (`awdl0` on RTL8852BE ↔ iPhone 13, ~269 MB file, macOS Tahoe 25G241)

| Test | v0.4.0 (VHT80) | **v0.5.0 (802.11ax HE-SU)** |
| --- | --- | --- |
| AirDrop Mac → iPhone (HTTP/3 QUIC, with router) | ~24–49 MB/s e2e | **65.40 MB/s e2e / 76.2 MB/s wire** (`4.116 s`, `0 / 192,070` lost, `0` PTOs) |
| AirDrop Mac → iPhone (HTTP/1.1 TCP, with router) | ~49–55 MB/s e2e (59.2 MB/s wire) | **62.69 MB/s e2e / 73.1 MB/s wire** (`4.293 s`, `1 / 196,329` lost, `99.96%` 3-sub A-MSDU) |
| AirDrop Mac → iPhone (HTTP/3 QUIC, routerless P2P) | — | **52.47 MB/s e2e / 58.6 MB/s wire** (`5.130 s`, `RTT 8 ms`) |
| AirDrop iPhone → Mac (HTTP/3 QUIC, router & routerless) | 49.8 MB/s e2e (59.2 MB/s wire) | **44.62–61.06 MB/s e2e** (`0` `Ierrs`, `0` out-of-order, `2 ms` delta router vs routerless) |
| iPhone Mirroring (auto-RTG via `rtlairlink-rtgd`) | Smooth 60 fps (`0xffff`) | **Smooth 60 fps** (`shared_slots=0xffff` 16/16; requires [Mirra](https://github.com/eiyuumiru/Mirra)) |

## Supported Realtek Cards

- **RTL8852BE** (`10ec:b852`, `10ec:b85b`): **Tested & Verified** on macOS Tahoe 25G241 (Wi-Fi 6 + HE-SU AirDrop + full Apple Continuity: Handoff, Universal Clipboard, Continuity Camera, Instant Hotspot, Sidecar, and iPhone Mirroring).
- **RTL8851BE** (`10ec:b851`), **RTL8852AE** (`10ec:8852`, `10ec:a85a`), **RTL8852BTE** (`10ec:b520`), **RTL8852CE** (`10ec:c852`), **RTL8922AE** (`10ec:8922`, `10ec:892b`), **RTL8922DE** (`10ec:892d`, `10ec:882d`, `10ec:895d`): **Untested — Wi-Fi is untested and AirDrop / AWDL may not work.**

[Verification details](STATUS.md) · [Installation guide](INSTALL.md) · [Hướng dẫn tiếng Việt](../README_VI.md)
