# Install RTLAirLink 1.1.1

**RTLAirLink** is an all-in-one, self-contained macOS Wi-Fi & Apple Continuity driver suite for Realtek PCIe (`rtw89`) cards on x86_64 macOS Tahoe 26 with OpenCore — ready to install on its own with no separate Wi-Fi driver required.

Full real-hardware verification was completed on **Realtek RTL8852BE** (`macOS Tahoe 26.7.1 / 25G241`, `OpenCore 1.0.9`) including Wi-Fi 6 (Personal WPA2/WPA3 & full Enterprise 802.1X Wi-Fi), 65+ MB/s AirDrop, 5 GHz WPA3 Instant Hotspot, S3 Sleep/Wake, and full Apple Continuity. **RTL8852BTE (`10ec:b520`)** and **RTL8852CE (`10ec:c852`)** also have the complete native 802.11ax HE-SU AWDL / AirDrop / Continuity path unlocked and ready for community hardware testing; drivers and firmware for `RTL8851BE`, `RTL8852AE`, `RTL8922AE`, and `RTL8922DE` are bundled as well.

## Option 1: One-command Terminal install (recommended)

~~~bash
curl -fsSL https://github.com/xnpty/RTLAirLink/releases/download/v1.1.1/install-rtlairlink.sh | bash
~~~

With bundled Realtek USB Bluetooth kexts (`BlueToolFixup.kext` + `RealtekBluetoothFirmware.kext` — recommended for full Continuity, Instant Hotspot, Handoff, and Universal Clipboard):

~~~bash
curl -fsSL https://github.com/xnpty/RTLAirLink/releases/download/v1.1.1/install-rtlairlink.sh | bash -s -- --with-bluetooth
~~~

## Option 2: Download ZIP and run locally (works offline)

1. Download and extract [RTLAirLink-v1.1.1-x86_64.zip](https://github.com/xnpty/RTLAirLink/releases/download/v1.1.1/RTLAirLink-v1.1.1-x86_64.zip).
2. Double-click `Install-RTLAirLink.command` (or run `bash Install-RTLAirLink.command` in Terminal).
3. Review the preview (target EFI, kexts to install/replace, load order, and boot-args), enter `y` to back up and apply, and optionally enter `y` to install the `rtlairlink-rtgd` background service for smooth iPhone Mirroring.
4. Restart macOS.

## What is bundled in v1.1.1

All required Tahoe-verified kexts and `ocvalidate` are bundled directly inside `RTLAirLink-v1.1.1-x86_64.zip`:

- `Kexts/Lilu.kext` (1.7.3)
- `Kexts/RTLAirBridge.kext` (1.1.1, UUID-bound to `RTLAirLinkFront.kext`, including private-COW exec patching, the 16-rule BT 5.0 Continuity / compatibility / recovery patch, and the `wifip2pd` D2D AAAA guard)
- `Kexts/IOSkywalkFamily.kext` (1.0 / v1.2.0)
- `Kexts/IO80211FamilyLegacy.kext` (1200.12.2b1, clean with `AirPortBrcmNIC.kext` removed)
- `Kexts/AMFIPass.kext` (1.4.1, Tahoe-verified build)
- `Kexts/RTLAirLink.kext` (1.1.1, standalone Realtek Wi-Fi & AWDL driver containing `Contents/PlugIns/RTLAirLinkFront.kext`)
- `Kexts-Bluetooth/BlueToolFixup.kext` (2.7.3) & `RealtekBluetoothFirmware.kext` (1.0.2)
- `tools/rtlairlinkctl`, `tools/rtlairlink-rtgd`, `tools/install-rtgd.sh`, `tools/ocvalidate`

By default, the installer **replaces** any differing or older copies of these kexts on your EFI (after saving a verified backup under `~/Downloads/RTLAirLink-Backups/`) so that patched/verified Tahoe builds are guaranteed to match.

## Useful installer flags

| Flag | Effect |
| --- | --- |
| `--efi /Volumes/EFI` | Target a specific mounted EFI volume, `OC` folder, or `config.plist` |
| `--dry-run` | Preview and validate the full plan without modifying the EFI |
| `--with-bluetooth` | Also install/replace bundled `BlueToolFixup.kext` + `RealtekBluetoothFirmware.kext`, add `-btlfxallowanyaddr`, and set Bluetooth NVRAM keys |
| `--no-wpa3` | Add `-rtw89nowpa3` to `boot-args` if your router has WPA3/SAE issues |
| `--with-rtgd` / `--no-rtgd` | Install or skip the `rtlairlink-rtgd` iPhone Mirroring RTG daemon without prompting |
| `--keep-existing-deps` | Reuse compatible existing `Lilu.kext` / `AMFIPass.kext` / Bluetooth kexts instead of replacing with bundled copies |
| `--ocvalidate /path/to/ocvalidate` | Validate `config.plist` with a custom OpenCore validator |
| `--yes` | Apply non-interactively (requires `--efi`) |

Example dry run:

~~~bash
curl -fsSL https://github.com/xnpty/RTLAirLink/releases/download/v1.1.1/install-rtlairlink.sh | bash -s -- --efi /Volumes/EFI --dry-run
~~~

## Exact OpenCore Load Order and Settings

The installer enforces the following `Kernel → Add` order at the top of your `config.plist` (preserving all of your other kexts underneath):

1. `Lilu.kext`
2. `RTLAirBridge.kext` (`MinKernel: 25.0.0`, `MaxKernel: 25.99.99`)
3. `IOSkywalkFamily.kext` (`MinKernel: 23.0.0`)
4. `IO80211FamilyLegacy.kext` (`MinKernel: 23.0.0`)
5. `AMFIPass.kext`
6. `RTLAirLink.kext` (`MinKernel: 25.0.0`, `MaxKernel: 25.99.99`)
7. `RTLAirLink.kext/Contents/PlugIns/RTLAirLinkFront.kext` (`MinKernel: 25.0.0`, `MaxKernel: 25.99.99`)
8. *(Optional `--with-bluetooth`)* `BlueToolFixup.kext` (`MinKernel: 21.0.0`)
9. *(Optional `--with-bluetooth`)* `RealtekBluetoothFirmware.kext`

Additional OpenCore settings configured automatically:
- **`Kernel → Block`:** Enable `com.apple.iokit.IOSkywalkFamily` (`Strategy: Exclude`, `Arch: x86_64`, `MinKernel: 23.0.0`). On macOS Tahoe `26.7.3 (25G342)`, if booting hangs at `boot-uuid-media` with legacy `IOSkywalkFamily`, also add `com.apple.driver.AppleSkywalkAVB` and `com.apple.driver.AppleEthernetRL` to `Kernel → Block` (`Exclude`, `MinKernel: 25.0.0`).
- **`Misc → Security → SecureBootModel`:** `Disabled`.
- **`NVRAM → Add → 7C436110-AB2A-4BBB-A880-FE41995C9F82 → boot-args`:** Adds `-amfipassbeta` (plus `-btlfxallowanyaddr` with `--with-bluetooth` and `-rtw89nowpa3` with `--no-wpa3`), removes obsolete flags, and adds `boot-args` to `NVRAM → Delete` under the same GUID.
- **Optional runtime & opt-out `boot-args`:** `-rtw89noroam` (disable 802.11k/v/r roaming), `-rtw89nops` (disable idle LPS), `-rtw89btstrict` (restore Linux strict BT scoreboard coex behavior instead of treating an all-zero macOS BT scoreboard as idle-on), `-owlymc8` / `owlymcslots=2..14` (cap multichannel AWDL slot duty cycle, e.g. `8` for low-latency interleaved coexistence), `-owlynomc` (disable multichannel AWDL off-channel visits), `-rtlaibt5off` (disable built-in BT 5.0 Continuity patch), `-rtlaip2pdnsoff` (disable `wifip2pd` D2D AAAA guard).
- **Incompatible kext (`BroadTek.kext`):** Do **not** load `org.franciumos.BroadTek` alongside `RTLAirBridge.kext` — `OwlyBT5Patch` replaces it cleanly (`0xffff` on `25G241` with Rules 1–16; core Rules 1–9 `0x1ff` confirmed on `25G342`), and loading both causes conflicting `/usr/sbin/bluetoothd` page patches. The installer removes `BroadTek.kext` automatically.
- **Bridge pairing diagnostics (`ioreg`):** `RTLAirBridge.kext` publishes `OwlyEB1FrontendUUIDExpected`, `OwlyEB1FrontendUUIDActual`, `OwlyEB1FrontendUUIDMatch`, and `OwlyEB1FrontendABIFallback`. Always update `RTLAirLink.kext` and `RTLAirBridge.kext` together from the same release bundle.
- **OpenCore MOD compatibility:** Automatically preserves `ACPI/Quirks/EnableForAll`, `Booter/Quirks/EnableForAll`, and `Misc/Boot/SkipCustomEntryCheck` when validating with stock `ocvalidate`.

## Bluetooth on RTL8852BE

On a combo card, Wi-Fi uses PCIe and Bluetooth uses USB. Check **System Information → USB** for the Realtek controller and confirm its internal USB port is mapped. A working PCIe interface alone cannot confirm that the Bluetooth device is present. Record the USB vendor ID and product ID, since modules sold with the same Wi-Fi chip can have different Bluetooth controllers.

Use the `--with-bluetooth` option above for the bundled Bluetooth components. Starting with v1.1.1, `--with-bluetooth` also matches `0BDA:B86A` (RTL8852BE-VT) by injecting its `IOKitPersonalities` entry into `RealtekBluetoothFirmware.kext/Contents/Info.plist` (reusing the firmware's embedded `rtl8852btu_fw.bin` without modifying the kext binary), and `OwlyBT5Patch` Rule 16 skips unsupported `HCI_Set_Event_Mask_Page_2` (`0x0C63`) during `bluetoothd` init. After boot, check **System Information → Bluetooth** for a controller and test pairing. For [issue #5](https://github.com/xnpty/RTLAirLink/issues/5), include the USB IDs, macOS build, and whether the controller appears in each view. Omit hardware addresses and serial numbers.

## iPhone Mirroring RTG Daemon (`rtlairlink-rtgd`)

> **Note:** On Intel Hackintosh systems, unlocking macOS's iPhone Mirroring UI itself uses an optional community tool such as **[Mirra](https://github.com/eiyuumiru/Mirra)** (credits to **eiyuumiru** and **Dino-VN**). RTLAirLink's standalone AWDL RTG transport + `rtlairlink-rtgd` handles the wireless side so video streaming stays locked at 60 fps.

`rtlairlink-rtgd` runs as a lightweight LaunchDaemon (`/Library/LaunchDaemons/io.github.xnpty.rtlairlink.rtgd.plist`). Whenever **iPhone Mirroring** establishes an active connection over `awdl0`, it automatically registers AWDL Real-Time Guided (`MPRemoteCamera`, `0x40`) so AWDL holds 16/16 slots (`shared_slots=0xffff`), and cleanly clears RTG when Mirroring closes.

Manage it manually from the extracted ZIP folder at any time:

~~~bash
sudo bash tools/install-rtgd.sh              # Install / reinstall daemon + rtlairlinkctl
bash tools/install-rtgd.sh --status          # Check status
sudo bash tools/install-rtgd.sh --uninstall  # Remove daemon
~~~

### Legacy v1.1.0 block monitor ([issue #4](https://github.com/xnpty/RTLAirLink/issues/4))

In v1.1.1, `RTLAirBridge.kext` patches `bluetoothd` and `wifip2pd` strictly inside per-process private Copy-On-Write (`VM_PROT_COPY`) pages instead of the shared APFS UBC cache, so `rtlairlink-rtgd` automatically skips compressed file-block monitoring whenever `OwlyEB1UserCowPatchedPages` is published. The block monitor and `--check-blocks` snapshot remain in `rtlairlink-rtgd` only for compatibility with still-running v1.1.0 bridges; see `docs/ISSUE_4.md` in the source tree for details.

## Recover the EFI

Every install with changes backs up the original `config.plist` and every replaced or removed kext to `~/Downloads/RTLAirLink-Backups/RTLAirLink-YYYYMMDD-HHMMSS-.../`. If post-install validation fails, the installer automatically rolls back all changes. To recover manually, boot from a backup OpenCore EFI and restore `config.plist` and the saved kexts from that backup folder.
