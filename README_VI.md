# RTLAirLink

**Wi-Fi 6 (802.11ax), AWDL AirDrop native đạt trên 65 MB/s, đầy đủ hệ sinh thái Apple Continuity (Handoff, Universal Clipboard, Continuity Camera, Instant Hotspot, Sidecar) và iPhone Mirroring 60 fps mượt mà cho card Realtek PCIe trên macOS Tahoe (`x86_64`).**

Được xây dựng bài bản với kiến trúc AWDL radio, đường truyền dữ liệu 802.11ax HE-SU, ghép khung phần cứng A-MPDU / A-MSDU và đồng bộ peer hoàn toàn native cho macOS — mang trọn vẹn hệ sinh thái Apple Continuity (**AirDrop, Handoff, Universal Clipboard, Continuity Camera, Instant Hotspot, Sidecar và iPhone Mirroring**) lên Realtek RTL8852BE trên Hackintosh Intel & AMD.

**Nghiên cứu, thiết kế và triển khai bởi Anh Tài (`xnpty`) — RTLAirLink / Owly.**

[![Ủng hộ qua Ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/taingo) · [Discord](https://discord.com/users/856029147750858793) · [English](README.md)

---

## Hiệu năng thực tế (v1.0.0)

Đo trực tiếp trên phần cứng thật (**Realtek RTL8852BE ↔ iPhone 13**, macOS Tahoe 26, file ~269 MB qua `awdl0`):

| Kịch bản thực tế | Tốc độ (Thực tế / Trên dây) | Chi tiết kết nối |
| --- | --- | --- |
| **AirDrop Mac → iPhone (HTTP/3 QUIC)** | **`65.40 MB/s`** thực tế · **`76.2 MB/s`** wire (`4.12 s`) | 802.11ax HE-SU lên tới `1,200.9 Mbps` (MCS 11) · **`0 / 192,070` gói rớt** |
| **AirDrop Mac → iPhone (HTTP/1.1 TCP)** | **`62.69 MB/s`** thực tế · **`73.1 MB/s`** wire (`4.29 s`) | `99.96%` A-MSDU 3-subframe (`2.999`/MPDU) · **`1 / 196,329` gói rớt** |
| **AirDrop Mac → iPhone (P2P không router)** | **`52.47 MB/s`** thực tế · **`58.6 MB/s`** wire (`5.13 s`) | Truyền trực tiếp không cần Wi-Fi router · `RTT 8 ms` |
| **AirDrop iPhone → Mac (Có & không router)** | **`44.6 – 61.1 MB/s`** thực tế (`49.9 – 70.6 MB/s` wire) | **`0` `Ierrs`** · `0` out-of-order · có và không router nhanh như nhau |
| **iPhone Mirroring** | **Mượt 60 fps** | Auto-RTG tự khóa đủ `16/16` slot AWDL (`0xffff`) qua `rtlairlink-rtgd` |

## Điểm nổi bật trên RTLAirLink v1.0.0

- **AWDL Wi-Fi 6 (802.11ax HE-SU) bật sẵn ngay từ lúc boot:** Khởi động trực tiếp vào chế độ 5 GHz 80 MHz 2×2 HE-SU (`MCS 0–11`, lên tới `1,200.9 Mbps` PHY), tự bật `AC_BE` 4 ms TXOP burst (`HE EDCA`) khi truyền file và tự trả về mặc định khi rảnh — không cần gõ thêm bất kỳ lệnh nào.
- **Tự động fallback thông minh HE (Wi-Fi 6) → VHT80 (Wi-Fi 5 / AC) theo từng thiết bị:** Tự động xác thực máy Apple có Wi-Fi 6 (`HE-SU verified`, `0` overhead ở đường truyền chính), đồng thời tự chuyển mượt sang `VHT80 802.11ac` (`866.7 Mbps`) cho các máy Apple đời cũ chỉ có Wi-Fi 5 — độc lập theo từng peer, không ảnh hưởng máy Wi-Fi 6 chạy song song và miễn nhiễm với nhiễu nhảy kênh ngắn hay sóng yếu.
- **Gom gói vi giây HTTP/3 QUIC (`180 µs`), AWDL RX HE (`GET 570`) & RX BlockAck 128-MPDU an toàn:** Tự gom các gói QUIC đơn lẻ thành đủ 3-subframe A-MSDU (`2.98–3.00` subframes/MPDU) trong khi cho đi thẳng mọi gói ACK/điều khiển (`< 1024 B`). Ở chiều nhận `iPhone → Mac`, khai báo `APPLE80211_IOC_HE_CAPABILITY` (`570`, 40 byte) cho `wifip2pd`, giải mã HE trong TLV 17, đàm phán IEEE 802.11ax ADDBA Extension (`EID 159`) tối đa `128 MPDU` an toàn cho FIFO `192 KB` của RTL8852BE (kiểm tra static BA CAM và tự fallback về `64 MPDU` nếu phát hiện lỗ hổng), loại bỏ hơn `40.000` lần cấp phát heap MLME mỗi giây và giảm `33%` khóa mutex, cùng telemetry lưu lượng TX AWDL cho PCIe interrupt coalescing, firmware throughput offload, CFO tracking và Bluetooth coex FDD.
- **Multichannel AWDL hiệu năng cao, Mesh Roaming (`802.11k/v/r`) & Hoàn thiện dùng hằng ngày:** Chuyển lịch truyền đa kênh sang 2 cụm liên tục `14/16` slot (`0x7F7F`, `87.5%` airtime, cụm `458 ms`, giảm một nửa số lần nhảy kênh `8 → 4 lần/s`), ưu tiên nhảy nội băng `5 GHz`, nối lại nhanh sau S3 sleep/wake, nối `APPLE80211_IOC_POWERSAVE` cho LPS khi rảnh đơn VIF, tích hợp đầy đủ **Mesh Roaming `802.11k / 802.11v / 802.11r`** (giữ `en1` luôn UP khi chuyển AP không rớt TCP, tự nhường khi đang AirDrop, đo RSSI beacon thực bằng EWMA, tự giãn quét 120s cho router đơn và 20s cho Mesh, hỗ trợ `-rtw89noroam`), cùng tuân thủ chặt quy định kênh 5 GHz theo quốc gia (`TR`, `IL`, `JP`, ETSI/CEPT, FCC/APAC).
- **Kiến trúc bảo vệ SRAM / TXBD theo phần cứng chip:** Tự đọc `chip->max_amsdu_limit` để giới hạn an toàn (`4,900 B` / 3 subframes trên `RTL8852BE` FIFO `192 KB`, tự mở lên `7,800 B` / 5 subframes trên chip FIFO lớn), giữ dự phòng `16` slot TXBD cho Wi-Fi `en1`, flush doorbell trước mọi bước thu hồi TXBD (`0` TX drops / `0` treo DMA) và hồi phục ADDBA timeout chỉ trong `500 ms` thay vì bị phạt `5 s`.
- **Đầy đủ Apple Continuity & iPhone Mirroring 60 fps mượt mà (`rtlairlink-rtgd`):** Hỗ trợ trọn bộ **Handoff, Universal Clipboard (sao chép chung), Continuity Camera, Instant Hotspot, Sidecar, AirDrop và iPhone Mirroring** hoạt động tự nhiên qua `en1` + `awdl0` (khi bật kèm Bluetooth). RTG Peer Cache tích hợp trong kext kết hợp dịch vụ nền nhẹ tự động khóa `16/16` slot AWDL (`0xffff`) khi mở iPhone Mirroring và tự nhả sạch khi đóng.

---

## Cài đặt v1.0.0 (Tất-cả-trong-một)

### Cài nhanh bằng 1 lệnh Terminal (khuyên dùng)

~~~bash
curl -fsSL https://github.com/xnpty/RTLAirLink/releases/download/v1.0.0/install-rtlairlink.sh | bash
~~~

Cài kèm luôn bộ kext Bluetooth Realtek USB đã đóng gói sẵn (`BlueToolFixup.kext` + `RealtekBluetoothFirmware.kext` + `-btlfxallowanyaddr` + khóa NVRAM Bluetooth):

~~~bash
curl -fsSL https://github.com/xnpty/RTLAirLink/releases/download/v1.0.0/install-rtlairlink.sh | bash -s -- --with-bluetooth
~~~

### Cài offline / bằng file ZIP

1. Tải và giải nén [RTLAirLink-v1.0.0-x86_64.zip](https://github.com/xnpty/RTLAirLink/releases/download/v1.0.0/RTLAirLink-v1.0.0-x86_64.zip).
2. Mở `Install-RTLAirLink.command`, kiểm tra đúng phân vùng EFI trong bản xem trước rồi gõ `y` để sao lưu và cài.
3. Khởi động lại macOS.

### Bộ cài của chúng tôi tự động xử lý mọi thứ

- **Đóng gói sẵn 100% thành phần đã kiểm chứng:** Gồm `RTLAirLink.kext` (+ `RTLAirLinkFront.kext`), `RTLAirBridge.kext` (đã khóa đúng UUID frontend), `Lilu.kext`, `IOSkywalkFamily.kext`, `IO80211FamilyLegacy.kext`, `AMFIPass.kext`, bộ kext Bluetooth tùy chọn, `rtlairlinkctl`, `rtlairlink-rtgd` và `ocvalidate` — chạy hoàn toàn offline sau khi tải.
- **Sao lưu SHA-256 & tự khôi phục khi có lỗi:** Tự động sao lưu `config.plist` cùng mọi kext bị thay vào `~/Downloads/RTLAirLink-Backups/` và rollback nguyên trạng nếu bước kiểm tra hợp lệ thất bại.
- **Tự cấu hình chuẩn OpenCore:** Xếp đúng thứ tự nạp `Kernel → Add`, chặn `IOSkywalkFamily` (`Exclude`, `MinKernel 23.0.0`), đặt `SecureBootModel = Disabled`, cập nhật `boot-args` (`-amfipassbeta`), rồi kiểm định bằng `ocvalidate`.
- **Tùy chọn cài dịch vụ nền & CLI:** Tự cài `rtlairlink-rtgd` (auto-RTG cho iPhone Mirroring) và công cụ `rtlairlinkctl` (`/usr/local/bin/rtlairlinkctl`).

[Hướng dẫn cài đặt chi tiết, các cờ tùy chọn & cài thủ công](docs/INSTALL.md) · [Ghi chú phát hành đầy đủ](docs/RELEASE_NOTES.md) · [Chi tiết kiểm thử & đo đạc](docs/STATUS.md)

---

## Danh sách card Realtek PCIe hỗ trợ

| Mẫu card | PCI ID (`10ec:xxxx`) | Chuẩn Wi-Fi | Wi-Fi (`en1`) | AirDrop / AWDL (`awdl0`) |
| --- | --- | --- | --- | --- |
| **RTL8852BE** | `10ec:b852`, `10ec:b85b` | Wi-Fi 6 (802.11ax, 2×2, 80 MHz) | **Đã kiểm thử (Verified)** | **Hỗ trợ đầy đủ** (HE-SU tối đa `65.4 MB/s` thực tế / `76.2 MB/s` wire, tự fallback AC, đầy đủ Continuity) |
| **RTL8852BTE** | `10ec:b520` | Wi-Fi 6 (802.11ax, 2×2, 80 MHz) | **Chưa kiểm thử** (đã nhúng driver & FW) | **Phần cứng đủ điều kiện (`chanctx=2`), đang khóa ở `RTL8852B`** — cùng họ `8852B`, cần máy thật để test mở khóa |
| **RTL8852CE** | `10ec:c852` | Wi-Fi 6E (802.11ax, 2×2, 160 MHz) | **Chưa kiểm thử** (đã nhúng driver & FW) | **Phần cứng đủ điều kiện (`chanctx=2`, gen AX), đang khóa ở `RTL8852B`** — cần máy thật để test mở khóa |
| **RTL8851BE** | `10ec:b851` | Wi-Fi 6 (802.11ax, 1×1, 80 MHz) | **Chưa kiểm thử** (đã nhúng driver & FW) | **Không hỗ trợ** (thiếu channel context phần cứng, `chanctx=0`) |
| **RTL8852AE** | `10ec:8852`, `10ec:a85a` | Wi-Fi 6 (802.11ax, 2×2, 80 MHz) | **Chưa kiểm thử** (đã nhúng driver & FW) | **Không hỗ trợ** (firmware thiếu dual channel context / beacon filtering, `chanctx=1`) |
| **RTL8922AE** | `10ec:8922`, `10ec:892b` | Wi-Fi 7 (802.11be, 2×2, 160 MHz) | **Chưa kiểm thử** (đã nhúng driver & FW) | **Chưa mở** (thế hệ Wi-Fi 7 `BE` — hiện đang khóa ở `RTL8852B`) |
| **RTL8922DE** | `10ec:892d`, `10ec:882d`, `10ec:895d` | Wi-Fi 7 (802.11be, 2×2, 160 MHz) | **Chưa kiểm thử** (đã nhúng driver & FW) | **Chưa mở** (thế hệ Wi-Fi 7 `BE` — hiện đang khóa ở `RTL8852B`) |

> **Lưu ý:** Tất cả các card trên đều đã được nhúng sẵn driver `rtw89` và firmware cho Wi-Fi thường (`en1`), nhưng hiện mới kiểm thử thực tế trên `RTL8852BE`. Tính năng AWDL / AirDrop gốc yêu cầu phần cứng có 2 channel context (`support_chanctx_num = 2`), nên `RTL8851BE` và `RTL8852AE` dù là Wi-Fi 6 vẫn không chạy được AWDL. `RTL8852BTE` và `RTL8852CE` có kiến trúc gần nhất với `RTL8852BE` — nếu bạn đang có card này và muốn hỗ trợ test mở khóa AWDL, hãy mở một issue trên GitHub.

**Yêu cầu:** macOS Tahoe 26 (`x86_64`, Intel hoặc AMD) dùng OpenCore và Python 3.9 trở lên.

---

## Kiểm tra, tinh chỉnh & Khôi phục

- **Chạy thử xem trước (không ghi EFI):**
  ~~~bash
  curl -fsSL https://github.com/xnpty/RTLAirLink/releases/download/v1.0.0/install-rtlairlink.sh | bash -s -- --efi /Volumes/EFI --dry-run
  ~~~
- **Kiểm tra kext đã nạp sau khi khởi động lại:**
  ~~~bash
  kmutil showloaded --list-only | grep -Ei 'Lilu|IOSkywalkFamily|IO80211FamilyLegacy|AMFIPass|io\.github\.xnpty\.RTLAirLink|BlueToolFixup|RealtekBluetoothFirmware'
  ~~~
- **Công cụ dòng lệnh (`rtlairlinkctl`):** `sudo rtlairlinkctl log` · `awdl-he on|off` · `awdl-coalesce off|0..500` · `awdl-amsdu auto|3|4|5` · `awdl-txop on|off` · `/usr/local/libexec/rtlairlink-rtgd --status`.
- **Khôi phục EFI:** Bản sao lưu đầy đủ luôn nằm tại `~/Downloads/RTLAirLink-Backups/`. [Hướng dẫn khôi phục](docs/INSTALL.md#recover-the-efi) · [Báo lỗi trên GitHub](https://github.com/xnpty/RTLAirLink/issues/new)

## Build từ mã nguồn

~~~bash
git clone https://github.com/xnpty/RTLAirLink.git
cd RTLAirLink
bash build.sh
~~~

[Hướng dẫn build](docs/BUILD.md) · [Giấy phép (GPLv2)](LICENSE) · [Ghi công & mã nguồn bên thứ ba](CREDITS.md) · [LICENSES/](LICENSES/)
