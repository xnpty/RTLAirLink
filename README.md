# RTLAirLink

**Native macOS Wi-Fi & Apple Continuity driver suite for Realtek PCIe (`rtw89`) cards on macOS Tahoe (`x86_64`).**

**RTLAirLink** is an all-in-one, self-contained wireless suite (`RTLAirLink.kext`, `RTLAirBridge.kext`, `rtlairlinkctl`, and `rtlairlink-rtgd`) — install it directly with no separate Wi-Fi driver required. Building on open-source Realtek `rtw89` foundations and expanded with our native macOS AWDL radio, 802.11ax HE-SU data path, hardware A-MPDU / A-MSDU aggregation, 802.11k/v/r Mesh roaming, S3 Sleep/Wake power management, 5 GHz WPA3 Instant Hotspot, and Bluetooth 5.0 Continuity HCI bridge, it brings native macOS Wi-Fi and Apple Continuity to Intel & AMD Hackintosh systems:

- **Native macOS Wi-Fi:** Personal (**Open / WPA2 / WPA3 SAE + PMF**), **Enterprise Wi-Fi (`802.1X` / `WPA2-Enterprise` / PEAP / EAP-TLS / EAP-TTLS / eduroam)**, 802.11k/v/r Mesh Roaming, Location Services, and working **S3 Sleep/Wake**.
- **Apple Continuity:** **Native 802.11ax AirDrop** (measured up to `65.4 MB/s` e2e on RTL8852BE, two-way, router & routerless, `0` PTO / `0` DELBA), **5 GHz WPA3 Instant Hotspot** (even outside iPhone Settings), **Handoff**, **Universal Clipboard**, **Continuity Camera**, **Sidecar**, **Auto Unlock**, and **60 fps iPhone Mirroring**.
- **Hardware status:** **RTL8852BE** (Wi-Fi 6) is fully tested and verified on real hardware (Wi-Fi + AirDrop/Continuity). **RTL8922AE** (Wi-Fi 7) is **community-verified for Wi-Fi (`802.11ax` up to `1,200 Mbps` MCS 11) and Bluetooth** ([#7](https://github.com/xnpty/RTLAirLink/issues/7); native `BE`-gen AWDL pending bringup). **RTL8852CE** (Wi-Fi 6E) and **RTL8852BTE** (Wi-Fi 6) now have the **full native 802.11ax HE-SU AWDL / AirDrop / Continuity path unlocked** (including RTL8852CE's `448 KB` SRAM / `7,800 B` A-MSDU scaling and RTL8852BTE's `-95` join fix) — **community testers with RTL8852CE & RTL8852BTE hardware are welcome to test and share logs**. Drivers and firmware for `RTL8851BE`, `RTL8852AE`, and `RTL8922DE` are also bundled.

**Research, architecture, and implementation by Anh Tài (`xnpty`) — RTLAirLink / Owly.**

[![Support on Ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/taingo) · [Discord](https://discord.com/users/856029147750858793) · [Tiếng Việt](README_VI.md)

---

## Live Hardware Proof Demo (v1.0.0)

Unedited 30-second live capture on **macOS Tahoe 26.7.1 (`25G241`) + Realtek RTL8852BE (`RTLAirLink 1.0.0`)** — showing **System Information (`802.11 a/b/g/n/ac/ax`, `Wake On Wireless`, `AirDrop`, `Auto Unlock`)**, **269 MB AirDrop**, **5 GHz WPA3 Personal Hotspot**, and **Continuity Camera** in Apple Notes:

[![RTLAirLink v1.0.0 Live Hardware Demo](docs/media/demo-v1.0.0.gif)](https://raw.githubusercontent.com/xnpty/RTLAirLink/main/docs/media/demo-v1.0.0.mp4)

[Download / watch crisp 720p 30 fps MP4 (H.264, 2.0 MB)](https://raw.githubusercontent.com/xnpty/RTLAirLink/main/docs/media/demo-v1.0.0.mp4)

---

## Real-World Performance (v1.0.0)

Measured on real hardware (**Realtek RTL8852BE ↔ iPhone 13**, macOS Tahoe 26.7.1 / `25G241`, `awdl0`) in a **crowded everyday RF environment with ~10–20 nearby 5 GHz routers and numerous 2.4 GHz networks** (not an isolated/ideal lab environment):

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

## Complete Apple Wireless & Continuity Feature Set (v1.1.1)

- **100% Standalone Native Wi-Fi & Full Enterprise Wi-Fi Support:** Replaces third-party workarounds with native macOS `en1` + `awdl0` interfaces — System Settings, Control Center Wi-Fi menu, Location Services, **Open / WPA2-Personal / WPA3-Personal (SAE + PMF)**, **full Enterprise Wi-Fi (802.1X / WPA2-Enterprise / SHA-256 802.1X via macOS native `eapolclient`: PEAP, EAP-TLS, EAP-TTLS, eduroam, corporate RADIUS)**, 802.11ax/ac/n, strict regional 5 GHz regulatory compliance (`TR`, `IL`, `JP`, ETSI/CEPT, FCC/APAC), and instant boot-time 802.11d country adoption.
- **Native 802.11ax HE-SU AirDrop & Zero-DELBA Slot Discipline:** Boots directly into 5 GHz 80 MHz 2×2 HE-SU (`MCS 0–11`, up to `1,200.9 Mbps` PHY) with automatic `AC_BE` 4 ms TXOP burst (`HE EDCA`), HTTP/3 QUIC `180 µs` micro-coalescing (`2.997 / 3.000` A-MSDU packing), strict dot-slot (`.`) TX gating (eliminating peer `DELBA` and QUIC blackholes on partial-slot routers), zero-allocation AWDL RX fast path, `GET 570` HE capability + hardware-safe 128-MPDU RX BlockAck (`EID 159`), and automatic per-peer **HE (Wi-Fi 6) → VHT80 (Wi-Fi 5)** fallback for older Apple devices.
- **Built-In Continuity Engine (`RTLAirBridge.kext`):** Ships our integrated standard **Bluetooth 5.0 16-rule `bluetoothd` HCI & host-RPA Filter Accept List bridge** (patched strictly inside per-process private COW pages; unlocking reliable NearbyInfo, Instant Hotspot, Handoff, Universal Clipboard, Continuity Camera, and Sidecar on third-party BT 5.0 dongles/combo cards without Broadcom VSCs) plus our **`wifip2pd` D2D AAAA guard** (preventing back-to-back AirDrop v2 stalls when transient `_companion-link` tears down).
- **Reliable 5 GHz WPA3 Instant Hotspot:** Detects Apple Personal Hotspot APs (`bi=100/300`, Apple vendor IE / locally administered BSSID), clears BSS color 0 cleanly in PHY hardware, and negotiates a reliable 802.11ac WPA3-SAE + PMF handshake on the first try — even when the iPhone is locked or not open on `Settings → Personal Hotspot`.
- **Verified S3 Sleep & Wake + Idle Power Save:** Properly sequences `IO80211Interface::setLinkState()` (`KEV_DL_LINK_ON`) across wake, resets stale pre-sleep scan state, probes the last associated channel first (`150 ms` rejoin), wires `APPLE80211_IOC_POWERSAVE` for idle single-VIF LPS (`-rtw89nops` opt-out), and restores Wi-Fi, AirDrop, and Continuity cleanly after every S3 cycle.
- **Mesh Roaming (`802.11k` / `802.11v` / `802.11r`) & High-Throughput Multichannel AWDL:** Full Over-the-Air `FT-PSK` / `FT-SAE` roaming keeping `en1` UP across AP handoffs (with AWDL transfer gating, live beacon RSSI EWMA, 3-beacon channel-width debounce, `15 s` AirDrop scan holdoff, and `-rtw89noroam` opt-out), paired with a 14-slot two-burst multichannel AWDL schedule (`0x7F7F`, `87.5%` airtime) and FDD cross-band Bluetooth coexistence.
- **Hardware-Safe SRAM / TXBD Architecture:** Automatically adapts A-MSDU limits to each chip's FIFO (`4,900 B` / 3 subframes on `192 KB` small-FIFO chips, scaling up to `7,800 B` / 5 subframes on large-FIFO chips), reserves `16` TXBDs for concurrent `en1` traffic, performs cheap TXBD reclamation before RPQ drains, and guarantees `0` TX drops / `0` DMA hangs.

---

## Install v1.1.1 (All-in-One)

### One-command Terminal install (recommended)

~~~bash
curl -fsSL https://github.com/xnpty/RTLAirLink/releases/download/v1.1.1/install-rtlairlink.sh | bash
~~~

Include bundled Realtek USB Bluetooth kexts (`BlueToolFixup.kext` + `RealtekBluetoothFirmware.kext` + `-btlfxallowanyaddr` + Bluetooth NVRAM keys):

~~~bash
curl -fsSL https://github.com/xnpty/RTLAirLink/releases/download/v1.1.1/install-rtlairlink.sh | bash -s -- --with-bluetooth
~~~

### Offline / GUI install

1. Download and extract [RTLAirLink-v1.1.1-x86_64.zip](https://github.com/xnpty/RTLAirLink/releases/download/v1.1.1/RTLAirLink-v1.1.1-x86_64.zip).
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

**RTL8852BE** (Wi-Fi 6) is fully verified on real hardware, and **RTL8922AE** (Wi-Fi 7) is **community-verified for Wi-Fi (`en1`) and Bluetooth** ([#7](https://github.com/xnpty/RTLAirLink/issues/7)). **RTL8852BTE** (`10ec:b520`) and **RTL8852CE** (`10ec:c852`) now have the **complete native 802.11ax HE-SU AWDL, RX/TX BlockAck, CAM, and Continuity stack unlocked** and are ready for community hardware verification.

| Card Model | PCI IDs (`10ec:xxxx`) | Wi-Fi Standard | Wi-Fi (`en1`) | AirDrop / AWDL (`awdl0`) |
| --- | --- | --- | --- | --- |
| **RTL8852BE** | `10ec:b852`, `10ec:b85b` | Wi-Fi 6 (802.11ax, 2×2, 80 MHz) | **Tested & Verified** | **Tested & Verified** (HE-SU up to `65.4 MB/s` e2e / `76.2 MB/s` wire, Instant Hotspot, S3 Sleep/Wake, full Continuity) |
| **RTL8922AE** | `10ec:8922`, `10ec:892b` | Wi-Fi 7 (802.11be, 2×2, 160 MHz) | **Community Verified** (`802.11ax` up to `1,200 Mbps` MCS 11 on 5 GHz 80 MHz; BT stable 2+ days on `v1.1.0` — [#7](https://github.com/xnpty/RTLAirLink/issues/7)) | **Not Yet Unlocked** (dual-`chanctx` hardware, `chanctx=2`; Wi-Fi 7 `BE`-gen CAM/H2C gates not yet wired — pending bringup) |
| **RTL8852BTE** | `10ec:b520` | Wi-Fi 6 (802.11ax, 2×2, 80 MHz) | **Unlocked — Testers Wanted** (`-95` join fix + BT coex fix) | **Full AX HE-SU AWDL Unlocked — Testers Wanted** (all 11 AX CAM/BA/RX/TX gates open, same dual-`chanctx` class as 8852BE) |
| **RTL8852CE** | `10ec:c852` | Wi-Fi 6E (802.11ax, 2×2, 160 MHz) | **Unlocked — Testers Wanted** (inline passphrase + BT coex fix) | **Full AX HE-SU AWDL Unlocked — Testers Wanted** (all 11 AX CAM/BA/RX/TX gates open; auto-scales to `7,800 B` 5-subframe A-MSDU & `256`-MPDU bursts on `448 KB` SRAM) |
| **RTL8851BE** | `10ec:b851` | Wi-Fi 6 (802.11ax, 1×1, 80 MHz) | **Needs Testing** (driver & FW bundled) | **Hardware Limitation** (no dual hardware channel context, `chanctx=0`) |
| **RTL8852AE** | `10ec:8852`, `10ec:a85a` | Wi-Fi 6 (802.11ax, 2×2, 80 MHz) | **Needs Testing** (driver & FW bundled) | **Hardware Limitation** (firmware lacks dual channel context / beacon filtering, `chanctx=1`) |
| **RTL8922DE** | `10ec:892d`, `10ec:882d`, `10ec:895d` | Wi-Fi 7 (802.11be, 2×2, 160 MHz) | **Needs Testing** (driver & FW bundled) | **Not Yet Unlocked** (Wi-Fi 7 `BE` gen, `chanctx=2`; pending `BE`-gen bringup & real-hardware verification) |

*Note: macOS's `IO80211FamilyLegacy` stack exposes up to `802.11ax` (Wi-Fi 6) PHY; on Wi-Fi 6E / Wi-Fi 7 cards (`RTL8852CE`, `RTL8922AE`, `RTL8922DE`), 6 GHz channels are listen-only. System Information may display `AirDrop: Supported` on `RTL8922AE`/`RTL8922DE`, while the native AWDL CAM/H2C gates currently target `RTL8852BE`, `RTL8852BTE`, and `RTL8852CE` only.*

> **Calling RTL8852CE & RTL8852BTE community testers:** Both cards now share RTLAirLink's complete 802.11ax HE-SU AirDrop, S3 Sleep/Wake, 802.11k/v/r roaming, Instant Hotspot, and BT 5.0 Continuity engine. If you own an `RTL8852CE` or `RTL8852BTE` (or `RTL8851BE`/`8852AE`/`8922AE`/`8922DE`), please open an issue with your `sudo rtlairlinkctl status`, `sudo rtlairlinkctl log`, and AirDrop speed test results!

**Requirements:** macOS Tahoe 26 (`x86_64`, Intel or AMD) with OpenCore and Python 3.9+.

---

## Verification, CLI & Recovery

- **Dry-run preview (no EFI writes):**
  ~~~bash
  curl -fsSL https://github.com/xnpty/RTLAirLink/releases/download/v1.1.1/install-rtlairlink.sh | bash -s -- --efi /Volumes/EFI --dry-run
  ~~~
- **Check loaded kexts after reboot:**
  ~~~bash
  kmutil showloaded --list-only | grep -Ei 'Lilu|IOSkywalkFamily|IO80211FamilyLegacy|AMFIPass|io\.github\.xnpty\.RTLAirLink|BlueToolFixup|RealtekBluetoothFirmware'
  ~~~
- **Runtime diagnostics & tuning (`rtlairlinkctl`):** `sudo rtlairlinkctl status` · `sudo rtlairlinkctl log` · `awdl-he on|off` · `awdl-coalesce off|0..500` · `awdl-amsdu auto|3|4|5` · `awdl-txop on|off` · `/usr/local/libexec/rtlairlink-rtgd --status`.
- **Optional runtime & opt-out boot-args:** `-rtw89nowpa3` · `-rtw89noroam` · `-rtw89nops` · `-rtw89btstrict` · `-owlymc8` / `owlymcslots=2..14` · `-owlynomc` · `-rtlaibt5off` · `-rtlaip2pdnsoff`.
- **Important — do not load `BroadTek.kext`:** `RTLAirBridge.kext` includes the built-in `OwlyBT5Patch` + `OwlyP2PDNSPatch` engine (`OwlyEB1BT5PatchMask = 0xffff` on `25G241`; core Rules 1–9 `0x1ff` confirmed working on `25G342`, including onboard AzureWave `13d3:3571`). Loading `BroadTek.kext` alongside `RTLAirBridge.kext` causes conflicting `/usr/sbin/bluetoothd` patches — the installer removes `org.franciumos.BroadTek` automatically.
- **Recovery:** Every install saves a verified backup under `~/Downloads/RTLAirLink-Backups/`. [Recovery guide](docs/INSTALL.md#recover-the-efi) · [Open an issue](https://github.com/xnpty/RTLAirLink/issues/new)

## Build from Source

~~~bash
git clone https://github.com/xnpty/RTLAirLink.git
cd RTLAirLink
bash build.sh
~~~

## License & Strict Copyleft Terms (`AGPL-3.0-only` & `GPL-2.0-only`)

Copyright © 2026 **Anh Tài (`xnpty`) — RTLAirLink / Owly**.

Each component of RTLAirLink is licensed under the **strongest copyleft license legally applicable**:

| Component | License | Full Text |
| --- | --- | --- |
| **`RTLAirBridge.kext` (`Bridge-Source/`), `rtlairlink-rtgd`, installer & build tooling (`tools/`, `build.py`, `build.sh`, `Install-RTLAirLink.command`)** | **`AGPL-3.0-only`** *(GNU Affero General Public License v3.0 — strongest copyleft, anti-Tivoization, patent retaliation & network copyleft)* | [LICENSES/AGPL-3.0.txt](LICENSES/AGPL-3.0.txt) · [Bridge-Source/LICENSE](Bridge-Source/LICENSE) |
| **`RTLAirLink.kext` (+ `RTLAirLinkFront.kext`) & `rtlairlinkctl` (`Source-Build/`)** | **`GPL-2.0-only`** *(strongest copyleft legally compatible with Linux `mac80211`/`cfg80211`/`rtw89` headers)* | [LICENSE](LICENSE) |

- **Mandatory full source disclosure:** Any redistribution, fork, repackaging, pre-built EFI bundle, or derivative work (free or commercial) **must** publish the complete corresponding source code under the respective license (`AGPL-3.0-only` / `GPL-2.0-only`).
- **Mandatory attribution & modification notice:** All original copyright notices, license files, [CREDITS.md](CREDITS.md), and modification records ([MODIFICATIONS.md](MODIFICATIONS.md)) **must** be preserved intact, and every change must be clearly marked.
- **No closed-source derivatives:** Binary-only distribution without corresponding source code or removal of author attribution violates `AGPL-3.0-only` / `GPL-2.0-only` and terminates all redistribution rights.

[Build details](docs/BUILD.md) · [License (`GPL-2.0-only`)](LICENSE) · [Bridge & Tools License (`AGPL-3.0-only`)](LICENSES/AGPL-3.0.txt) · [Credits & open-source provenance](CREDITS.md) · [LICENSES/](LICENSES/)
