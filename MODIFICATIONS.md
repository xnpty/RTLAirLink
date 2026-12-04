# RTLAirLink modifications

## 2026-12-04 (v0.5.1)

- **Strict 5 GHz regulatory compliance for Turkey (`TR`), ETSI/Europe, Japan (`JP`), and Israel (`IL`) (Issue #1):**
  - Dynamically disables **channel 144 (`5720 MHz`)** and **U-NII-3 (`5745–5825 MHz`, ch 149–165)** in `TR` and `IL` (and U-NII-3 in `JP`, plus ch 144 across ETSI/CEPT domains) synchronously on every country transition (`airportd`, AP 802.11d Country IE, or card EEPROM), so restricted channels are excluded from scanning, supported-channel lists, association, and AWDL.
  - Restricts 5 GHz AWDL off **channel 149 (`5745 MHz`)** in `TR`, `JP`, `IL`, and ETSI/CEPT regions so AWDL strictly operates on **channel 44 (`5220 MHz`, 80 MHz U-NII-1)** and **channel 6 (`2437 MHz`)**, matching Apple's native ETSI AWDL behavior.
  - Immediately evacuates standalone/multichannel AWDL off a disallowed channel on country switches and preserves pure single-channel SCC on **channel 44** when associated to a ch 44 AP in regions where ch 149 is disallowed.

## 2026-12-03 (v0.5.0)

- **Native 802.11ax HE-SU AWDL TX (`up to 65.4 MB/s e2e / 76.2 MB/s wire`):** Enabled 802.11ax HE-SU (`MCS 0–11`, up to `1,200.9 Mbps` PHY on 5 GHz 80 MHz 2×2) by default at boot for AWDL peers, with automatic `AC_BE` TXOP burst (`aifs=2 cw=7..63 txop=4096us`) while an HE peer is active and clean EDCA restoration on idle.
- **Automatic per-peer HE (ax) → VHT80 (ac) fallback:** Added per-peer HE-SU verification (`HE-SU verified`) and automatic fallback to full `VHT80` (`802.11ac`, `866.7 Mbps`) when talking to 802.11ac-only Apple peers (triggered on firmware RA collapse to legacy OFDM / bottom MCS or sustained un-ACKed HE frames over `>= 150 ms` at good RSSI, with immunity to short AW hops and weak signal, and full isolation between simultaneous Wi-Fi 6 and Wi-Fi 5 peers).
- **HTTP/3 QUIC micro-coalescing (`180 µs`, default ON):** Added a `thread_call`-backed microsecond TX coalescer (`owly_link_should_coalesce`) that packs single-packet userspace QUIC bursts into full 3-subframe A-MSDUs (`2.984–2.999` subframes/MPDU) while immediately bypassing small ACKs/control (`< 1024 B`), multicast, multi-peer, and aged frames — lifting HTTP/3 QUIC AirDrop from ~`24.5 MB/s` to **`65.40 MB/s` end-to-end (`76.2 MB/s` wire, `0 / 192,070` lost)**.
- **Chip-aware A-MSDU limit & TXBD DMA wedge fix:** Capped automatic A-MSDU size against `rtwdev->chip->max_amsdu_limit` (`4,900 B` / 3 subframes on small-FIFO `192 KB` `RTL8852BE`; auto-scales up to `7,800 B` / 5 subframes on large-FIFO chips), added a 16-slot TXBD reserve for concurrent `en1` traffic, tighter `small_fifo` burst/doorbell pacing, and mandatory doorbell flush before every TXBD reclaim (including `-ENOSPC`).
- **Fast ADDBA timeout recovery & runtime controls:** Split TX ADDBA cooldown into `500 ms` on timeout vs `5 s` on explicit peer decline, capped `win=128` ADDBA Ext IE probe to `try=1` before falling back to standard 33-byte `64-MPDU`, added `rtlairlinkctl awdl-he`, `awdl-amsdu`, `awdl-txop`, and `awdl-coalesce` controls, and exposed lock-free A-MSDU / coalescing / ring-stall telemetry in `ioreg`.

## 2026-11-25 (v0.4.0)

- **Symmetric ~59.2 MB/s wire AirDrop pipeline:** Fixed the TX timestamp lock race (`owly_link_lock`) that triggered backward-clock peer wipes during bursts, expanded the native AWDL TX queue to 4096 frames, added proactive PCI TXBD/RPP reclamation, lock-free TX status accounting, 256-MPDU burst draining with batched doorbells, coalesced TX wakeups, and adaptive bidirectional 3-subframe A-MSDU (`4900 B` max MPDU) with initial-ACK verification and rate-aware fallback.
- **AWDL RTG Peer Cache & iPhone Mirroring (`rtlairlink-rtgd`):** Implemented `APPLE80211_IOC_PEER_CACHE_MAXIMUM_SIZE (130)`, `APPLE80211_IOC_PEER_CACHE_CONTROL (143)` (`ADD_IND=1` / `DELETE_IND=3`), and expedited async `reportDataPathEvents(0x33)` in `RTLAirLinkFront` (`OwlyNativePeerDataRevision = 8`). Added `Source-Build/tools/rtlairlink_rtgd.c` (`rtlairlink-rtgd`) to automatically toggle AWDL Real-Time Guided (`MPRemoteCamera`, `0x40`, `shared_slots=0xffff`) while `iPhone Mirroring` is connected over `awdl0`.
- **Radio & standalone stability:** Added standalone 5 GHz VHT80 bringup and `SET 120` `ENXIO` race fix, VN 5 GHz regulatory TX power override, standalone BTC coexistence fix, active-RX slot continuation, Port 0 CAM shadow protection for RX BlockAck, RX DMA sync/ring + BA hole timeout tuning, UMI `0x45` reporting, mid-transfer background scan deferral, multichannel `ch149 ↔ ch6` ping-pong fix, and disabled broken HW RTS on AWDL NoDS/AD_HOC peers.
- **All-in-one v0.4.0 release packaging & installer:** Updated `build.py`, `tools/install_efi.py`, `tools/install-rtgd.sh`, and `tools/install-bootstrap.sh.in` to bundle Tahoe-verified companion kexts and `ocvalidate` inside the release archive, support one-command piped Terminal install, install/replace required kexts cleanly with rollback backups, enforce exact OpenCore load order and `boot-args`, and optionally set up `rtlairlink-rtgd`.

## 2026-11-23 (v0.3.0)

- Added VHT 80 MHz / 2SS / SGI / LDPC + 64 KB RX A-MPDU capability negotiation (`GET 154` HT + `GET 214` VHT -> TLV 17, 80 MHz opclass 128 channel sequence), hardware TX A-MPDU via QoS Data (`0x88`) + TID 0 ADDBA Request/Response negotiation, high-index Address CAM placement for RTL8852B auxiliary AWDL VIF, NAPI RPQ budget reservation, and `rtlairlinkctl awdl-turbo` / `awdl-rssi` runtime toggles.

## 2026-11-21 (v0.2.0)

- Consolidated driver, frontend, and bridge under unified `RTLAirLink` bundle IDs, build-time bridge UUID binding, and OpenCore EFI installer.

Earlier 2026-11-15 modification records remain in the v0.1.0 source revision. [Source attribution](CREDITS.md)
