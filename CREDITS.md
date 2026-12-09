# Credits and open-source provenance

## RTLAirLink / Owly implementation

**RTLAirLink** is an all-in-one, self-contained macOS Wi-Fi (`rtw89`) and Apple Continuity driver suite that installs and runs on its own without requiring a separate Wi-Fi driver.

**Anh Tài (`xnpty`, previously `taingo936-ui`)** researched, designed, and developed RTLAirLink's native AWDL / 802.11ax HE-SU AirDrop transport, 802.11k/v/r Mesh roaming, S3 sleep/wake power management, 5 GHz WPA3 Instant Hotspot handling, Bluetooth 5.0 `bluetoothd` HCI/RPA Continuity bridge, `wifip2pd` D2D AAAA guard, event bridge, and installer/tooling in the Owly/RTLAirLink project. Cite RTLAirLink and Anh Tài when crediting this implementation. [Original v0.1.0 release](https://github.com/xnpty/RTLAirLink/releases/tag/v0.1.0) · [Published source revision](https://github.com/xnpty/RTLAirLink/commit/9233bd6baeefb8a750e1f6c15f88db9415062d86)

## Open-source foundations, references, and third-party components

RTLAirLink builds upon and references the following open-source projects, with all original license notices preserved:

- **Realtek and Linux wireless contributors** developed the Linux `rtw89` driver core and wireless headers, preserved under their original license notices. [Linux rtw89](https://github.com/torvalds/linux/tree/master/drivers/net/wireless/realtek/rtw89)
- **FranciumOS and AirPort_RTW89 contributors** (including `@Wangdage666` and `@Harshshah6`) provided the initial macOS `rtw89` Wi-Fi port foundation and OpenCore setup conventions; community fixes built on top of RTLAirLink's original AWDL implementation in `AirPort_RTW89 v0.8.0-BETA` (RTL8852CE/RTL8852BTE AWDL & `-95` join fixes, silent Bluetooth scoreboard coex fix, `VIRTUAL_IF_CREATE`/`DELETE` v1, inline associate passphrase, sparse `SET 129` channel sequences, multichannel ch-6 AP follow / AP-channel peer discovery, and Bridge UUID ABI fallback) were merged back into RTLAirLink v1.1.0. [AirPort_RTW89](https://github.com/FranciumOS-org/AirPort_RTW89)
- **AirPort_RTW88, Realtek-AirPort-Family, and OpenIntelWireless contributors** supplied earlier macOS `IO80211` compatibility references. [AirPort_RTW88](https://github.com/FranciumOS-org/AirPort_RTW88) · [Realtek-AirPort-Family](https://github.com/xnoah222/Realtek-AirPort-Family) · [OpenIntelWireless](https://github.com/OpenIntelWireless/itlwm)
- **Realtek and linux-firmware contributors** supplied the redistributed Realtek firmware images, which retain their original license terms. [linux-firmware](https://git.kernel.org/pub/scm/linux/kernel/git/firmware/linux-firmware.git/)
- **hostap and Mbed TLS contributors** supplied cryptographic/SAE code used for WPA3 support, accompanied by their original license texts. [hostap](https://w1.fi/) · [Mbed TLS](https://github.com/Mbed-TLS/mbedtls)
- **Acidanthera contributors** developed `Lilu`, `MacKernelSDK`, `OpenCore`, and `BlueToolFixup` (with vendored BSD/Capstone/HDE license notices preserved). [Lilu](https://github.com/acidanthera/Lilu) · [MacKernelSDK](https://github.com/acidanthera/MacKernelSDK) · [OpenCorePkg](https://github.com/acidanthera/OpenCorePkg) · [BlueToolFixup](https://github.com/acidanthera/BrcmPatchRAM)
- **OpenCore Legacy Patcher** and **Dhinak G** provide the pinned legacy macOS wireless framework archives (`IOSkywalkFamily`, `IO80211FamilyLegacy`) and `AMFIPass` used on macOS Tahoe. [OpenCore Legacy Patcher](https://github.com/dortania/OpenCore-Legacy-Patcher)
- **thegwchr and contributors** developed `RealtekBluetoothFirmware` (optionally bundled via `--with-bluetooth`), and **Dortania** hosts the pinned `BlueToolFixup` build. [RealtekBluetoothFirmware](https://github.com/thegwchr/RealtekBluetoothFirmware) · [Dortania build](https://github.com/dortania/build-repo/releases/tag/BrcmPatchRAM-6538902)
- **eiyuumiru and Dino-VN ([Mirra](https://github.com/eiyuumiru/Mirra))** created **Mirra**, an optional community project for unlocking Apple's iPhone Mirroring UI on Intel Hackintosh systems (which works seamlessly over RTLAirLink's AWDL RTG transport).
- **Apple** developed macOS, AWDL, AirDrop, Continuity, and the underlying wireless system frameworks.

`RTLAirLink.kext` (+ `RTLAirLinkFront.kext`) and `rtlairlinkctl` are distributed under **`GPL-2.0-only`** ([LICENSE](LICENSE)). `RTLAirBridge.kext` (`Bridge-Source/`), `rtlairlink-rtgd`, and the standalone installer/build tooling (`tools/`, `build.py`, `build.sh`, `Install-RTLAirLink.command`) are distributed under **`AGPL-3.0-only`** ([LICENSES/AGPL-3.0.txt](LICENSES/AGPL-3.0.txt) · [Bridge-Source/LICENSE](Bridge-Source/LICENSE)). Original source notices and vendored license files travel with the corresponding source. [Notices](LICENSES/) · [Modification record](MODIFICATIONS.md)
