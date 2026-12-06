# RTLAirLink modifications

## 2026-12-06 (v1.0.0 — Standalone Final Release)

- **Zero-DELBA AWDL dot-slot (`.`) TX gating & 7-part AirDrop throughput hardening (`owly_native_link.c`, `owly_awdl_peer.inc`, `pci.c`, `rtw89_glue.c`, `owly_native_scan_policy.h`, `rtw89_mlme.c`, `RTLAirLink*`):**
  - Fixed `shared_slot_open()` in `owly_native_link.c` so `.` (`0`) infra/off-channel slots no longer falsely reopen unicast TX on stale tail ACKs from the preceding open slot (`slot_elapsed_us >= 4096`, `now - last_data_rx_us <= slot_elapsed_us - 4096`, `<= 4096`, and 3 TU exit guard) — eliminating peer `DELBA`, `device_done=0` bursts, and QUIC blackholes on partial-slot routers (lifting AC-router Mac → iPhone AirDrop from `4.15–13.98 MB/s` to **`60.14–60.84 MB/s`** with **`0` PTO · `0` DELBA · `0` blackhole**).
  - Hardened `HE → VHT80` auto-fallback (`owly_awdl_peer.inc`): ignores `!acked` while `owly_awdl_away()`, requires `32` failures spanning `>= 80 ms` for hard fallback, fast-verifies `HE-SU` on `reports >= 2 && mcs >= 6 && tx_acks >= 32`, and tunes 2-subframe A-MSDU hysteresis to `550 Mbps`.
  - Added cheap `rtw89_pci_reclaim_txbd()` when `bd_cnt <= 16` (`third_party/rtw89/pci.c`), single-packet NAPI TX wake (`owly_tx_reclaimed_cnt >= 1`), and no-TX reclaim skipping in `owly_sync_work_run()` (`rtw89_glue.c`) — cutting `OwlyNativeTXRingStalls` by 11×.
  - Raised `OWLY_NATIVE_DATA_HOLD_US` (`5 s → 15 s`) in `owly_native_scan_policy.h` so background scans never interrupt active transfers (`RTW89ScansHeldBusy`).
  - Debounced AP beacon channel-width/center changes to 3 consecutive matching beacons (`rtw89_mlme.c`, bypassing `beacon_hash` early-return while mismatch > 0) to prevent spurious disconnects (`0` rejoins, `0` beacon updates).
  - Switched `_owlyRxGateLock` (`RTLAirLink.hpp`/`.cpp`/`RTLAirLinkNative.cpp`) from `IOLock *` to low-overhead `IOSimpleLock *` and trimmed verbose `owly_mi_describe()` `svc[]` hex dumps.
- **Reliable 5 GHz WPA3 Instant Hotspot & BSS Color 0 PHY fix (`rtw89_mlme.c`, `third_party/rtw89/phy.c`):**
  - Added Apple Personal Hotspot detection (`bi=100/300`, Apple vendor IE / locally administered BSSID) using 802.11ac for reliable WPA3-SAE + PMF key handshake even when iPhone is outside `Settings → Personal Hotspot` (verified connecting in `~482 ms` on first try), plus short-lived no-HE AP memory and WPA2/SAE fallback hardening.
  - Updated `rtw89_phy_set_bss_color()` (`third_party/rtw89/phy.c`) to explicitly clear hardware `bss_clr_vld` / `B_BSS_CLR_MAP_TGT` when HE BSS color is disabled or 0.
- **Built-in Bluetooth 5.0 14-rule Continuity patch & `wifip2pd` D2D AAAA guard (`Bridge-Source` — `RTLAirBridge.kext`):**
  - Added `OwlyBT5Patch.hpp` (`-rtlaibt5off` opt-out): routes `_cs_validate_page` for `/usr/sbin/bluetoothd` to enable standard BT 5.0 HCI extended advertising/scanning (with hardware duplicate filter off and strict `0x2036→0x2037→0x2038→0x2035→0x2039` RPA programming) plus Rules 10–14 bridging host-resolved peer RPAs into the controller Filter Accept List (`0x2011`/`0x2012`) for third-party BT 5.0 controllers without Broadcom VSCs.
  - Added `OwlyP2PDNSPatch.hpp` (`-rtlaip2pdnsoff` opt-out): prevents un-refcounted D2D peer AAAA removal in `/usr/libexec/wifip2pd` when transient `_companion-link._tcp` closes while `_asquic._udp` is active, eliminating 45 s back-to-back AirDrop v2 stalls.
- **S3 Sleep/Wake link-up delivery (`RTLAirLinkFront.cpp`), fast reconnect, idle power save, & cross-band BT coexistence:**
  - Fixed `RTLAirLinkFront::opSetLink()` to drive `IO80211Interface::setLinkState()` before refreshing link speed so `IO80211Interface::inputEvent()` never drops `KEV_DL_LINK_ON` after S3 wake.
  - Resets stale pre-sleep scan state in `RTLAirLink::nativePowerChanged()` on S3 resume, lowers initial rejoin delay (`500 ms → 150 ms`), and probes the last associated frequency first (`~100 ms`) before falling back to a full multi-band scan.
  - Wires `APPLE80211_IOC_POWERSAVE` to `rtw89_glue_set_powersave()` (`BSS_CHANGED_PS`, opt-out via `-rtw89nops`), keeping LPS off whenever AWDL is active, and switches PTA/antenna to 5 GHz FDD (`BTC_WLINK_V0_5G`) when a 2.4 GHz station visits 5 GHz multichannel AWDL (`third_party/rtw89/coex.c`).
- **Zero-allocation AWDL RX fast path, AWDL RX HE (`GET 570`) & Safe 128-MPDU RX BlockAck (`EID 159`):**
  - Added `rtw89_mlme_get_rx_channel_status()` (`rtw89_mlme.c`, `rtw89_glue.c`), eliminating `40,000+/s` `kzalloc`/`kfree` heap allocations on the AWDL RX hot path, plus atomic fast-path guard in `RTLAirLinkFront::owlyFinishDeferredStop()` (`-33%` mutex traffic) and `16 ms` RX BA hole recovery (`2 ms` active sweep).
  - Implemented 40-byte `APPLE80211_IOC_HE_CAPABILITY` (`570`), peer TLV 17 HE Capabilities IE (`EID 255 / Ext 35`) decoding, IEEE 802.11ax ADDBA Extension IE (`EID 159`) up to hardware-safe `128 MPDU` with static BA CAM verification and 8-timeout hole fallback to `64 MPDU`.
- **AWDL TX traffic telemetry, 14-slot multichannel AWDL (`0x7F7F`), cold-boot `wifip2pd` suspend fix, fast boot country adoption, & Mesh Roaming (`802.11k/v/r`):**
  - Accumulated AWDL unicast TX stats into `rtwdev->stats` / `rtwvif->stats` (`third_party/rtw89/core.c`) for PCIe interrupt mitigation, firmware throughput offload, CFO tracking, and BT coex even in routerless P2P mode.
  - Upgraded multichannel AWDL (`owly_awdl_mc.h`) to contiguous two-burst 14-slot (`0x7F7F`, `87.5%` airtime, `458 ms` bursts, `4` switches/s) with 5 GHz-first social selection.
  - Tracked `SET 217` (`APPLE80211_IOC_AWDL_OPER_MODE`) and event-pipe readiness (`RTLAirLinkFront` + `RTLAirBridge`), added `rtw89_country_vote.hpp` instant boot 802.11d country adoption, quieted idle kernel log spam, and added full **802.11k / 802.11v / 802.11r** (`FT-PSK` & `FT-SAE`) Over-the-Air Mesh roaming with seamless BSD `en1` link continuity (`-rtw89noroam` opt-out).

## 2026-12-04 (v0.5.1)

- **Strict 5 GHz regulatory compliance for Turkey (`TR`), ETSI/Europe, Japan (`JP`), and Israel (`IL`) (Issue #1):**
  - Dynamically disables **channel 144 (`5720 MHz`)** and **U-NII-3 (`5745–5825 MHz`, ch 149–165)** in `TR` and `IL` (and U-NII-3 in `JP`, plus ch 144 across ETSI/CEPT domains) synchronously on every country transition (`airportd`, AP 802.11d Country IE, or card EEPROM), so restricted channels are excluded from scanning, supported-channel lists, association, and AWDL.
  - Restricts 5 GHz AWDL off **channel 149 (`5745 MHz`)** in `TR`, `JP`, `IL`, and ETSI/CEPT regions so AWDL strictly operates on **channel 44 (`5220 MHz`, 80 MHz U-NII-1)** and **channel 6 (`2437 MHz`)**, matching Apple's native ETSI AWDL behavior.
  - Immediately evacuates standalone/multichannel AWDL off a disallowed channel on country switches and preserves pure single-channel SCC on **channel 44** when associated to a ch 44 AP in regions where ch 149 is disallowed.

## 2026-12-03 (v0.5.0)

- **Native 802.11ax HE-SU AWDL TX (`up to 65.4 MB/s e2e / 76.2 MB/s wire`):** Enabled 802.11ax HE-SU (`MCS 0–11`, up to `1,200.9 Mbps` PHY on 5 GHz 80 MHz 2×2) by default at boot for AWDL peers, with automatic `AC_BE` TXOP burst (`aifs=2 cw=7..63 txop=4096us`) while an HE peer is active and clean EDCA restoration on idle.
- **Automatic per-peer HE (ax) → VHT80 (ac) fallback:** Added per-peer HE-SU verification (`HE-SU verified`) and automatic fallback to full `VHT80` (`802.11ac`, `866.7 Mbps`) when talking to 802.11ac-only Apple peers, with full isolation between simultaneous Wi-Fi 6 and Wi-Fi 5 peers.
- **HTTP/3 QUIC micro-coalescing (`180 µs`, default ON):** Added a `thread_call`-backed microsecond TX coalescer (`owly_link_should_coalesce`) that packs single-packet userspace QUIC bursts into full 3-subframe A-MSDUs (`2.984–2.999` subframes/MPDU) while immediately bypassing small ACKs/control (`< 1024 B`), multicast, multi-peer, and aged frames — lifting HTTP/3 QUIC AirDrop from ~`24.5 MB/s` to **`65.40 MB/s` end-to-end (`76.2 MB/s` wire, `0 / 192,070` lost)**.
- **Chip-aware A-MSDU limit & TXBD DMA wedge fix:** Capped automatic A-MSDU size against `rtwdev->chip->max_amsdu_limit` (`4,900 B` / 3 subframes on small-FIFO `192 KB` chips; auto-scales up to `7,800 B` / 5 subframes on large-FIFO chips), added a 16-slot TXBD reserve for concurrent `en1` traffic, tighter `small_fifo` burst/doorbell pacing, and mandatory doorbell flush before every TXBD reclaim.
- **Fast ADDBA timeout recovery & runtime controls:** Split TX ADDBA cooldown into `500 ms` on timeout vs `5 s` on explicit peer decline, added `rtlairlinkctl awdl-he`, `awdl-amsdu`, `awdl-txop`, and `awdl-coalesce` controls, and exposed lock-free A-MSDU / coalescing / ring-stall telemetry in `ioreg`.

## 2026-11-25 (v0.4.0)

- **Symmetric ~59.2 MB/s wire AirDrop pipeline:** Fixed the TX timestamp lock race (`owly_link_lock`), expanded the native AWDL TX queue to 4096 frames, added proactive PCI TXBD/RPP reclamation, lock-free TX status accounting, 256-MPDU burst draining with batched doorbells, coalesced TX wakeups, and adaptive bidirectional 3-subframe A-MSDU (`4900 B` max MPDU).
- **AWDL RTG Peer Cache & iPhone Mirroring (`rtlairlink-rtgd`):** Implemented `APPLE80211_IOC_PEER_CACHE_MAXIMUM_SIZE (130)`, `APPLE80211_IOC_PEER_CACHE_CONTROL (143)`, and expedited async `reportDataPathEvents(0x33)` in `RTLAirLinkFront` (`OwlyNativePeerDataRevision = 8`). Added `Source-Build/tools/rtlairlink_rtgd.c` (`rtlairlink-rtgd`) to automatically toggle AWDL Real-Time Guided (`MPRemoteCamera`, `0x40`, `shared_slots=0xffff`) while `iPhone Mirroring` is connected over `awdl0`.
- **Radio & standalone stability:** Added standalone 5 GHz VHT80 bringup and `SET 120` `ENXIO` race fix, VN 5 GHz regulatory TX power override, standalone BTC coexistence fix, active-RX slot continuation, Port 0 CAM shadow protection for RX BlockAck, RX DMA sync/ring + BA hole timeout tuning, UMI `0x45` reporting, mid-transfer background scan deferral, multichannel `ch149 ↔ ch6` ping-pong fix, and disabled broken HW RTS on AWDL NoDS/AD_HOC peers.
- **All-in-one v0.4.0 release packaging & installer:** Updated `build.py`, `tools/install_efi.py`, `tools/install-rtgd.sh`, and `tools/install-bootstrap.sh.in` to bundle Tahoe-verified macOS support kexts and `ocvalidate` inside the release archive, support one-command piped Terminal install, install/replace required kexts cleanly with rollback backups, enforce exact OpenCore load order and `boot-args`, and optionally set up `rtlairlink-rtgd`.

## 2026-11-23 (v0.3.0)

- Added VHT 80 MHz / 2SS / SGI / LDPC + 64 KB RX A-MPDU capability negotiation (`GET 154` HT + `GET 214` VHT -> TLV 17, 80 MHz opclass 128 channel sequence), hardware TX A-MPDU via QoS Data (`0x88`) + TID 0 ADDBA Request/Response negotiation, high-index Address CAM placement for auxiliary AWDL VIF, NAPI RPQ budget reservation, and `rtlairlinkctl awdl-turbo` / `awdl-rssi` runtime toggles.

## 2026-11-21 (v0.2.0)

- Consolidated standalone driver, frontend, and bridge under unified `RTLAirLink` bundle IDs, build-time bridge UUID binding, and OpenCore EFI installer.

Earlier 2026-11-15 modification records remain in the v0.1.0 source revision. [Open-source references](CREDITS.md)
