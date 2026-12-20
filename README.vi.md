# Pico Page VietNam

<p align="left">
  <a href="README.md">English</a> · <strong>Tiếng Việt</strong>
</p>

**Đọc sách của riêng bạn, mở máy lên là đọc tiếp đúng trang đang dở.**

Firmware đọc sách mã nguồn mở dành riêng cho **Read Pico** (`ESP32-S3`, màn hình E-Ink 4.7" 684×1216, 16 MB Flash, 8 MB PSRAM, 3 phím cảm ứng K1/K2/K3). Chép trực tiếp tệp EPUB hoặc TXT vào thẻ nhớ để đọc ngoại tuyến không phân tâm, hoặc đồng bộ chính xác vị trí đọc với KOReader.

[Web Flasher](https://trantrungkienvt.github.io/pico-page-vietnam/) · [Bản phát hành (EN / VI)](https://github.com/trantrungkienvt/pico-page-vietnam/releases) · [OTA Manifest](https://raw.githubusercontent.com/trantrungkienvt/pico-page-vietnam/gh-pages/manifest.json)

<p align="center">
  <a href="docs/screenshots/readme-gallery-1.png">
    <img src="docs/screenshots/readme-gallery-1.png" width="880" alt="Pico Page VietNam 2.0.0: Thư viện, Trang đọc, Công cụ đọc và Xem trước bố cục trực tiếp">
  </a>
</p>
<p align="center">Thư viện · Trang đọc · Công cụ đọc (Chế độ tối) · Xem trước bố cục trực tiếp</p>

<p align="center">
  <a href="docs/screenshots/readme-gallery-2.png">
    <img src="docs/screenshots/readme-gallery-2.png" width="880" alt="Pico Page VietNam 2.0.0: Nhảy nhanh, Thống kê đọc sách, Nguồn & Ngủ và Màn hình khóa Ghép bìa tủ sách">
  </a>
</p>
<p align="center">Nhảy nhanh · Thống kê đọc sách · Nguồn &amp; Ngủ · Màn hình khóa Ghép bìa tủ sách</p>

<p align="center">
  <a href="docs/screenshots/readme-gallery-3.png">
    <img src="docs/screenshots/readme-gallery-3.png" width="880" alt="Pico Page VietNam 2.0.0: Đồng bộ KOReader, Phím & Cảm ứng, Đầu & Chân trang, và Trình quản lý tệp">
  </a>
</p>
<p align="center">Đồng bộ KOReader · Phím &amp; Cảm ứng · Đầu &amp; Chân trang · Trình quản lý tệp</p>

> [!NOTE]
> **Pico Page VietNam** được tùy biến tối ưu riêng cho **Read Pico** (tác giả **kientran**). Trang [Web Flasher](https://trantrungkienvt.github.io/pico-page-vietnam/) hỗ trợ nạp bản `2.0.0` mới nhất hoặc quay lại bất kỳ bản cũ nào (`1.0.0+`). Máy đã cài Pico Page VietNam có thể cập nhật trực tiếp qua Wi-Fi tại **Settings → Firmware Update**.

## Có gì mới ở bản 2.0.0

- Làm mới toàn bộ giao diện theo phong cách **Literata Duo** gọn gàng, độ tương phản cao và đồng nhất mọi màn hình.
- Gộp thanh chuyển mục trong trình đọc thành 1 hàng (`Contents · Layout · Sync · Mode`), mở rộng Live Preview và hỗ trợ lật trang xoay vòng.
- Ra mắt màn hình khóa **Bookshelf Collage** ghép bìa sách thật nghiêng 15° kèm tùy chọn **Recent / Random**, tiêu đề riêng và xem trước trực tiếp.
- Nâng cấp **File Explorer** đầy đủ thao tác: **Copy / Paste**, **Move**, **Rename**, **New Folder** và **Delete**.
- Bổ sung menu thả xuống cho Header & Footer, lưu tiến độ theo tên tệp rõ ràng trong `PicoPage/books/` (tương thích dữ liệu cũ).
- Cập nhật **Help** chuẩn phần cứng Read Pico (`K1/K2/K3`, lưới `3×3`), sửa lỗi canh giữa Quick Jump và lỗi cắt chữ ở Lịch năm, Thống kê sách & Giới thiệu.

## Tính năng nổi bật

- **Literata Duo & Đọc ngoại tuyến**: Bộ chữ **Literata Regular & Bold (OFL 1.1)** sắc nét; đọc EPUB/TXT, Popup chú thích nổi, **Dark Mode** êm mắt, **Quick Jump** và xem trước trực tiếp 2 chế độ **Publisher / Uniform**.
- **Màn hình khóa & Pin bền bỉ**: 5 chế độ màn hình chờ (**Bìa sách**, **Giữ nguyên trang**, **Tối giản**, **Ảnh/PNG tùy chọn**, **Bookshelf Collage**); ngủ 2 tầng **Auto Sleep** (`0–60 phút`) và **Auto Power Off** (`0–360 phút`).
- **Tối ưu hiển thị E-Ink**: 3 chế độ làm mới (**Clear**, **Balanced** 16 mức xám, **Fast**), chỉnh chu kỳ full refresh (`0–30 trang`), giữ tĩnh Header & Footer khi lật trang và tự ngắt cao áp.
- **Đầu/Chân trang & Thống kê**: Tùy biến tiêu đề, đồng hồ UTC+7, tiến độ, pin qua menu droplist; theo dõi biểu đồ 7 ngày, lịch nhiệt năm/tháng và số liệu từng cuốn.
- **Tùy biến phím & Cảm ứng**: Gán lại 3 phím cảm ứng dưới (`K1 Trái`, `K2 Giữa` về Thư viện, `K3 Phải`) và toàn bộ lưới chạm `3×3` khi đọc.
- **Quản lý tệp & Kết nối**: **File Explorer** trọn bộ, tải font qua Wi-Fi (tới 6 font fallback), truyền sách USB/Wi-Fi, **KOReader Sync**, từ điển **StarDict** và cập nhật **OTA**.

## Bắt đầu nhanh

1. Kết nối **Read Pico** với máy tính bằng cáp USB dữ liệu và mở [Web Flasher](https://trantrungkienvt.github.io/pico-page-vietnam/) bằng Chrome hoặc Edge.
2. Nếu cài lần đầu từ firmware gốc, chọn **Full Clean Install (Erase Flash)**; máy đã cài Pico Page VietNam `1.0.0+` có thể cập nhật thẳng qua Wi-Fi tại **Settings → Firmware Update**.
3. Chép sách EPUB/TXT vào thư mục `Books/` trên thẻ nhớ (qua đầu đọc thẻ, USB Transfer hoặc Wi-Fi Transfer).

```text
Thẻ nhớ TF/
├── Books/          Tệp EPUB và TXT (hỗ trợ thư mục con)
├── Fonts/          Font TTF / OTF bổ sung & font tải về
├── LockScreens/    Ảnh nền màn hình chờ PNG / JPEG tùy chọn
├── Dictionaries/   Từ điển StarDict tùy chọn
└── PicoPage/       Cài đặt, tiến độ đọc (PicoPage/books/<Tên sách>/), bộ nhớ đệm & nhật ký
```

> [!IMPORTANT]
> Thiết bị không hỗ trợ tháo/lắp nóng thẻ nhớ — hãy tắt nguồn hoặc khởi động lại máy sau khi tháo/lắp thẻ TF.

## Tự biên dịch trên máy tính (Windows / ESP-IDF v6.1)

```powershell
$env:PICO_PAGE_CLEAN_VERSION = "1"
. "C:\Espressif\tools\Microsoft.v6.1.PowerShell_profile.ps1"
idf.py -C firmware build
```

Chạy máy ảo trên Windows (MSYS2 UCRT64):

```powershell
.\run_simulator.bat
```

## Ghi nhận & Giấy phép

**Pico Page VietNam** được tùy biến từ [Pico Page](https://picopage.wulu.zone/) (giấy phép [GPL-3.0-or-later](LICENSE) kèm ngoại lệ liên kết ESP-IDF), xây dựng trên [ESP-IDF](https://github.com/espressif/esp-idf), epdiy và tham khảo KOReader/CREngine. Bộ chữ mặc định **Literata** tuân theo giấy phép [SIL OFL 1.1](https://scripts.sil.org/OFL).
