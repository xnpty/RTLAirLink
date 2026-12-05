# RTLAirLink

**Native Wi-Fi 6 (802.11ax), 65+ MB/s AWDL AirDrop, full Apple Continuity (Handoff, Universal Clipboard, Continuity Camera, Instant Hotspot, Sidecar), and smooth 60 fps iPhone Mirroring for Realtek PCIe Wi-Fi on macOS Tahoe (`x86_64`).**

Engineered from the ground up with our own native macOS AWDL radio, 802.11ax HE-SU data path, hardware A-MPDU / A-MSDU aggregation, and peer-sync engine — bringing the complete Apple Continuity wireless experience (**AirDrop, Handoff, Universal Clipboard, Continuity Camera, Instant Hotspot, Sidecar, and iPhone Mirroring**) to Realtek RTL8852BE on Intel & AMD Hackintosh systems.

**Research, architecture, and implementation by Anh Tài (`xnpty`) — RTLAirLink / Owly.**

[![Support on Ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/taingo) · [Discord](https://discord.com/users/856029147750858793) · [Tiếng Việt](README_VI.md)

---

## Real-World Performance (v1.0.0)

Measured on real hardware (**Realtek RTL8852BE ↔ iPhone 13**, macOS Tahoe 26, ~269 MB file over `awdl0`):

| Workload | Throughput (End-to-End / Wire) | Link Details |
| --- | --- | --- |
| **AirDrop Mac → iPhone (HTTP/3 QUIC)** | **`65.40 MB/s`** e2e · **`76.2 MB/s`** wire (`4.12 s`) | 802.11ax HE-SU up to `1,200.9 Mbps` (MCS 11) · **`0 / 192,070` lost** |
| **AirDrop Mac → iPhone (HTTP/1.1 TCP)** | **`62.69 MB/s`** e2e · **`73.1 MB/s`** wire (`4.29 s`) | `99.96%` 3-subframe A-MSDU (`2.999`/MPDU) · **`1 / 196,329` lost** |
| **AirDrop Mac → iPhone (Routerless P2P)** | **`52.47 MB/s`** e2e · **`58.6 MB/s`** wire (`5.13 s`) | Standalone peer-to-peer (no Wi-Fi router) · `RTT 8 ms` |
| **AirDrop iPhone → Mac (Router & Routerless)** | **`44.6 – 61.1 MB/s`** e2e (`49.9 – 70.6 MB/s` wire) | **`0` `Ierrs`** · `0` out-of-order · identical speed with or without router |
| **iPhone Mirroring** | **Smooth 60 fps** | Auto-RTG locks `16/16` AWDL slots (`0xffff`) via `rtlairlink-rtgd` |

## What Makes RTLAirLink v1.0.0 Different

- **Native 802.11ax HE-SU AWDL Out of the Box:** Boots directly into 5 GHz 80 MHz 2×2 HE-SU (`MCS 0–11`, up to `1,200.9 Mbps` PHY) with automatic `AC_BE` 4 ms TXOP burst (`HE EDCA`) while transferring and clean restoration on idle — zero manual commands required.
- **Smart Per-Peer HE (Wi-Fi 6) → VHT80 (Wi-Fi 5 / AC) Auto-Fallback:** Automatically verifies Wi-Fi 6 Apple peers (`HE-SU verified`, zero hot-path overhead) while transparently falling back to full `VHT80 802.11ac` (`866.7 Mbps`) for older Wi-Fi 5 Apple devices — independently per peer, without affecting concurrent Wi-Fi 6 transfers or false-triggering on brief channel hops or weak signal.
- **HTTP/3 QUIC Micro-Coalescing (`180 µs`), AWDL RX HE (`GET 570`) & Safe 128-MPDU RX BlockAck:** Packs single-packet userspace QUIC bursts into full 3-subframe A-MSDUs (`2.98–3.00` subframes/MPDU) while bypassing small ACKs/control (`< 1024 B`). On receive, advertises native 40-byte `APPLE80211_IOC_HE_CAPABILITY` (`570`) to `wifip2pd`, decodes peer HE TLV 17 IEs, negotiates IEEE 802.11ax ADDBA Extension (`EID 159`) up to an RTL8852B-safe `128 MPDU` (with static-BA-CAM verification and automatic 64-MPDU hole fallback), eliminates `40k+/s` per-packet MLME heap allocations and `-33%` mutex traffic, and drives PCIe interrupt coalescing, firmware throughput offload, CFO tracking, and FDD Bluetooth coexistence.
- **High-Throughput Multichannel AWDL, Mesh Roaming (`802.11k/v/r`) & Daily-Driver Polish:** Uses a contiguous 14-slot two-burst schedule (`0x7F7F`, `87.5%` AWDL airtime, `458 ms` bursts, `4` switches/s) with 5 GHz-first channel selection, fast S3 sleep/wake reconnect, idle single-VIF `APPLE80211_IOC_POWERSAVE` LPS, full **802.11k / 802.11v / 802.11r** Over-the-Air Mesh roaming (keeping `en1` link UP across AP handoffs, AWDL-aware gating, live beacon RSSI EWMA, smart single-AP vs multi-AP scan backoff, `-rtw89noroam` opt-out), and strict 5 GHz regulatory compliance (`TR`, `IL`, `JP`, ETSI/CEPT, FCC/APAC).
- **Hardware-Safe SRAM / TXBD Architecture:** Automatically adapts A-MSDU caps to each chip's hardware FIFO (`4,900 B` / 3 subframes on `192 KB` `RTL8852BE`, scaling up to `7,800 B` / 5 subframes on large-FIFO chips), reserves `16` TXBD slots for concurrent Wi-Fi traffic, flushes PCI doorbells before every TXBD reclaim (`0` TX drops / `0` DMA hangs), and recovers ADDBA timeouts in `500 ms` instead of stalling for `5 s`.
- **Full Apple Continuity & Smooth 60 fps iPhone Mirroring (`rtlairlink-rtgd`):** Supports **Handoff, Universal Clipboard, Continuity Camera, Instant Hotspot, Sidecar, AirDrop, and iPhone Mirroring** natively over `en1` + `awdl0` (with Bluetooth enabled). Built-in AWDL RTG Peer Cache + our lightweight LaunchDaemon automatically locks `16/16` AWDL slots (`0xffff`) whenever iPhone Mirroring connects and releases them cleanly on disconnect.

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

- **Self-contained verified bundle:** Includes `RTLAirLink.kext` (+ `RTLAirLinkFront.kext`), UUID-bound `RTLAirBridge.kext`, `Lilu.kext`, `IOSkywalkFamily.kext`, `IO80211FamilyLegacy.kext`, `AMFIPass.kext`, optional Realtek Bluetooth kexts, `rtlairlinkctl`, `rtlairlink-rtgd`, and `ocvalidate` — works 100% offline once downloaded.
- **Transactional backup & rollback:** Saves `config.plist` and every replaced kext to `~/Downloads/RTLAirLink-Backups/` with SHA-256 verification and automatically rolls back if validation fails.
- **Exact OpenCore configuration:** Enforces exact `Kernel → Add` load order, `IOSkywalkFamily` block (`Exclude`, `MinKernel 23.0.0`), `SecureBootModel = Disabled`, and required `boot-args` (`-amfipassbeta`), then validates with `ocvalidate`.
- **Optional background service & CLI:** Installs `rtlairlink-rtgd` (auto-RTG for iPhone Mirroring) and `rtlairlinkctl` (`/usr/local/bin/rtlairlinkctl`).

[Full installation guide, flags, and manual setup](docs/INSTALL.md) · [Detailed release notes](docs/RELEASE_NOTES.md) · [Verification benchmarks](docs/STATUS.md)

---

## Supported Realtek PCIe Cards

| Card Model | PCI IDs (`10ec:xxxx`) | Wi-Fi Standard | Wi-Fi (`en1`) | AirDrop / AWDL (`awdl0`) |
| --- | --- | --- | --- | --- |
| **RTL8852BE** | `10ec:b852`, `10ec:b85b` | Wi-Fi 6 (802.11ax, 2×2, 80 MHz) | **Tested & Verified** | **Full Support** (HE-SU up to `65.4 MB/s` e2e / `76.2 MB/s` wire, auto AC fallback, full Continuity) |
| **RTL8852BTE** | `10ec:b520` | Wi-Fi 6 (802.11ax, 2×2, 80 MHz) | **Untested** (driver & FW bundled) | **Hardware-capable (`chanctx=2`), gated to `RTL8852B`** — same `8852B` family; testers welcome |
| **RTL8852CE** | `10ec:c852` | Wi-Fi 6E (802.11ax, 2×2, 160 MHz) | **Untested** (driver & FW bundled) | **Hardware-capable (`chanctx=2`, AX gen), gated to `RTL8852B`** — testers welcome |
| **RTL8851BE** | `10ec:b851` | Wi-Fi 6 (802.11ax, 1×1, 80 MHz) | **Untested** (driver & FW bundled) | **Not Supported** (no hardware channel context, `chanctx=0`) |
| **RTL8852AE** | `10ec:8852`, `10ec:a85a` | Wi-Fi 6 (802.11ax, 2×2, 80 MHz) | **Untested** (driver & FW bundled) | **Not Supported** (firmware lacks dual channel context / beacon filtering, `chanctx=1`) |
| **RTL8922AE** | `10ec:8922`, `10ec:892b` | Wi-Fi 7 (802.11be, 2×2, 160 MHz) | **Untested** (driver & FW bundled) | **Not Yet Enabled** (Wi-Fi 7 `BE` gen — currently gated to `RTL8852B`) |
| **RTL8922DE** | `10ec:892d`, `10ec:882d`, `10ec:895d` | Wi-Fi 7 (802.11be, 2×2, 160 MHz) | **Untested** (driver & FW bundled) | **Not Yet Enabled** (Wi-Fi 7 `BE` gen — currently gated to `RTL8852B`) |

> **Note:** All cards above have their `rtw89` driver and firmware bundled for standard Wi-Fi (`en1`), though only `RTL8852BE` has been verified on real hardware. Native AWDL / AirDrop requires dual hardware channel contexts (`support_chanctx_num = 2`), which rules out `RTL8851BE` and `RTL8852AE` despite being Wi-Fi 6. `RTL8852BTE` and `RTL8852CE` are the closest hardware candidates — open an issue if you have one and want to test enabling AWDL.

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
- **Runtime diagnostics & tuning (`rtlairlinkctl`):** `sudo rtlairlinkctl log` · `awdl-he on|off` · `awdl-coalesce off|0..500` · `awdl-amsdu auto|3|4|5` · `awdl-txop on|off` · `/usr/local/libexec/rtlairlink-rtgd --status`.
- **Recovery:** Every install saves a verified backup under `~/Downloads/RTLAirLink-Backups/`. [Recovery guide](docs/INSTALL.md#recover-the-efi) · [Open an issue](https://github.com/xnpty/RTLAirLink/issues/new)

## Build from Source

~~~bash
git clone https://github.com/xnpty/RTLAirLink.git
cd RTLAirLink
bash build.sh
~~~

[Build details](docs/BUILD.md) · [License (GPLv2)](LICENSE) · [Credits & third-party notices](CREDITS.md) · [LICENSES/](LICENSES/)
