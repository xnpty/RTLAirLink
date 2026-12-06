# Credits and open-source references

## Independent RTLAirLink / Owly implementation

**RTLAirLink** is an independent, standalone macOS Wi-Fi (`rtw89`) and Apple Continuity driver suite — **not** an auxiliary kext or dependent add-on to any other macOS Wi-Fi driver project.

**Anh Tài (`xnpty`, previously `taingo936-ui`)** researched, designed, and developed RTLAirLink's standalone macOS Wi-Fi integration, native AWDL / 802.11ax HE-SU AirDrop transport, 802.11k/v/r Mesh roaming, S3 sleep/wake power management, 5 GHz WPA3 Instant Hotspot handling, Bluetooth 5.0 `bluetoothd` HCI/RPA Continuity bridge, `wifip2pd` D2D AAAA guard, event bridge, and tooling in the Owly/RTLAirLink project. Cite RTLAirLink and Anh Tài when crediting this implementation. [Original v0.1.0 release](https://github.com/xnpty/RTLAirLink/releases/tag/v0.1.0) · [Published source revision](https://github.com/xnpty/RTLAirLink/commit/9233bd6baeefb8a750e1f6c15f88db9415062d86)

## Open-source references and third-party components

RTLAirLink does **not** depend on external Realtek macOS driver projects. The following open-source projects are acknowledged strictly as references or vendored/redistributed third-party components under their respective licenses:

- **Realtek and Linux wireless contributors** developed the Linux `rtw89` driver core and wireless headers, preserved under their original license notices. [Linux rtw89](https://github.com/torvalds/linux/tree/master/drivers/net/wireless/realtek/rtw89)
- **Realtek and linux-firmware contributors** supplied the redistributed Realtek firmware images, which retain their original license terms. [linux-firmware](https://git.kernel.org/pub/scm/linux/kernel/git/firmware/linux-firmware.git/)
- **hostap and Mbed TLS contributors** supplied cryptographic/SAE code used for WPA3 support, accompanied by their original license texts. [hostap](https://w1.fi/) · [Mbed TLS](https://github.com/Mbed-TLS/mbedtls)
- **Acidanthera contributors** developed `Lilu`, `MacKernelSDK`, `OpenCore`, and `BlueToolFixup` (with vendored BSD/Capstone/HDE license notices preserved). [Lilu](https://github.com/acidanthera/Lilu) · [MacKernelSDK](https://github.com/acidanthera/MacKernelSDK) · [OpenCorePkg](https://github.com/acidanthera/OpenCorePkg) · [BlueToolFixup](https://github.com/acidanthera/BrcmPatchRAM)
- **OpenCore Legacy Patcher** and **Dhinak G** provide the pinned legacy macOS wireless framework archives (`IOSkywalkFamily`, `IO80211FamilyLegacy`) and `AMFIPass` used on macOS Tahoe. [OpenCore Legacy Patcher](https://github.com/dortania/OpenCore-Legacy-Patcher)
- **thegwchr and contributors** developed `RealtekBluetoothFirmware` (optionally bundled via `--with-bluetooth`), and **Dortania** hosts the pinned `BlueToolFixup` build. [RealtekBluetoothFirmware](https://github.com/thegwchr/RealtekBluetoothFirmware) · [Dortania build](https://github.com/dortania/build-repo/releases/tag/BrcmPatchRAM-6538902)
- **eiyuumiru and Dino-VN ([Mirra](https://github.com/eiyuumiru/Mirra))** created **Mirra**, an optional community project for unlocking Apple's iPhone Mirroring UI on Intel Hackintosh systems (which works seamlessly over RTLAirLink's standalone AWDL RTG transport).
- **Open-source macOS Wi-Fi references:** Prior community macOS `IO80211` / Realtek driver research — including `OpenIntelWireless/itlwm`, `Realtek-AirPort-Family`, `AirPort_RTW88`, and `AirPort_RTW89` — served purely as historical references for macOS `IO80211` integration and OpenCore setup conventions.
- **Apple** developed macOS, AWDL, AirDrop, Continuity, and the underlying wireless system frameworks.

The RTLAirLink driver and bridge are distributed under GPLv2. Original source notices and vendored license files travel with the corresponding source. [License](LICENSE) · [Notices](LICENSES/) · [Modification record](MODIFICATIONS.md)
