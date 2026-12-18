# RTLAirLink v1.1.1

**Standalone native Wi-Fi (`rtw89`) & complete Apple Continuity driver suite for Realtek PCIe Wi-Fi on macOS Tahoe (`x86_64`).**

Research, architecture, and implementation by Anh Tài (`xnpty`) in RTLAirLink / Owly — an all-in-one, self-contained macOS Wi-Fi & Continuity driver suite with no separate Wi-Fi driver required. [Credits and open-source provenance](../CREDITS.md)

## What's New in v1.1.1 (2026-12-18)

- **Private-COW userspace patching — fixes APFS `SIGBUS` crash loop ([#4](https://github.com/xnpty/RTLAirLink/issues/4), `cb83468`):**
  - Removed the `_cs_validate_page` hook from `RTLAirBridge.kext` so shared APFS SSV UBC pages for `/usr/sbin/bluetoothd` and `/usr/libexec/wifip2pd` are never modified in place. Matching 4 KiB pages are now patched strictly inside per-process private Copy-On-Write (`VM_PROT_COPY`) shadow pages during exec (`W^X` preserved: `R|W|COPY` → write → `R|X`).
  - Verified over 3+ days on both `25G241` and `25G429` with zero `EBADMSG` / `SIGBUS` crash loops. `OwlyEB1FileBlocksV1` stays all zeros and `rtlairlink-rtgd` automatically skips compressed block locking when `OwlyEB1UserCowPatchedPages` is present.
- **Single-timeout HCI stall recovery mitigation (`OwlyBT5Patch` Rule 15, [#4](https://github.com/xnpty/RTLAirLink/issues/4), `f71854f`):**
  - Added `kBitHciTimeoutRecover` (`0x4000`) changing `jbe` (`0x76`) → `jb` (`0x72`) on `bluetoothd`'s `STATUS 621` (`OI_HCI_EXPECTED_EVENT_TIMEOUT`) check so a single ~10 s timeout dispatches Apple's existing powered-on HCI stall recovery handler instead of leaving `bluetoothd` silently wedged when subsequent commands succeed. Recovery mitigation only (does not alter controller firmware); disabled by `-rtlaibt5off`.
- **Realtek `0BDA:B86A` (RTL8852BE-VT) Bluetooth support ([#6](https://github.com/xnpty/RTLAirLink/issues/6), `1eee37e` + `2d1f3f1`):**
  - Added `0bda:b86a` to `DEPENDENCIES.json` and deterministic `Contents/Info.plist` personality injection (`RealtekBluetoothFirmware_0bda_b86a`) during `build.py` packaging and `install_efi.py` installation (reusing the already-embedded `rtl8852btu_fw.bin` with the upstream kext binary untouched). `--with-bluetooth` replaces unpatched stock `RealtekBluetoothFirmware.kext` 1.0.2 bundles instead of reusing them.
  - Added **`OwlyBT5Patch` Rule 16** (`kBitEventMaskPage2Opt = 0x8000`, `kAllRulesMask = 0xffff`): skips `HCI_Set_Event_Mask_Page_2` (`0x0C63`) cleanly when `Read_Local_Supported_Commands` omits octet 22, bit 2 (`0x1604`) — before enabling `Encryption_Change_v2` (`0x59`) on `0x0413`/`0x2019` — preventing synchronous `0x274` (`628`, `OI_HCI_COMMAND_UNSUPPORTED`) init aborts that latched `bluetoothExternalDongleFailed = %01`. Controllers advertising `0x0C63` remain untouched; all other errors fail closed. Disabled by `-rtlaibt5off`.
- **Docs & RTL8922AE community verification ([#7](https://github.com/xnpty/RTLAirLink/issues/7), `89d5aeb`):**
  - Marked RTL8922AE (`10ec:8922`) Wi-Fi/BT as community verified (802.11ax up to 1,200 Mbps MCS 11 on 5 GHz 80 MHz, 2+ days BT; 6 GHz listen-only; BE-gen AWDL not yet unlocked).

## What's New in v1.1.0

- **Full RTL8852CE (`10ec:c852`) & RTL8852BTE (`10ec:b520`) AX AWDL / HE-SU Unlock (Community Testers Welcome):**
  - Opened **all 11** AX dual-`chanctx` AWDL gates cleanly to `RTL8852B || RTL8852BT || RTL8852C` (self-address CAM, peer RX BlockAck CAM including `RTW89_BACAM_V0_EXT` on 8852C, auxiliary BSSID CAM & readiness, AX SCC RX filter & scan-complete restore, high Address CAM placement, TXWD port/rate/sequence preservation, TXWD diagnostics, and immediate AWDL data RX release) — automatically enabling RTL8852CE's `448 KB` SRAM `256`-MPDU burst budget and `7,800 B` (5-subframe) A-MSDU scaling.
  - Fixed `-95` (`-EOPNOTSUPP`) join abort on cards without self-address CAM (`owly_awdl_idle.inc`, merged back from community fixes built on RTLAirLink's AWDL base in `AirPort_RTW89` v0.8.0).
- **Bluetooth/Wi-Fi Coex Silent Scoreboard Fix (`-rtw89btstrict` opt-out):**
  - Treats an all-zero macOS Bluetooth scoreboard as silent/idle-on instead of BT-off (`third_party/rtw89/coex.c`, `RTLAirLink.cpp`) so hardware PTA stops parking the antenna on `WONLY` (`gnt_bt = 0`) and dropping Continuity BLE links (adapted from `AirPort_RTW89` PR #26).
- **Auto-Join After S3 Wake & Wi-Fi Off/On ([#3](https://github.com/xnpty/RTLAirLink/issues/3)):**
  - Posts 248-byte `APPLE80211_M_DRIVER_AVAILABLE` (`0x37`) across boot, `CARD_CAPABILITIES` GET, `backEnable(true)`, `wakeRadio()`, and `POWER` ON so `airportd`'s `isDriverAvailable` never stalls at `0` (`error 37 'driver not available'`).
- **LPS + AWDL Coexistence, Adaptive Low-Latency Multichannel & Tahoe `26.7.3` Hardening ([#2](https://github.com/xnpty/RTLAirLink/issues/2)):**
  - Wired missing scalar `APPLE80211_IOC_POWERSAVE` in `backIoctl()`, cleared Port 0 LPS cleanly before `add_interface()` creates Port 1 AWDL and at the start of `mlme_teardown()`.
  - Added `owly_link_data_bulk()` & `owly_mc_pick_slots_ex()`: interactive Continuity/Universal Clipboard exchanges stay in **8/16 interleaved slots (`0x5555`)**, sustained AirDrop escalates to **14/16 (`0x7F7F`)**, fresh sync enable gets a **3 s 4/16 discovery boost (`0x1111`)**, plus `-owlymc8` / `owlymcslots=2..14` boot-args.
  - Hardened `OwlyBT5Patch` Rules 12–13 fail-closed checks with cross-segment `__TEXT -> __DATA` RIP-relative displacements and non-spammy `IOLog` reporting (`0x3fff` on `25G241`, core Rules 1–9 `0x1ff` confirmed on `25G342`).
- **AWDL RX / MC / `SET 129`, Tahoe `26.7.1`/`26.7.3` Compatibility & Bridge ABI Diagnostics (merged back from community fixes built on RTLAirLink's AWDL base in `AirPort_RTW89` v0.8.0 PRs #25/#27/#28):**
  - Admits already-received unicast IPv6 AWDL frames even when `tx_paused` is set during multichannel leave; accepts sparse/mixed `SET 129` social channel sequences; enables multichannel AWDL on 2.4 GHz ch-6 APs (`home = true` when idle, follows peers to 5 GHz ch 149/44) and tracks peers heard on the AP's own social channel (`ap_peer_ch`).
  - Accepts both `VIRTUAL_IF_CREATE`/`DELETE` version `0` (`26.7.3`) and `1` (`26.7.1`), accepts inline WPA2 associate passphrase (`kHostCipherPassphrase = 10`), refreshes `OwlySoftwareAWDL*`/`OwlyMC*`/`OwlyNativeTX*` ioreg properties on `SET 117`/`SET 151`, logs refused sync template TLVs, and adds `OwlyEB1FrontendUUIDExpected/Actual/Match/ABIFallback` + bounded `__TEXT` ABI fallback (`RTW89 Front API = 11`) in `RTLAirBridge.kext`.

## Live Hardware Demo (v1.0.0)

[![RTLAirLink v1.0.0 Live Hardware Demo](https://raw.githubusercontent.com/xnpty/RTLAirLink/main/docs/media/demo-v1.0.0.gif)](https://raw.githubusercontent.com/xnpty/RTLAirLink/main/docs/media/demo-v1.0.0.mp4)

*Unedited 30-second live capture on macOS Tahoe 26.7.1 (`25G241`) + Realtek RTL8852BE: System Information (`RTLAirLink 1.0.0`, `802.11 a/b/g/n/ac/ax`, `Wake On Wireless`, `AirDrop`, `Auto Unlock`), 269 MB AirDrop, 5 GHz WPA3 Personal Hotspot, and Continuity Camera.* — [Download / watch 720p 30 fps MP4 (H.264, 2.0 MB)](https://raw.githubusercontent.com/xnpty/RTLAirLink/main/docs/media/demo-v1.0.0.mp4)

## Highlights Carried from v1.0.0

- **Zero-DELBA Dot-Slot (`.`) TX Discipline & 7-Part AirDrop Hardening:**
  - Fixed dot-slot (`.`) unicast TX bleedover in `shared_slot_open()` (`owly_native_link.c`) so stale tail ACKs from an ending open slot can no longer reopen TX into an off-channel `.` slot — eliminating peer `DELBA`, `device_done=0` losses, and QUIC blackholes on partial-slot AC routers (jumping from `4.15–13.98 MB/s` to **`60.14–60.84 MB/s`** with **`0` PTO · `0` DELBA · `0` blackhole**).
  - Hardened per-peer `HE → VHT80` fallback (`owly_awdl_peer.inc`), added cheap TXBD reclamation before RPQ drain (`pci.c` + `rtw89_glue.c`, cutting TX ring stalls `11×`), raised transfer scan holdoff to `15 s` (`owly_native_scan_policy.h`), debounced AP channel-width beacon updates to 3 consecutive beacons (`rtw89_mlme.c`), and moved `_owlyRxGateLock` to low-overhead `IOSimpleLock`.
- **Reliable 5 GHz WPA3 Instant Hotspot & Built-In Continuity Engine (`RTLAirBridge.kext`):**
  - Detects Apple Personal Hotspot (`bi=100/300`, Apple vendor IE / local BSSID), clears BSS color 0 cleanly in PHY hardware (`phy.c`), and completes WPA3-SAE + PMF handshake in `~480 ms` on the first try — even when the iPhone is not on `Settings → Personal Hotspot`.
  - Integrates a **14-rule standard Bluetooth 5.0 `bluetoothd` HCI & host-RPA Filter Accept List patch** (`OwlyBT5Patch`, opt-out `-rtlaibt5off`) unlocking reliable NearbyInfo, Instant Hotspot, Handoff, Universal Clipboard, Continuity Camera, and Sidecar on third-party BT 5.0 controllers without Broadcom VSCs.
  - Integrates a **`wifip2pd` D2D AAAA guard** (`OwlyP2PDNSPatch`, opt-out `-rtlaip2pdnsoff`) preventing back-to-back Mac → iPhone AirDrop v2 45-second stalls when transient `_companion-link` closes while `_asquic` is active.
- **Verified S3 Sleep & Wake + Idle Power Save + Cross-Band BT Coex:**
  - Fixed `RTLAirLinkFront::opSetLink()` to drive `IO80211Interface::setLinkState()` before refreshing link speed so `KEV_DL_LINK_ON` is always delivered on S3 wake.
  - Clears stale pre-sleep scan state on wake (`nativePowerChanged()`), probes the last associated channel first (`150 ms` rejoin), restores Continuity/Tethering within `~2 s`, wires `APPLE80211_IOC_POWERSAVE` (`-rtw89nops` opt-out) for idle single-VIF LPS, and switches to 5 GHz FDD BT coexistence (`BTC_WLINK_V0_5G`) when a 2.4 GHz station visits 5 GHz AWDL.
- **Zero-Allocation AWDL RX Fast Path, RX HE (`GET 570`) & Safe 128-MPDU RX BlockAck (`EID 159`):**
  - Eliminated `40,000+/s` `kzalloc`/`kfree` allocations on the AWDL receive worker (`rtw89_mlme_get_rx_channel_status()`), cut hot-path RX mutex traffic by `33%`, and tightened RX BlockAck hole recovery (`32 ms → 16 ms`).
  - Exposes 40-byte `APPLE80211_IOC_HE_CAPABILITY` (`570`) to `wifip2pd`, decodes HE IEs in peer TLV 17, and negotiates IEEE 802.11ax ADDBA Extension (`EID 159`) up to hardware-safe `128 MPDU` with static BA CAM verification and 8-timeout hole fallback to `64 MPDU`.
- **High-Throughput Multichannel AWDL (`0x7F7F`), Mesh Roaming (`802.11k/v/r`) & Cold-Boot Polish:**
  - Upgraded busy multichannel AWDL to a contiguous two-burst 14-slot schedule (`0x7F7F`, `87.5%` airtime, `458 ms` bursts, `4` switches/s), added AWDL TX telemetry into `rtwdev->stats` for PCIe interrupt mitigation & firmware throughput offload, fixed cold-boot `wifip2pd` suspend/event-pipe races (`SET 217`), added instant boot-time 802.11d country adoption (`rtw89_country_vote.hpp`), and implemented full Over-the-Air **802.11k / 802.11v / 802.11r** (`FT-PSK` & `FT-SAE`) Mesh roaming keeping `en1` UP across AP handoffs (`-rtw89noroam` opt-out).

## Highlights Carried from v0.5.1 & v0.5.0

- **Full Native Wi-Fi Security & Enterprise Wi-Fi (`802.1X`):** Native support for Open, WPA2-Personal, WPA3-Personal (SAE + PMF), and **full Enterprise Wi-Fi (`WPA/WPA2-Enterprise`, `802.1X` / `SHA-256 802.1X`, macOS `eapolclient` EAP-PEAP / EAP-TLS / EAP-TTLS / eduroam / corporate RADIUS)**.
- **Strict 5 GHz Regulatory Compliance (`TR`, `IL`, `JP`, ETSI/CEPT — [#1](https://github.com/xnpty/RTLAirLink/issues/1)):** Dynamically disables ch 144 and U-NII-3 where disallowed and operates 5 GHz AWDL strictly on ch 44 (`5220 MHz`, 80 MHz) in ETSI/TR/JP/IL domains.
- **Native 802.11ax HE-SU AWDL AirDrop & HTTP/3 QUIC `180 µs` Micro-Coalescing:** Boots directly into 5 GHz 80 MHz 2×2 HE-SU (`MCS 0–11`, up to `1,200.9 Mbps` PHY) with `AC_BE` 4 ms TXOP burst, `2.997 / 3.000` A-MSDU packing, chip-aware FIFO limits (`4,900 B` on `192 KB` small-FIFO chips, up to `7,800 B` on large-FIFO chips), `500 ms` ADDBA timeout recovery, and `rtlairlinkctl` runtime controls.

## Live Benchmarks (RTL8852BE ↔ iPhone 13, macOS Tahoe 26.7.1 / `25G241`)

*Tested in a real-world crowded RF environment with ~10–20 nearby 5 GHz routers and numerous 2.4 GHz APs — not an isolated lab setup.*

| Test | v0.4.0 (VHT80) | **v1.0.0 (Standalone 802.11ax HE-SU)** |
| --- | --- | --- |
| AirDrop Mac → iPhone (HTTP/3 QUIC, AX router) | ~24–49 MB/s e2e | **65.40 MB/s e2e / 76.2 MB/s wire** (`0 / 192,070` lost, `0` PTO) |
| AirDrop Mac → iPhone (HTTP/3 QUIC, AC router) | — | **60.14 – 60.84 MB/s e2e** (`0` PTO, `0` blackhole, `0` DELBA, `2.997/3` A-MSDU) |
| AirDrop Mac → iPhone (HTTP/1.1 TCP) | ~49–55 MB/s e2e | **62.69 MB/s e2e / 73.1 MB/s wire** (`1 / 196,329` lost, `99.96%` 3-sub A-MSDU) |
| AirDrop Mac → iPhone (HTTP/3 QUIC, routerless P2P) | — | **51.44 – 61.34 MB/s e2e** (`0` PTO, `0` DELBA, `RTT 8 ms`) |
| AirDrop iPhone → Mac (HTTP/3 QUIC, router & routerless) | 49.8 MB/s e2e | **42.90 – 61.06 MB/s e2e** (`0` `Ierrs`, `0` out-of-order, `0` PTO) |
| Instant Hotspot (5 GHz WPA3 SAE/PMF) | — | **Connects in `~482 ms` on first try** (even outside iPhone Hotspot settings) |
| S3 Sleep / Wake | — | **Verified working** (clean wake + fast reconnect + Continuity recovery in `~2 s`) |
| iPhone Mirroring (auto-RTG via `rtlairlink-rtgd`) | Smooth 60 fps | **Smooth 60 fps** (`shared_slots=0xffff` 16/16; optional [Mirra](https://github.com/eiyuumiru/Mirra) UI enabler) |

## Supported Realtek PCIe Cards

**RTL8852BE** (Wi-Fi 6) is tested and verified on real hardware. **RTL8852BTE** (`10ec:b520`) and **RTL8852CE** (`10ec:c852`) now have the complete 11-gate native AX HE-SU AWDL, RX/TX BlockAck, CAM, and Continuity stack unlocked and welcome community hardware testing:

- **RTL8852BE** (`10ec:b852`, `10ec:b85b`): **Tested & Verified** end-to-end on macOS Tahoe 26.7.1 (`25G241`) — Wi-Fi 6, HE-SU AirDrop, 5 GHz WPA3 Instant Hotspot, S3 Sleep/Wake, and Apple Continuity.
- **RTL8852BTE** (`10ec:b520`) & **RTL8852CE** (`10ec:c852`): **Full Wi-Fi + Native AX HE-SU AWDL Unlocked — Testers Wanted** (please test and share `sudo rtlairlinkctl status` / `log` and AirDrop results via GitHub Issues!).
- **RTL8922AE** (`10ec:8922`, `10ec:892b`): **Community Verified** (`802.11ax` up to `1,200 Mbps` MCS 11 on 5 GHz 80 MHz; BT stable 2+ days on `v1.1.0`; 6 GHz listen-only; BE-gen AWDL not yet unlocked — [#7](https://github.com/xnpty/RTLAirLink/issues/7)).
- **RTL8851BE** (`10ec:b851`), **RTL8852AE** (`10ec:8852`, `10ec:a85a`), **RTL8922DE** (`10ec:892d`, `10ec:882d`, `10ec:895d`): **Driver & firmware bundled — untested on real hardware**.

[Verification details](STATUS.md) · [Installation guide](INSTALL.md) · [Hướng dẫn tiếng Việt](../README_VI.md)
