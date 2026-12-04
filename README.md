# Penunjuk Arah Kiblat Digital — ESP32 + HMC5883L + OLED

Alat kecil yang menunjukkan arah kiblat dengan tepat: kompas digital membaca
medan magnet bumi, ESP32 menghitung sudutnya terhadap arah kiblat, lalu layar
OLED menampilkan heading + panah penunjuk dan buzzer berbunyi saat arah sudah
tepat.

🎬 Video demo: https://www.youtube.com/shorts/VuCYNpJCXDw

## Kenapa alat ini dibuat

Arah kiblat dari Bandung adalah **295,2° dari utara sejati** (barat laut,
sekitar 8.030 km ke Ka'bah). Tanpa alat, arah biasanya ditebak dari ingatan —
dan penelitian arah kiblat masjid di Bandung Wetan menemukan masjid yang
meleset sampai **7°6'**. Alat ini menutup selisih itu sampai dalam **3°**.

## Cara kerja

1. **Kalibrasi** — saat dinyalakan, alat meminta kamu memutarnya satu putaran
   penuh selama 20 detik. Dari nilai minimum dan maksimum medan magnet sumbu
   X dan Y, alat menghitung offset kalibrasi (koreksi hard-iron).
2. **Baca kompas** — HMC5883L (magnetometer 3-axis) membaca medan magnet
   tiap 100 ms; heading dihitung dari `atan2(Y, X)` lalu dikoreksi dengan
   deklinasi magnetik.
3. **Hitung selisih** — ESP32 menghitung selisih sudut terpendek ke arah
   kiblat (rentang −180°..+180°; positif = kiblat di kanan).
4. **Tampilkan + bunyikan** — OLED menampilkan heading, selisih, dan panah
   penunjuk arah kiblat. Kalau selisih sudah dalam toleransi 3°, buzzer
   berbunyi tiap 1 detik dan layar menampilkan "PAS - KIBLAT!".

## Wiring

| Modul | Pin modul | Pin ESP32 / rel |
|-------|-----------|-----------------|
| HMC5883L | VCC | 3V3 |
| HMC5883L | GND | GND |
| HMC5883L | SDA | GPIO21 |
| HMC5883L | SCL | GPIO22 |
| OLED SSD1306 | VCC | 3V3 |
| OLED SSD1306 | GND | GND |
| OLED SSD1306 | SDA | GPIO21 (bus I2C yang sama) |
| OLED SSD1306 | SCL | GPIO22 (bus I2C yang sama) |
| Buzzer aktif | + | GPIO25 |
| Buzzer aktif | − | GND |

Kedua modul I2C berbagi bus yang sama (SDA GPIO21, SCL GPIO22). ESP32
dicatu 5V via USB; 3V3 untuk kedua modul diambil dari regulator ESP32.

![Skema](schematic.png)

## Konfigurasi (di atas sketch)

| Konstanta | Nilai default | Keterangan |
|-----------|---------------|------------|
| `QIBLA_AZIMUTH_DEG` | 295,2 | Arah kiblat dari utara sejati — **ganti sesuai kotamu** (Jakarta 295,2°; Surabaya 294,0°; Medan 292,8°) |
| `MAGNETIC_DECLINATION_DEG` | 0,9 | Deklinasi magnetik Bandung 2026 — cek nilai kotamu di kalkulator deklinasi (WMM) |
| `TOLERANCE_DEG` | 3,0 | Selisih yang masih dianggap "tepat" |
| `CALIBRATION_TIME_MS` | 20000 | Durasi kalibrasi saat dinyalakan |
| `OLED_I2C_ADDRESS` | 0x3C | Alamat I2C OLED SSD1306 |
| `BUZZER_PIN` | 25 | Buzzer aktif HIGH |

## Kompilasi terverifikasi

- Board: ESP32 DevKit (`esp32:esp32:esp32`)
- Arduino CLI 1.6.0, ESP32 core 4.0.0
- **Sketch 335.929 byte (25%)** dari program storage, **RAM 24.856 byte (7%)**
- Library: Adafruit HMC5883 Unified 1.2.4, Adafruit Unified Sensor 1.1.15,
  Adafruit SSD1306 2.5.18, Adafruit GFX Library 2.0.0 (semua ada di folder
  `libraries/` — ekstrak ke folder `libraries` Arduino IDE kamu)

## Catatan penting

- **Kalibrasi wajib tiap kali pindah lokasi** — medan magnet di tiap tempat
  berbeda (besi di sekitar, speaker, dan lain-lain menggeser pembacaan).
- Jauhkan dari magnet dan logam besar saat kalibrasi dan pemakaian.
- Deklinasi magnetik berubah sedikit tiap tahun; perbarui angkanya bila
  memakai alat ini bertahun-tahun kemudian.

## Lisensi

MIT — lihat [LICENSE](LICENSE).
