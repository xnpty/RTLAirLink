# RTLAirLink v0.5.1

Native AWDL research, design, and implementation by Anh Tài (xnpty) in Owly/RTLAirLink. [Credits and source history](../CREDITS.md)

## What's New in v0.5.1

- **5 GHz Regulatory Compliance for Turkey (`TR`), ETSI/Europe, Japan (`JP`), and Israel (`IL`) ([#1](https://github.com/xnpty/RTLAirLink/issues/1)):**
  - Automatically marks **channel 144 (`5720 MHz`)** and **U-NII-3 (`5745–5825 MHz`, channels 149–165)** as `IEEE80211_CHAN_DISABLED` when operating in **`TR`** or **`IL`** (and U-NII-3 in **`JP`**, plus ch 144 across ETSI/CEPT domains), removing them from scanning, `APPLE80211_IOC_SUPPORTED_CHANNELS`, association, and AWDL.
  - Blocks **channel 149 (`5745 MHz`)** for AWDL in **`TR`**, **`JP`**, **`IL`**, and European ETSI/CEPT countries so AWDL strictly uses **channel 44 (`5220 MHz`, full 80 MHz U-NII-1)** and **channel 6 (`2437 MHz`)** — matching Apple's native ETSI AWDL channel policy.
  - Immediately evacuates standalone/multichannel AWDL off any disallowed channel upon country change and keeps pure single-channel SCC on **channel 44** when connected to a ch 44 router in non-ch149 regions.
  - Preserves full U-NII-3 (`ch 149`) + `ch 44` support unchanged for FCC/APAC regions (`VN`, `US`, `CA`, `SG`, `KR`, `AU`, etc.).

## Highlights Carried from v0.5.0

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
