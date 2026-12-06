# RTLAirLink

**Standalone native Wi-Fi 6/6E/7 (`rtw89`, Personal & Enterprise 802.1X) & full Apple Continuity driver suite for Realtek PCIe Wi-Fi on macOS Tahoe (`x86_64`) — delivering the complete real-Mac wireless experience: 65+ MB/s native 802.11ax AirDrop, 5 GHz WPA3 Instant Hotspot, S3 Sleep/Wake, Mesh Roaming, and every Apple Continuity feature out of the box.**

**RTLAirLink is a completely independent, standalone macOS driver suite** (`RTLAirLink.kext` + `RTLAirBridge.kext` + `rtlairlinkctl` + `rtlairlink-rtgd`) — **not** an auxiliary, companion, or add-on kext to any other macOS Wi-Fi driver. Built from the ground up with our own native macOS AWDL radio, 802.11ax HE-SU data path, hardware A-MPDU / A-MSDU aggregation, 802.11k/v/r Mesh roaming, S3 power management, Bluetooth 5.0 Continuity HCI bridge, and peer-sync engine, it brings **every native Apple wireless feature** (**Wi-Fi 6, AirDrop, Instant Hotspot, Handoff, Universal Clipboard, Continuity Camera, Sidecar, Auto Unlock, Location Services, and 60 fps iPhone Mirroring**) to Realtek PCIe Wi-Fi cards on Intel & AMD Hackintosh systems.

While **RTL8852BE** is fully verified end-to-end on real hardware, RTLAirLink is **not limited to RTL8852BE**: it ships drivers and firmware for the entire Realtek PCIe `rtw89` family (`RTL8852BE`, `RTL8852BTE`, `RTL8852CE`, `RTL8851BE`, `RTL8852AE`, `RTL8922AE`, `RTL8922DE`). Other models still need real-hardware community testing.

**Research, architecture, and implementation by Anh Tài (`xnpty`) — RTLAirLink / Owly.**

[![Support on Ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/taingo) · [Discord](https://discord.com/users/856029147750858793) · [Tiếng Việt](README_VI.md)

---

## Live Hardware Proof Demo (v1.0.0)

Click the preview below to watch the unedited 30-second live recording on **macOS Tahoe 26.7.1 (`25G241`) + Realtek RTL8852BE (`RTLAirLink 1.0.0`)** demonstrating **System Information (`802.11 a/b/g/n/ac/ax`, `Wake On Wireless`, `AirDrop`, `Auto Unlock`)**, **269 MB AirDrop**, **5 GHz WPA3 Personal Hotspot**, and **Continuity Camera** in Apple Notes:

[![Watch RTLAirLink v1.0.0 Live Hardware Demo](docs/media/demo-v1.0.0-preview.jpg)](https://github.com/xnpty/RTLAirLink/blob/main/docs/media/demo-v1.0.0.mp4)

[Watch on GitHub](docs/media/demo-v1.0.0.mp4) · [Direct MP4 stream (720p H.264, 4.9 MB)](https://raw.githubusercontent.com/xnpty/RTLAirLink/main/docs/media/demo-v1.0.0.mp4)

---

## Real-World Performance (v1.0.0)

Measured on real hardware (**Realtek RTL8852BE ↔ iPhone 13**, macOS Tahoe 26.7.1 / `25G241`, `awdl0`):

| Workload | Throughput (End-to-End / Wire) | Link & Reliability Details |
| --- | --- | --- |
| **AirDrop Mac → iPhone (HTTP/3 QUIC, AX router)** | **`65.40 MB/s`** e2e · **`76.2 MB/s`** wire (`4.12 s`) | 802.11ax HE-SU up to `1,200.9 Mbps` (MCS 11) · **`0 / 192,070` lost** · `0` PTO |
| **AirDrop Mac → iPhone (HTTP/3 QUIC, AC router)** | **`60.14 – 60.84 MB/s`** e2e (`3.89 s` outbound) | **`0` PTO · `0` blackhole · `0` DELBA** · `2.997 / 3.000` A-MSDU |
| **AirDrop Mac → iPhone (HTTP/1.1 TCP)** | **`62.69 MB/s`** e2e · **`73.1 MB/s`** wire (`4.29 s`) | `99.96%` 3-subframe A-MSDU (`2.999`/MPDU) · **`1 / 196,329` lost** |
| **AirDrop Mac → iPhone (Routerless P2P)** | **`51.44 – 61.34 MB/s`** e2e (`58.6+ MB/s` wire) | Standalone peer-to-peer (no router) · **`0` PTO · `0` DELBA** · `RTT 8 ms` |
| **AirDrop iPhone → Mac (Router & Routerless)** | **`42.90 – 61.06 MB/s`** e2e (`49.9 – 70.6 MB/s` wire) | **`0` `Ierrs`** · `0` out-of-order · `0` PTO |
| **Instant Hotspot (5 GHz WPA3 SAE/PMF)** | **Connects in `~480 ms`** | Works directly from macOS Wi-Fi menu even outside iPhone Personal Hotspot settings |
| **S3 Sleep & Wake** | **Full S3 Sleep / Wake working** | Clean `KEV_DL_LINK_ON` + fast `150 ms` reconnect + Continuity recovery in `~2 s` |
| **iPhone Mirroring** | **Smooth 60 fps** | Auto-RTG locks `16/16` AWDL slots (`0xffff`) via `rtlairlink-rtgd` |

## Complete Apple Wireless & Continuity Feature Set (v1.0.0)

- **100% Standalone Native Wi-Fi & Full Enterprise Wi-Fi Support:** Replaces third-party workarounds with native macOS `en1` + `awdl0` interfaces — System Settings, Control Center Wi-Fi menu, Location Services, **Open / WPA2-Personal / WPA3-Personal (SAE + PMF)**, **full Enterprise Wi-Fi (802.1X / WPA2-Enterprise / SHA-256 802.1X via macOS native `eapolclient`: PEAP, EAP-TLS, EAP-TTLS, eduroam, corporate RADIUS)**, 802.11ax/ac/n, strict regional 5 GHz regulatory compliance (`TR`, `IL`, `JP`, ETSI/CEPT, FCC/APAC), and instant boot-time 802.11d country adoption.
- **Native 802.11ax HE-SU AirDrop & Zero-DELBA Slot Discipline:** Boots directly into 5 GHz 80 MHz 2×2 HE-SU (`MCS 0–11`, up to `1,200.9 Mbps` PHY) with automatic `AC_BE` 4 ms TXOP burst (`HE EDCA`), HTTP/3 QUIC `180 µs` micro-coalescing (`2.997 / 3.000` A-MSDU packing), strict dot-slot (`.`) TX gating (eliminating peer `DELBA` and QUIC blackholes on partial-slot routers), zero-allocation AWDL RX fast path, `GET 570` HE capability + hardware-safe 128-MPDU RX BlockAck (`EID 159`), and automatic per-peer **HE (Wi-Fi 6) → VHT80 (Wi-Fi 5)** fallback for older Apple devices.
- **Built-In Continuity Engine (`RTLAirBridge.kext`):** Ships our integrated standard **Bluetooth 5.0 14-rule `bluetoothd` HCI & host-RPA Filter Accept List bridge** (unlocking reliable NearbyInfo, Instant Hotspot, Handoff, Universal Clipboard, Continuity Camera, and Sidecar on third-party BT 5.0 dongles/combo cards without Broadcom VSCs) plus our **`wifip2pd` D2D AAAA guard** (preventing back-to-back AirDrop v2 stalls when transient `_companion-link` tears down).
- **Reliable 5 GHz WPA3 Instant Hotspot:** Detects Apple Personal Hotspot APs (`bi=100/300`, Apple vendor IE / locally administered BSSID), clears BSS color 0 cleanly in PHY hardware, and negotiates a reliable 802.11ac WPA3-SAE + PMF handshake on the first try — even when the iPhone is locked or not open on `Settings → Personal Hotspot`.
- **Verified S3 Sleep & Wake + Idle Power Save:** Properly sequences `IO80211Interface::setLinkState()` (`KEV_DL_LINK_ON`) across wake, resets stale pre-sleep scan state, probes the last associated channel first (`150 ms` rejoin), wires `APPLE80211_IOC_POWERSAVE` for idle single-VIF LPS (`-rtw89nops` opt-out), and restores Wi-Fi, AirDrop, and Continuity cleanly after every S3 cycle.
- **Mesh Roaming (`802.11k` / `802.11v` / `802.11r`) & High-Throughput Multichannel AWDL:** Full Over-the-Air `FT-PSK` / `FT-SAE` roaming keeping `en1` UP across AP handoffs (with AWDL transfer gating, live beacon RSSI EWMA, 3-beacon channel-width debounce, `15 s` AirDrop scan holdoff, and `-rtw89noroam` opt-out), paired with a 14-slot two-burst multichannel AWDL schedule (`0x7F7F`, `87.5%` airtime) and FDD cross-band Bluetooth coexistence.
- **Hardware-Safe SRAM / TXBD Architecture:** Automatically adapts A-MSDU limits to each chip's FIFO (`4,900 B` / 3 subframes on `192 KB` small-FIFO chips, scaling up to `7,800 B` / 5 subframes on large-FIFO chips), reserves `16` TXBDs for concurrent `en1` traffic, performs cheap TXBD reclamation before RPQ drains, and guarantees `0` TX drops / `0` DMA hangs.

---

## Install v1.0.0 (All-in-One)

### One-command Terminal install (recommended)

~~~bash
curl -fsSL https://github.com/xnpty/RTLAirLink/releases/download/v1.0.0/install-rtlairlink.sh | bash
~~~

Include bundled Realtek USB Bluetooth kexts (`BlueToolFixup.kext` + `RealtekBluetoothFirmware.kext` + `-btlfxallowanyaddr` + Bluetooth NVRAM keys):

~~~bash
curl -fsSL https://github.com/xnpty/RTLAirLink/releases/download/v1.0.0/install-rtlairlink.sh | bash -s -- --with-bluetooth
~~~

### Offline / GUI install

1. Download and extract [RTLAirLink-v1.0.0-x86_64.zip](https://github.com/xnpty/RTLAirLink/releases/download/v1.0.0/RTLAirLink-v1.0.0-x86_64.zip).
2. Open `Install-RTLAirLink.command`, verify the target EFI and preview, then enter `y` to back up and install.
3. Restart macOS.

### What our installer handles automatically

- **Self-contained verified bundle:** Includes `RTLAirLink.kext` (+ `RTLAirLinkFront.kext`), UUID-bound `RTLAirBridge.kext`, required macOS compatibility kexts (`Lilu.kext`, `IOSkywalkFamily.kext`, `IO80211FamilyLegacy.kext`, `AMFIPass.kext`), optional Realtek Bluetooth kexts, `rtlairlinkctl`, `rtlairlink-rtgd`, and `ocvalidate` — works 100% offline once downloaded.
- **Transactional backup & rollback:** Saves `config.plist` and every replaced kext to `~/Downloads/RTLAirLink-Backups/` with SHA-256 verification and automatically rolls back if validation fails.
- **Exact OpenCore configuration:** Enforces exact `Kernel → Add` load order, `IOSkywalkFamily` block (`Exclude`, `MinKernel 23.0.0`), `SecureBootModel = Disabled`, and required `boot-args` (`-amfipassbeta`), then validates with `ocvalidate`.
- **Optional background service & CLI:** Installs `rtlairlink-rtgd` (auto-RTG for iPhone Mirroring) and `rtlairlinkctl` (`/usr/local/bin/rtlairlinkctl`).

[Full installation guide, flags, and manual setup](docs/INSTALL.md) · [Detailed release notes](docs/RELEASE_NOTES.md) · [Verification benchmarks](docs/STATUS.md)

---

## Supported Realtek PCIe Cards

RTLAirLink is **not exclusive to RTL8852BE** — it bundles `rtw89` hardware drivers and firmware for the full Realtek PCIe Wi-Fi 6 / 6E / 7 lineup below. **RTL8852BE** is fully tested and verified on real hardware; **all other cards require real-hardware testing** from the community.

| Card Model | PCI IDs (`10ec:xxxx`) | Wi-Fi Standard | Wi-Fi (`en1`) | AirDrop / AWDL (`awdl0`) |
| --- | --- | --- | --- | --- |
| **RTL8852BE** | `10ec:b852`, `10ec:b85b` | Wi-Fi 6 (802.11ax, 2×2, 80 MHz) | **Tested & Verified** | **Tested & Verified** (HE-SU up to `65.4 MB/s` e2e / `76.2 MB/s` wire, Instant Hotspot, S3 Sleep/Wake, full Continuity) |
| **RTL8852BTE** | `10ec:b520` | Wi-Fi 6 (802.11ax, 2×2, 80 MHz) | **Needs Testing** (driver & FW bundled) | **Needs Hardware Testing** (same `8852B` dual-`chanctx` family; currently gated to `RTL8852B` pending hardware verification) |
| **RTL8852CE** | `10ec:c852` | Wi-Fi 6E (802.11ax, 2×2, 160 MHz) | **Needs Testing** (driver & FW bundled) | **Needs Hardware Testing** (`chanctx=2`, AX gen; currently gated to `RTL8852B` pending hardware verification) |
| **RTL8851BE** | `10ec:b851` | Wi-Fi 6 (802.11ax, 1×1, 80 MHz) | **Needs Testing** (driver & FW bundled) | **Hardware Limitation** (no dual hardware channel context, `chanctx=0`) |
| **RTL8852AE** | `10ec:8852`, `10ec:a85a` | Wi-Fi 6 (802.11ax, 2×2, 80 MHz) | **Needs Testing** (driver & FW bundled) | **Hardware Limitation** (firmware lacks dual channel context / beacon filtering, `chanctx=1`) |
| **RTL8922AE** | `10ec:8922`, `10ec:892b` | Wi-Fi 7 (802.11be, 2×2, 160 MHz) | **Needs Testing** (driver & FW bundled) | **Needs Hardware Testing** (Wi-Fi 7 `BE` gen; pending real-hardware bringup & verification) |
| **RTL8922DE** | `10ec:892d`, `10ec:882d`, `10ec:895d` | Wi-Fi 7 (802.11be, 2×2, 160 MHz) | **Needs Testing** (driver & FW bundled) | **Needs Hardware Testing** (Wi-Fi 7 `BE` gen; pending real-hardware bringup & verification) |

> **Community testing welcome:** Every card above has its PCI ID matched and its `rtw89` driver + firmware bundled out of the box. If you own an `RTL8852BTE`, `RTL8852CE`, `RTL8851BE`, `RTL8852AE`, `RTL8922AE`, or `RTL8922DE`, please test and open an issue with your `rtlairlinkctl status` / `log` output so we can verify and unlock additional models.

**Requirements:** macOS Tahoe 26 (`x86_64`, Intel or AMD) with OpenCore and Python 3.9+.

---

## Verification, CLI & Recovery

- **Dry-run preview (no EFI writes):**
  ~~~bash
  curl -fsSL https://github.com/xnpty/RTLAirLink/releases/download/v1.0.0/install-rtlairlink.sh | bash -s -- --efi /Volumes/EFI --dry-run
  ~~~
- **Check loaded kexts after reboot:**
  ~~~bash
  kmutil showloaded --list-only | grep -Ei 'Lilu|IOSkywalkFamily|IO80211FamilyLegacy|AMFIPass|io\.github\.xnpty\.RTLAirLink|BlueToolFixup|RealtekBluetoothFirmware'
  ~~~
- **Runtime diagnostics & tuning (`rtlairlinkctl`):** `sudo rtlairlinkctl status` · `sudo rtlairlinkctl log` · `awdl-he on|off` · `awdl-coalesce off|0..500` · `awdl-amsdu auto|3|4|5` · `awdl-txop on|off` · `/usr/local/libexec/rtlairlink-rtgd --status`.
- **Optional opt-out boot-args:** `-rtw89nowpa3` · `-rtw89noroam` · `-rtw89nops` · `-rtlaibt5off` · `-rtlaip2pdnsoff`.
- **Recovery:** Every install saves a verified backup under `~/Downloads/RTLAirLink-Backups/`. [Recovery guide](docs/INSTALL.md#recover-the-efi) · [Open an issue](https://github.com/xnpty/RTLAirLink/issues/new)

## Build from Source

~~~bash
git clone https://github.com/xnpty/RTLAirLink.git
cd RTLAirLink
bash build.sh
~~~

[Build details](docs/BUILD.md) · [License (GPLv2)](LICENSE) · [Credits & open-source references](CREDITS.md) · [LICENSES/](LICENSES/)
