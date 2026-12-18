# RTLAirLink

**Bộ driver Wi-Fi & Apple Continuity native cho card Realtek PCIe (`rtw89`) trên macOS Tahoe (`x86_64`).**

**RTLAirLink** là bộ driver không dây trọn gói, tự chủ hoàn chỉnh (`RTLAirLink.kext`, `RTLAirBridge.kext`, `rtlairlinkctl` và `rtlairlink-rtgd`) — cài đặt trực tiếp và chạy ngay mà không cần cài thêm driver Wi-Fi nào khác. Được phát triển tiếp từ nền tảng mã nguồn mở Realtek `rtw89` và mở rộng toàn diện với AWDL radio native, đường truyền 802.11ax HE-SU, ghép khung phần cứng A-MPDU / A-MSDU, Mesh Roaming 802.11k/v/r, quản lý nguồn S3 Sleep/Wake, Instant Hotspot 5 GHz WPA3 và cầu nối Bluetooth 5.0 Continuity HCI — mang Wi-Fi native và Apple Continuity lên Hackintosh Intel & AMD:

- **Wi-Fi native macOS:** Đầy đủ Wi-Fi cá nhân (**Open / WPA2 / WPA3 SAE + PMF**), **Wi-Fi doanh nghiệp (`802.1X` / `WPA2-Enterprise` / PEAP / EAP-TLS / EAP-TTLS / eduroam)**, Mesh Roaming `802.11k/v/r`, Dịch vụ Định vị và **S3 Sleep/Wake** hoạt động ổn định.
- **Apple Continuity:** **AirDrop 802.11ax native** (đo thực tế tới `65.4 MB/s` trên RTL8852BE, 2 chiều, có router và không router, `0` PTO / `0` DELBA), **Instant Hotspot 5 GHz WPA3** (nối trực tiếp kể cả khi không mở Cài đặt trên iPhone), **Handoff**, **Universal Clipboard**, **Continuity Camera**, **Sidecar**, **Auto Unlock** và **iPhone Mirroring 60 fps**.
- **Tình trạng hỗ trợ phần cứng:** **RTL8852BE** (Wi-Fi 6) đã được kiểm thử và xác minh đầy đủ trên phần cứng thật (Wi-Fi + AirDrop/Continuity). **RTL8922AE** (Wi-Fi 7) đã được **cộng đồng xác nhận hoạt động Wi-Fi (`802.11ax` tới `1,200 Mbps` MCS 11) và Bluetooth** ([#7](https://github.com/xnpty/RTLAirLink/issues/7); AWDL native thế hệ `BE` đang chờ bringup). **RTL8852CE** (Wi-Fi 6E) và **RTL8852BTE** (Wi-Fi 6) hiện đã được **mở khóa toàn bộ đường truyền AWDL / AirDrop 802.11ax HE-SU & Continuity native** (bao gồm tự mở rộng A-MSDU `7,800 B` trên SRAM `448 KB` của RTL8852CE và vá lỗi nối mạng `-95` của RTL8852BTE) — **rất hoan nghênh cộng đồng dùng RTL8852CE & RTL8852BTE tham gia test và gửi log**. Driver và firmware cho `RTL8851BE`, `RTL8852AE` và `RTL8922DE` cũng đã đóng gói sẵn.

**Nghiên cứu, thiết kế và triển khai bởi Anh Tài (`xnpty`) — RTLAirLink / Owly.**

[![Ủng hộ qua Ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/taingo) · [Discord](https://discord.com/users/856029147750858793) · [English](README.md)

---

## Video minh chứng thực tế (v1.0.0)

Video quay trực tiếp 30 giây không cắt ghép trên **macOS Tahoe 26.7.1 (`25G241`) + Realtek RTL8852BE (`RTLAirLink 1.0.0`)** — hiển thị **Thông tin Hệ thống (`802.11 a/b/g/n/ac/ax`, `Wake On Wireless`, `AirDrop`, `Auto Unlock`)**, gửi **AirDrop 269 MB**, nối **Personal Hotspot 5G** ngay trên menu Wi-Fi và **Continuity Camera** trong Ghi chú:

[![Video minh chứng RTLAirLink v1.0.0](docs/media/demo-v1.0.0.gif)](https://raw.githubusercontent.com/xnpty/RTLAirLink/main/docs/media/demo-v1.0.0.mp4)

[Tải / xem bản nét 720p 30 fps MP4 (H.264, 2.0 MB)](https://raw.githubusercontent.com/xnpty/RTLAirLink/main/docs/media/demo-v1.0.0.mp4)

---

## Hiệu năng thực tế (v1.0.0)

Đo trực tiếp trên phần cứng thật (**Realtek RTL8852BE ↔ iPhone 13**, macOS Tahoe 26.7.1 / `25G241`, qua `awdl0`) trong **môi trường nhiễu sóng thực tế có khoảng 10–20 router 5 GHz và rất nhiều mạng 2.4 GHz xung quanh** (không phải môi trường phòng lab lý tưởng):

| Kịch bản thực tế | Tốc độ (Thực tế / Trên dây) | Chi tiết kết nối & độ ổn định |
| --- | --- | --- |
| **AirDrop Mac → iPhone (HTTP/3 QUIC, router AX)** | **`65.40 MB/s`** thực tế · **`76.2 MB/s`** wire (`4.12 s`) | 802.11ax HE-SU lên tới `1,200.9 Mbps` (MCS 11) · **`0 / 192,070` gói rớt** · `0` PTO |
| **AirDrop Mac → iPhone (HTTP/3 QUIC, router AC)** | **`60.14 – 60.84 MB/s`** thực tế (`3.89 s` phát) | **`0` PTO · `0` blackhole · `0` DELBA** · `2.997 / 3.000` A-MSDU |
| **AirDrop Mac → iPhone (HTTP/1.1 TCP)** | **`62.69 MB/s`** thực tế · **`73.1 MB/s`** wire (`4.29 s`) | `99.96%` A-MSDU 3-subframe (`2.999`/MPDU) · **`1 / 196,329` gói rớt** |
| **AirDrop Mac → iPhone (P2P không router)** | **`51.44 – 61.34 MB/s`** thực tế (`58.6+ MB/s` wire) | Truyền trực tiếp không cần Wi-Fi router · **`0` PTO · `0` DELBA** · `RTT 8 ms` |
| **AirDrop iPhone → Mac (Có & không router)** | **`42.90 – 61.06 MB/s`** thực tế (`49.9 – 70.6 MB/s` wire) | **`0` `Ierrs`** · `0` out-of-order · `0` PTO |
| **Instant Hotspot (5 GHz WPA3 SAE/PMF)** | **Kết nối trong `~480 ms`** | Nối thẳng từ menu Wi-Fi macOS kể cả khi iPhone không mở màn hình Điểm truy cập cá nhân |
| **S3 Sleep & Wake (Ngủ / Thức)** | **Hoạt động ổn định hoàn chỉnh** | Chuẩn `KEV_DL_LINK_ON`, nối lại nhanh `150 ms` & phục hồi Continuity sau `~2 s` |
| **iPhone Mirroring** | **Mượt 60 fps** | Auto-RTG tự khóa đủ `16/16` slot AWDL (`0xffff`) qua `rtlairlink-rtgd` |

## Trọn bộ tính năng Apple trên RTLAirLink v1.1.1

- **Driver Wi-Fi native độc lập 100% & Hỗ trợ đầy đủ Wi-Fi doanh nghiệp (Enterprise):** Hoạt động tự nhiên trên giao diện `en1` + `awdl0` của macOS — đầy đủ Cài đặt Hệ thống, menu Wi-Fi Trung tâm điều khiển, Dịch vụ Định vị, **Open / WPA2-Personal / WPA3-Personal (SAE + PMF)**, **hỗ trợ đầy đủ Wi-Fi doanh nghiệp (802.1X / WPA2-Enterprise / SHA-256 802.1X qua `eapolclient` gốc của macOS: PEAP, EAP-TLS, EAP-TTLS, eduroam, RADIUS công ty/trường học)**, 802.11ax/ac/n, tuân thủ quy định tần số 5 GHz theo quốc gia (`TR`, `IL`, `JP`, ETSI/CEPT, FCC/APAC) và nhận diện mã vùng 802.11d tức thì ngay khi khởi động.
- **AirDrop 802.11ax HE-SU & Kỷ luật khe truyền 0-DELBA:** Khởi động trực tiếp vào 5 GHz 80 MHz 2×2 HE-SU (`MCS 0–11`, lên tới `1,200.9 Mbps` PHY) với `AC_BE` 4 ms TXOP burst (`HE EDCA`), gom gói vi giây HTTP/3 QUIC `180 µs` (`2.997 / 3.000` A-MSDU), chặn phát tràn sang dot-slot (`.`) loại bỏ hoàn toàn `DELBA` và QUIC blackhole trên router chia lịch, đường nhận AWDL RX zero-allocation, `GET 570` HE capability + RX BlockAck `128 MPDU` (`EID 159`) an toàn cho SRAM, và tự động fallback **HE (Wi-Fi 6) → VHT80 (Wi-Fi 5)** độc lập theo từng thiết bị Apple đời cũ.
- **Bộ máy Continuity tích hợp sẵn (`RTLAirBridge.kext`):** Tích hợp sẵn **bộ vá chuẩn Bluetooth 5.0 16 quy tắc cho `bluetoothd`** (vá riêng trong trang nhớ private COW của từng tiến trình; HCI mở rộng chuẩn BT 5.0 + ánh xạ RPA vào Filter Accept List cho chip BT 5.0 bên thứ ba không có Broadcom VSC, giúp NearbyInfo, Instant Hotspot, Handoff, Universal Clipboard, Continuity Camera và Sidecar hoạt động trơn tru) cùng **bộ bảo vệ bản ghi AAAA D2D trong `wifip2pd`** (chống treo AirDrop v2 khi gửi nhiều lượt liên tiếp).
- **Instant Hotspot 5 GHz WPA3 cực ổn định:** Tự nhận diện Apple Personal Hotspot (`bi=100/300`, Apple vendor IE / BSSID cục bộ), xóa sạch BSS color 0 ở phần cứng PHY và bắt tay 802.11ac WPA3-SAE + PMF thành công ngay lần đầu — kể cả khi không mở trang `Cài đặt → Điểm truy cập cá nhân` trên iPhone.
- **S3 Sleep & Wake hoạt động trọn vẹn + Tiết kiệm pin khi rảnh:** Sắp xếp chuẩn trình tự `IO80211Interface::setLinkState()` (`KEV_DL_LINK_ON`) khi thức dậy từ S3, dọn trạng thái scan cũ, quét kênh gần nhất trước (`150 ms`), hỗ trợ `APPLE80211_IOC_POWERSAVE` LPS khi rảnh đơn VIF (tắt bằng `-rtw89nops`), tự động phục hồi Wi-Fi, AirDrop và Continuity mượt mà sau mỗi lần ngủ máy.
- **Mesh Roaming (`802.11k` / `802.11v` / `802.11r`) & Multichannel AWDL hiệu năng cao:** Hỗ trợ đầy đủ Over-the-Air `FT-PSK` / `FT-SAE` giữ `en1` luôn UP khi chuyển điểm phát sóng (tự nhường lúc đang AirDrop, EWMA RSSI thực từ beacon, lọc nhiễu thay đổi độ rộng kênh 3 beacon liên tiếp, giữ chặn quét nền `15 s` khi đang truyền file, tắt bằng `-rtw89noroam`), kết hợp lịch multichannel AWDL 2 cụm `14/16` slot (`0x7F7F`, `87.5%` airtime) và Bluetooth coex FDD xuyên băng tần.
- **Kiến trúc bảo vệ SRAM / TXBD theo phần cứng chip:** Tự điều chỉnh giới hạn A-MSDU theo FIFO từng chip (`4,900 B` / 3 subframes trên chip FIFO nhỏ `192 KB`, tự mở lên `7,800 B` / 5 subframes trên chip FIFO lớn), giữ dự phòng `16` TXBD cho `en1`, thu hồi TXBD nhẹ trước khi xả RPQ — đạt `0` TX drops / `0` treo DMA.

---

## Cài đặt v1.1.1 (Tất-cả-trong-một)

### Cài nhanh bằng 1 lệnh Terminal (khuyên dùng)

~~~bash
curl -fsSL https://github.com/xnpty/RTLAirLink/releases/download/v1.1.1/install-rtlairlink.sh | bash
~~~

Cài kèm luôn bộ kext Bluetooth Realtek USB đã đóng gói sẵn (`BlueToolFixup.kext` + `RealtekBluetoothFirmware.kext` + `-btlfxallowanyaddr` + khóa NVRAM Bluetooth):

~~~bash
curl -fsSL https://github.com/xnpty/RTLAirLink/releases/download/v1.1.1/install-rtlairlink.sh | bash -s -- --with-bluetooth
~~~

### Cài offline / bằng file ZIP

1. Tải và giải nén [RTLAirLink-v1.1.1-x86_64.zip](https://github.com/xnpty/RTLAirLink/releases/download/v1.1.1/RTLAirLink-v1.1.1-x86_64.zip).
2. Mở `Install-RTLAirLink.command`, kiểm tra đúng phân vùng EFI trong bản xem trước rồi gõ `y` để sao lưu và cài.
3. Khởi động lại macOS.

### Bộ cài tự động xử lý mọi thứ

- **Đóng gói sẵn 100% thành phần đã kiểm chứng:** Gồm `RTLAirLink.kext` (+ `RTLAirLinkFront.kext`), `RTLAirBridge.kext` (khóa đúng UUID frontend), các kext nền tảng tương thích macOS (`Lilu.kext`, `IOSkywalkFamily.kext`, `IO80211FamilyLegacy.kext`, `AMFIPass.kext`), bộ kext Bluetooth tùy chọn, `rtlairlinkctl`, `rtlairlink-rtgd` và `ocvalidate` — chạy hoàn toàn offline sau khi tải.
- **Sao lưu SHA-256 & tự khôi phục khi có lỗi:** Tự động sao lưu `config.plist` cùng mọi kext bị thay vào `~/Downloads/RTLAirLink-Backups/` và rollback nguyên trạng nếu kiểm định thất bại.
- **Tự cấu hình chuẩn OpenCore:** Xếp đúng thứ tự nạp `Kernel → Add`, chặn `IOSkywalkFamily` (`Exclude`, `MinKernel 23.0.0`), đặt `SecureBootModel = Disabled`, cập nhật `boot-args` (`-amfipassbeta`), rồi kiểm định bằng `ocvalidate`.
- **Tùy chọn cài dịch vụ nền & CLI:** Tự cài `rtlairlink-rtgd` (auto-RTG cho iPhone Mirroring) và công cụ `rtlairlinkctl` (`/usr/local/bin/rtlairlinkctl`).

[Hướng dẫn cài đặt chi tiết, các cờ tùy chọn & cài thủ công](docs/INSTALL.md) · [Ghi chú phát hành đầy đủ](docs/RELEASE_NOTES.md) · [Chi tiết kiểm thử & đo đạc](docs/STATUS.md)

---

## Danh sách card Realtek PCIe hỗ trợ

**RTL8852BE** (Wi-Fi 6) đã được xác minh đầy đủ trên phần cứng thật, và **RTL8922AE** (Wi-Fi 7) đã được **cộng đồng xác nhận hoạt động Wi-Fi (`en1`) và Bluetooth** ([#7](https://github.com/xnpty/RTLAirLink/issues/7)). **RTL8852BTE** (`10ec:b520`) và **RTL8852CE** (`10ec:c852`) hiện đã được **mở khóa toàn diện cả 11 cổng AWDL 802.11ax HE-SU, RX/TX BlockAck, CAM và Continuity** và sẵn sàng cho cộng đồng kiểm thử trên máy thật.

| Mẫu card | PCI ID (`10ec:xxxx`) | Chuẩn Wi-Fi | Wi-Fi (`en1`) | AirDrop / AWDL (`awdl0`) |
| --- | --- | --- | --- | --- |
| **RTL8852BE** | `10ec:b852`, `10ec:b85b` | Wi-Fi 6 (802.11ax, 2×2, 80 MHz) | **Đã kiểm thử (Verified)** | **Đã kiểm thử đầy đủ** (HE-SU tới `65.4 MB/s` thực tế / `76.2 MB/s` wire, Instant Hotspot, S3 Sleep/Wake, đầy đủ Continuity) |
| **RTL8922AE** | `10ec:8922`, `10ec:892b` | Wi-Fi 7 (802.11be, 2×2, 160 MHz) | **Cộng đồng đã xác nhận** (`802.11ax` tới `1,200 Mbps` MCS 11 trên 5 GHz 80 MHz; BT ổn định 2+ ngày trên `v1.1.0` — [#7](https://github.com/xnpty/RTLAirLink/issues/7)) | **Chưa mở khóa** (phần cứng dual-`chanctx`, `chanctx=2`; các cổng CAM/H2C AWDL thế hệ Wi-Fi 7 `BE` chưa được nối — chờ bringup) |
| **RTL8852BTE** | `10ec:b520` | Wi-Fi 6 (802.11ax, 2×2, 80 MHz) | **Đã mở khóa — Cần tester** (vá lỗi nối mạng `-95` + BT coex) | **Đã mở khóa AWDL AX HE-SU đầy đủ — Cần tester** (mở trọn 11 cổng CAM/BA/RX/TX, cùng kiến trúc dual-`chanctx` với 8852BE) |
| **RTL8852CE** | `10ec:c852` | Wi-Fi 6E (802.11ax, 2×2, 160 MHz) | **Đã mở khóa — Cần tester** (mật khẩu inline + BT coex) | **Đã mở khóa AWDL AX HE-SU đầy đủ — Cần tester** (mở trọn 11 cổng CAM/BA/RX/TX; tự mở lên `7,800 B` A-MSDU 5-subframe & burst `256`-MPDU trên SRAM `448 KB`) |
| **RTL8851BE** | `10ec:b851` | Wi-Fi 6 (802.11ax, 1×1, 80 MHz) | **Cần kiểm thử** (đã nhúng driver & FW) | **Giới hạn phần cứng** (không có dual hardware channel context, `chanctx=0`) |
| **RTL8852AE** | `10ec:8852`, `10ec:a85a` | Wi-Fi 6 (802.11ax, 2×2, 80 MHz) | **Cần kiểm thử** (đã nhúng driver & FW) | **Giới hạn phần cứng** (firmware thiếu dual channel context / beacon filtering, `chanctx=1`) |
| **RTL8922DE** | `10ec:892d`, `10ec:882d`, `10ec:895d` | Wi-Fi 7 (802.11be, 2×2, 160 MHz) | **Cần kiểm thử** (đã nhúng driver & FW) | **Chưa mở khóa** (thế hệ Wi-Fi 7 `BE`, `chanctx=2`; chờ bringup thế hệ `BE` & kiểm thử máy thật) |

*Lưu ý: Stack `IO80211FamilyLegacy` của macOS hiện chỉ hỗ trợ tối đa PHY `802.11ax` (Wi-Fi 6); trên các card Wi-Fi 6E / Wi-Fi 7 (`RTL8852CE`, `RTL8922AE`, `RTL8922DE`), băng tần 6 GHz ở chế độ chỉ nghe (listen-only). Thông tin Hệ thống có thể hiển thị `AirDrop: Được hỗ trợ` trên `RTL8922AE`/`RTL8922DE`, tuy nhiên các cổng CAM/H2C AWDL native hiện mới mở cho `RTL8852BE`, `RTL8852BTE` và `RTL8852CE`.*

> **Mời cộng đồng dùng RTL8852CE & RTL8852BTE tham gia kiểm thử:** Cả hai dòng card nay đã được mở trọn bộ AirDrop 802.11ax HE-SU, S3 Sleep/Wake, Mesh Roaming 802.11k/v/r, Instant Hotspot và BT 5.0 Continuity của RTLAirLink. Nếu bạn đang dùng `RTL8852CE` hoặc `RTL8852BTE` (hoặc `RTL8851BE`/`8852AE`/`8922AE`/`8922DE`), hãy cài thử và mở GitHub Issue kèm `sudo rtlairlinkctl status`, `sudo rtlairlinkctl log` và tốc độ AirDrop đo được!

**Yêu cầu:** macOS Tahoe 26 (`x86_64`, Intel hoặc AMD) dùng OpenCore và Python 3.9 trở lên.

---

## Kiểm tra, tinh chỉnh & Khôi phục

- **Chạy thử xem trước (không ghi EFI):**
  ~~~bash
  curl -fsSL https://github.com/xnpty/RTLAirLink/releases/download/v1.1.1/install-rtlairlink.sh | bash -s -- --efi /Volumes/EFI --dry-run
  ~~~
- **Kiểm tra kext đã nạp sau khi khởi động lại:**
  ~~~bash
  kmutil showloaded --list-only | grep -Ei 'Lilu|IOSkywalkFamily|IO80211FamilyLegacy|AMFIPass|io\.github\.xnpty\.RTLAirLink|BlueToolFixup|RealtekBluetoothFirmware'
  ~~~
- **Công cụ dòng lệnh (`rtlairlinkctl`):** `sudo rtlairlinkctl status` · `sudo rtlairlinkctl log` · `awdl-he on|off` · `awdl-coalesce off|0..500` · `awdl-amsdu auto|3|4|5` · `awdl-txop on|off` · `/usr/local/libexec/rtlairlink-rtgd --status`.
- **Các boot-arg tùy chọn & tinh chỉnh:** `-rtw89nowpa3` · `-rtw89noroam` · `-rtw89nops` · `-rtw89btstrict` · `-owlymc8` / `owlymcslots=2..14` · `-owlynomc` · `-rtlaibt5off` · `-rtlaip2pdnsoff`.
- **Lưu ý quan trọng — không nạp kèm `BroadTek.kext`:** `RTLAirBridge.kext` đã tích hợp sẵn bộ vá `OwlyBT5Patch` + `OwlyP2PDNSPatch` (`OwlyEB1BT5PatchMask = 0xffff` trên `25G241`; bộ lõi Quy tắc 1–9 `0x1ff` đã xác nhận chạy ổn trên `25G342`, kể cả BT onboard AzureWave `13d3:3571`). Nạp đồng thời `BroadTek.kext` và `RTLAirBridge.kext` sẽ xung đột trên `/usr/sbin/bluetoothd` — bộ cài sẽ tự động gỡ `org.franciumos.BroadTek`.
- **Khôi phục EFI:** Bản sao lưu đầy đủ luôn nằm tại `~/Downloads/RTLAirLink-Backups/`. [Hướng dẫn khôi phục](docs/INSTALL.md#recover-the-efi) · [Báo lỗi trên GitHub](https://github.com/xnpty/RTLAirLink/issues/new)

## Build từ mã nguồn

~~~bash
git clone https://github.com/xnpty/RTLAirLink.git
cd RTLAirLink
bash build.sh
~~~

## Giấy phép & Điều khoản Copyleft nghiêm ngặt (`AGPL-3.0-only` & `GPL-2.0-only`)

Bản quyền © 2026 **Anh Tài (`xnpty`) — RTLAirLink / Owly**.

Mỗi thành phần của RTLAirLink được bảo vệ bằng **mức giấy phép copyleft cao nhất hợp lệ về mặt pháp lý**:

| Thành phần | Giấy phép | Toàn văn |
| --- | --- | --- |
| **`RTLAirBridge.kext` (`Bridge-Source/`), `rtlairlink-rtgd`, bộ cài đặt & công cụ đóng gói (`tools/`, `build.py`, `build.sh`, `Install-RTLAirLink.command`)** | **`AGPL-3.0-only`** *(GNU Affero GPL v3.0 — mức copyleft mạnh nhất, chống Tivoization, bảo vệ bằng sáng chế & copyleft mạng)* | [LICENSES/AGPL-3.0.txt](LICENSES/AGPL-3.0.txt) · [Bridge-Source/LICENSE](Bridge-Source/LICENSE) |
| **`RTLAirLink.kext` (+ `RTLAirLinkFront.kext`) & `rtlairlinkctl` (`Source-Build/`)** | **`GPL-2.0-only`** *(mức copyleft cao nhất tương thích hợp pháp với nhân Linux `mac80211`/`cfg80211`/`rtw89`)* | [LICENSE](LICENSE) |

- **Bắt buộc công khai toàn bộ mã nguồn:** Mọi hành vi phân phối lại, fork, đóng gói lại, tích hợp vào bộ EFI dựng sẵn hoặc sản phẩm phái sinh (miễn phí hay thương mại) **bắt buộc** phải công khai đầy đủ mã nguồn tương ứng theo đúng giấy phép (`AGPL-3.0-only` / `GPL-2.0-only`).
- **Bắt buộc giữ nguyên ghi công & lịch sử chỉnh sửa:** Phải giữ nguyên vẹn thông báo bản quyền gốc, các tệp giấy phép, [CREDITS.md](CREDITS.md) và ghi rõ mọi sửa đổi ([MODIFICATIONS.md](MODIFICATIONS.md)).
- **Nghiêm cấm đóng mã nguồn hoặc xóa tên tác giả:** Phân phối bản binary không kèm mã nguồn đầy đủ hoặc gỡ bỏ ghi công tác giả là vi phạm `AGPL-3.0-only` / `GPL-2.0-only` và tự động chấm dứt quyền phân phối.

[Hướng dẫn build](docs/BUILD.md) · [Giấy phép Driver (`GPL-2.0-only`)](LICENSE) · [Giấy phép Bridge & Công cụ (`AGPL-3.0-only`)](LICENSES/AGPL-3.0.txt) · [Ghi công & nguồn gốc mã nguồn mở](CREDITS.md) · [LICENSES/](LICENSES/)
