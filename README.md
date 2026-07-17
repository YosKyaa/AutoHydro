# AutoHydro Control System V1

Prototype **Industrial Smart Dosing System** berbasis ESP32 untuk mengotomatisasi proses pengisian air, dosing nutrisi, pengadukan, dan transfer cairan. Sistem dapat dipantau dan dikendalikan melalui dashboard web secara real-time menggunakan Firebase Realtime Database.

Project ini dibuat sebagai bagian dari Ujian Akhir Semester mata kuliah Internet of Things dan mengangkat penerapan IoT pada bidang **smart farming** serta otomasi sederhana.

## Fitur

- Monitoring level cairan menggunakan HC-SR04.
- Monitoring suhu dan kelembapan menggunakan DHT11.
- Tampilan lokal melalui LCD I2C 16×2.
- Empat aktuator melalui modul relay active LOW.
- State machine untuk menjalankan proses otomatis secara berurutan.
- Mode operasi `AUTO`, `MANUAL`, dan `IDLE`.
- Monitoring dan kontrol melalui Firebase Realtime Database.
- Dashboard web responsif untuk komputer dan smartphone.
- Firebase stream untuk menerima perintah tanpa polling berulang.
- Moving average lima sampel untuk menstabilkan pembacaan HC-SR04.
- WiFiManager untuk konfigurasi jaringan tanpa menulis SSID dan password di firmware.
- Timing berbasis `millis()` untuk proses utama.

## Arsitektur Sistem

```mermaid
flowchart LR
    U[HC-SR04] --> E[ESP32]
    D[DHT11] --> E
    E --> L[LCD I2C 16x2]
    E --> R[Modul 4 Relay]
    R --> PA[Pump A]
    R --> PN[Pump Nutrisi]
    R --> AG[Agitator]
    R --> PB[Pump B]
    E <-->|Wi-Fi| F[Firebase Realtime Database]
    F <-->|Monitoring dan kontrol| W[Dashboard Web]
```

Alur komunikasi:

```text
Sensor → ESP32 → Wi-Fi → Firebase → Dashboard
Dashboard → Firebase → ESP32 → Relay/Aktuator
```

## Perangkat Keras

| Komponen | Jumlah | Fungsi |
|---|---:|---|
| ESP32 Development Board | 1 | Pusat kendali dan koneksi Wi-Fi |
| HC-SR04 | 1 | Membaca jarak permukaan/level cairan |
| DHT11 | 1 | Membaca suhu dan kelembapan |
| LCD I2C 16×2 | 1 | Menampilkan informasi lokal |
| Modul relay 4 kanal | 1 | Mengendalikan empat aktuator |
| Pump A | 1 | Mengisi air ke wadah pencampuran |
| Pump Nutrisi | 1 | Memasukkan cairan nutrisi |
| Agitator | 1 | Mengaduk air dan nutrisi |
| Pump B | 1 | Mentransfer campuran ke tangki target |
| Catu daya aktuator | 1 | Menyuplai pompa dan pengaduk |
| Selang dan wadah | Secukupnya | Jalur serta tempat cairan |

## Konfigurasi Pin ESP32

| Komponen | Pin ESP32 | Keterangan |
|---|---:|---|
| HC-SR04 Trigger | GPIO 18 | Output trigger |
| HC-SR04 Echo | GPIO 19 | Input echo melalui penyesuai level 3,3 V |
| DHT11 Data | GPIO 4 | Data suhu dan kelembapan |
| Relay Pump A | GPIO 32 | Active LOW |
| Relay Pump B | GPIO 33 | Active LOW |
| Relay Pump Nutrisi | GPIO 26 | Active LOW |
| Relay Agitator | GPIO 27 | Active LOW |
| LCD SDA | GPIO 21 | Jalur data I2C default ESP32 |
| LCD SCL | GPIO 22 | Jalur clock I2C default ESP32 |

> HC-SR04 umumnya menghasilkan sinyal Echo 5 V. Gunakan voltage divider atau level shifter sebelum menghubungkannya ke GPIO ESP32 yang bekerja pada logika 3,3 V.

## Cara Kerja Mode AUTO

```mermaid
flowchart TD
    A[BOOT] --> B[IDLE]
    B --> C{Mode AUTO dan jarak ≥ 6 cm?}
    C -- Tidak --> B
    C -- Ya --> D[Pump A ON 15 detik]
    D --> E[Pump Nutrisi ON 2 detik]
    E --> F[Agitator ON 10 detik]
    F --> G[Pump B ON]
    G --> H{Jarak ≤ 3,7 cm?}
    H -- Tidak --> G
    H -- Ya --> I[Pump B OFF]
    I --> B
```

Urutan state:

| State | Aktivitas | Kondisi Berikutnya |
|---|---|---|
| `STATE_BOOT` | Inisialisasi sistem | Setelah 2 detik |
| `STATE_IDLE` | Semua relay mati dan level dipantau | Mode AUTO dan jarak ≥ 6 cm |
| `STATE_PUMP_A` | Pump A mengisi air | Setelah 15 detik |
| `STATE_PUMP_NUTRISI` | Pompa melakukan dosing nutrisi | Setelah 2 detik |
| `STATE_AGITATOR` | Agitator mencampurkan cairan | Setelah 10 detik |
| `STATE_PUMP_B` | Pump B mentransfer cairan | Jarak ≤ 3,7 cm |
| `STATE_MANUAL` | Relay mengikuti tombol dashboard | Mode diganti ke AUTO atau IDLE |

Nilai `6 cm` dan `3,7 cm` merupakan nilai prototype. Kalibrasikan kembali sesuai posisi sensor dan tinggi tangki yang digunakan.

## Mode Operasi

### AUTO

Menjalankan seluruh urutan pengisian, dosing, pengadukan, dan transfer secara otomatis menggunakan state machine.

### MANUAL

Memungkinkan pengguna menghidupkan atau mematikan Pump A, Pump Nutrisi, Agitator, dan Pump B melalui dashboard.

### IDLE

Menghentikan proses dan mematikan seluruh relay. Pembacaan sensor serta pengiriman data monitoring tetap berjalan.

## Struktur Project

```text
Smart-Dosing-System/
├── app/
│   └── app.ino              # Firmware ESP32
├── index.html               # Dashboard Firebase utama
├── autohydro-demo.html      # Tampilan statis untuk dokumentasi
├── .gitignore
└── README.md
```

## Kebutuhan Software

- Arduino IDE 2.x atau Arduino CLI.
- ESP32 board package.
- Browser modern.
- Akun dan project Firebase.

Library Arduino yang digunakan:

- `Wire`
- `LiquidCrystal_I2C`
- `DHT sensor library`
- `WiFiManager`
- `Firebase Arduino Client Library for ESP8266 and ESP32` (`Firebase_ESP_Client`)

Pastikan dependency library, seperti Adafruit Unified Sensor jika diminta DHT library, juga telah terpasang.

## Instalasi Firmware

1. Install Arduino IDE dan board package ESP32.
2. Install seluruh library yang tercantum di atas melalui Library Manager.
3. Buka `app/app.ino`.
4. Pilih board **ESP32 Dev Module**.
5. Pilih port ESP32.
6. Sesuaikan Firebase API Key dan Database URL pada firmware.
7. Compile dan upload program.
8. Buka Serial Monitor pada baud rate `115200`.

## Konfigurasi Wi-Fi

Firmware menggunakan WiFiManager. Saat belum memiliki konfigurasi Wi-Fi tersimpan, ESP32 membuat access point:

```text
AutoHydro_AP
```

Langkah konfigurasi:

1. Nyalakan ESP32.
2. Hubungkan smartphone atau laptop ke `AutoHydro_AP`.
3. Buka captive portal yang muncul. Jika tidak muncul, buka alamat `192.168.4.1`.
4. Pilih jaringan Wi-Fi dan masukkan password.
5. ESP32 menyimpan konfigurasi dan mencoba terhubung.

## Konfigurasi Firebase

1. Buat project melalui Firebase Console.
2. Aktifkan **Realtime Database**.
3. Aktifkan **Anonymous Authentication** karena firmware menggunakan anonymous sign-up.
4. Buat Web App untuk memperoleh konfigurasi dashboard.
5. Sesuaikan konfigurasi Firebase pada `app/app.ino` dan `index.html`.
6. Atur Realtime Database Rules sesuai kebutuhan.

> Dashboard utama saat ini belum memiliki halaman login pengguna. Jangan menggunakan public write rules untuk deployment nyata karena pihak lain dapat mengirim perintah ke aktuator. Untuk penggunaan di luar demonstrasi lokal, tambahkan Firebase Authentication dan batasi penulisan node `control` hanya untuk akun yang berwenang.

## Struktur Firebase

```text
dosing_system/
├── jarak
├── suhu
├── kelembapan
├── status
├── state
├── pump_status/
│   ├── water
│   ├── nutrient
│   ├── agitator
│   └── pumpB
└── control/
    ├── mode
    ├── waterPump
    ├── nutrientPump
    ├── agitator
    └── pumpB
```

## Menjalankan Dashboard Utama

Dashboard utama terhubung ke Firebase dan digunakan untuk monitoring serta kontrol alat.

1. Pastikan konfigurasi Firebase di `index.html` sesuai project.
2. Jalankan folder melalui web server lokal, misalnya ekstensi **Live Server** di VS Code.
3. Buka `index.html` melalui alamat yang diberikan Live Server.
4. Pastikan ESP32 dan komputer memiliki akses internet.
5. Periksa apakah data sensor, status, dan mode tampil.

Jangan membuka dashboard menggunakan kredensial atau Database Rules produksi yang tidak aman.

## Tampilan Dokumentasi

`autohydro-demo.html` adalah halaman standalone dengan data simulasi untuk screenshot laporan atau mockup poster. Halaman ini:

- Tidak terhubung ke Firebase.
- Tidak mengendalikan perangkat.
- Tidak membutuhkan ESP32 atau internet.
- Menampilkan level tangki, state AUTO, suhu, kelembapan, aktuator, dan data stream simulasi.

Buka langsung:

```text
autohydro-demo.html
```

Tampilan memiliki label **“Mode dokumentasi — data simulasi”** agar tidak dianggap sebagai hasil pengukuran aktual.

## Informasi LCD

LCD berganti halaman setiap tiga detik:

1. Status/state AutoHydro.
2. Jarak permukaan cairan.
3. Suhu dan kelembapan.

Alamat LCD default pada firmware adalah `0x27`. Gunakan I2C scanner dan sesuaikan kode apabila modul menggunakan alamat berbeda.

## Interval Sistem

| Proses | Interval/Durasi |
|---|---:|
| Pembacaan HC-SR04 | 500 ms |
| Pembacaan DHT11 | 2 detik |
| Update Firebase | 2 detik |
| Pergantian halaman LCD | 3 detik |
| Boot screen | 2 detik |
| Pump A | 15 detik |
| Pump Nutrisi | 2 detik |
| Agitator | 10 detik |

## Pengujian yang Disarankan

- Pembacaan HC-SR04 pada beberapa jarak aktual.
- Pembacaan DHT11 dibandingkan alat referensi.
- Pengujian masing-masing relay dalam mode MANUAL.
- Pengujian seluruh urutan mode AUTO.
- Pengujian mode IDLE untuk memastikan relay mati.
- Pengujian perubahan mode saat siklus berlangsung.
- Pengujian tampilan LCD.
- Pengujian dashboard dan latensi Firebase.
- Pengujian reconnect Wi-Fi.
- Pengujian catu daya saat pompa bekerja.

## Keselamatan

- Gunakan pompa DC tegangan rendah untuk prototype.
- Jangan menyuplai pompa langsung dari pin ESP32.
- Gunakan catu daya aktuator yang sesuai dengan arus pompa.
- Pastikan relay mendukung tegangan serta arus beban.
- Jangan menjalankan pompa dalam kondisi kering.
- Periksa kebocoran selang sebelum menyalakan rangkaian.
- Jauhkan ESP32, relay, dan sambungan listrik dari cipratan air.
- Pastikan seluruh relay OFF sebelum pemasangan atau pelepasan selang.
- Gunakan pembagi tegangan atau level shifter pada Echo HC-SR04.
- Prototype belum memiliki seluruh proteksi sistem industri; selalu awasi alat selama beroperasi.

## Keterbatasan

- Volume nutrisi ditentukan berdasarkan waktu, bukan pembacaan volume aktual.
- Belum tersedia sensor pH, EC, atau TDS.
- Debit pompa dapat berubah karena tegangan, ketinggian, dan kondisi selang.
- Kontrol dashboard belum menggunakan login pengguna.
- Sistem bergantung pada Wi-Fi dan Firebase untuk kontrol jarak jauh.
- Firmware saat ini belum memiliki state error, timeout Pump B, dan seluruh interlock keselamatan industri.

## Pengembangan Selanjutnya

- Menambahkan sensor pH, EC, dan TDS.
- Mengkalibrasi debit pompa dalam mililiter per detik.
- Menambahkan emergency stop dan timeout aktuator.
- Menambahkan interlock agar pompa tertentu tidak aktif bersamaan.
- Menambahkan histori dosing dan jumlah siklus.
- Menambahkan notifikasi level, error sensor, dan kegagalan pompa.
- Menambahkan autentikasi pengguna serta Firebase Security Rules.
- Menambahkan penyimpanan lokal ketika internet terputus.
- Membuat casing elektronik tahan percikan dan tata kabel yang lebih aman.

## Tim

| No. | Nama | NPM |
|---:|---|---|
| 1 | Muhammad Abdul Rofiq | 092023090110 |
| 2 | Abdul Fattah Rizieq | 092023090288 |
| 3 | Dicky Ahmad Saputra | 210111471012 |
| 4 | Rizal Fathon | 092023090184 |
| 5 | Yosua Immanuel Hizkya Kristiawan | 092023090296 |

## Lisensi dan Penggunaan

Project ini dibuat untuk keperluan pendidikan dan demonstrasi UAS Internet of Things. Gunakan dengan pengawasan dan sesuaikan sistem pengaman sebelum diterapkan pada perangkat nyata atau lingkungan produksi.
