/*
 * Video YouTube (Short): https://www.youtube.com/shorts/VuCYNpJCXDw
 * Channel: Sagalana — https://www.youtube.com/@sagalana8347
 */

// PenunjukArahKiblat.ino — Penunjuk arah kiblat digital
// ESP32 + kompas HMC5883L + layar OLED SSD1306 + buzzer.
//
// Cara kerja:
//   1. Saat dinyalakan, alat meminta kalibrasi: putar alat perlahan satu
//      putaran penuh selama 20 detik supaya kompas mengukur nilai minimum
//      dan maksimum medan magnet di sumbu X dan Y.
//   2. Setelah kalibrasi, alat membaca heading (arah hadap alat) dari
//      magnetometer, lalu menambahkan koreksi deklinasi magnetik.
//   3. Alat menghitung selisih sudut ke arah kiblat dan menampilkannya
//      di OLED beserta panah penunjuk. Kalau selisih sudah dalam toleransi,
//      buzzer berbunyi dan layar menampilkan "PAS - KIBLAT!".
//
// Konfigurasi kota (UBAH SESUAI LOKASI ANDA):
//   - QIBLA_AZIMUTH_DEG: arah kiblat dari lokasi, diukur searah jarum jam
//     dari utara sejati. Bandung = 295,2 derajat (barat laut).
//   - MAGNETIC_DECLINATION_DEG: selisih utara magnetik terhadap utara
//     sejati di lokasi. Bandung 2026 = +0,9 derajat.
//   - TOLERANCE_DEG: selisih yang masih dianggap "tepat".
//
// Wiring (I2C, kedua modul berbagi bus yang sama):
//   HMC5883L  VCC -> 3V3, GND -> GND, SDA -> GPIO21, SCL -> GPIO22
//   OLED       VCC -> 3V3, GND -> GND, SDA -> GPIO21, SCL -> GPIO22
//   Buzzer     +   -> GPIO25 (aktif HIGH), - -> GND
//
// Library yang dibutuhkan (sudah teruji compile di ESP32 core 4.0.0):
//   - Adafruit HMC5883 Unified 1.2.4
//   - Adafruit Unified Sensor 1.1.15
//   - Adafruit SSD1306 2.5.18
//   - Adafruit GFX Library 2.0.0

#include <math.h>
#include <Wire.h>
#include <Adafruit_Sensor.h>
#include <Adafruit_HMC5883_U.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

// ---------------- Konfigurasi pin ----------------
const uint8_t I2C_SDA_PIN = 21;      // SDA bus I2C (HMC5883L + OLED)
const uint8_t I2C_SCL_PIN = 22;      // SCL bus I2C (HMC5883L + OLED)
const uint8_t BUZZER_PIN = 25;       // Buzzer aktif HIGH

// ---------------- Konfigurasi layar OLED ----------------
const uint8_t OLED_I2C_ADDRESS = 0x3C;  // Alamat I2C OLED SSD1306
const uint8_t OLED_WIDTH = 128;         // Lebar layar (piksel)
const uint8_t OLED_HEIGHT = 64;         // Tinggi layar (piksel)
const int8_t OLED_RESET_PIN = -1;       // -1 = tidak ada pin reset

// ---------------- Konfigurasi arah kiblat (Bandung) ----------------
const float QIBLA_AZIMUTH_DEG = 295.2;       // Arah kiblat dari utara sejati
const float MAGNETIC_DECLINATION_DEG = 0.9;  // Deklinasi magnetik Bandung 2026
const float TOLERANCE_DEG = 3.0;             // Toleransi "tepat" (derajat)

// ---------------- Konfigurasi kalibrasi & bunyi ----------------
const uint32_t CALIBRATION_TIME_MS = 20000;  // Durasi kalibrasi (20 detik)
const uint32_t COMPASS_UPDATE_MS = 100;      // Baca kompas tiap 100 ms
const uint32_t SERIAL_PRINT_MS = 500;        // Cetak Serial tiap 500 ms
const uint32_t BUZZER_BEEP_MS = 120;         // Durasi satu bunyi "bip"
const uint32_t BUZZER_INTERVAL_MS = 1000;    // Jeda antar bunyi saat tepat
const uint16_t SENSOR_ID_KOMPAS = 12345;     // ID sensor untuk library

// ---------------- Objek perangkat ----------------
Adafruit_HMC5883_Unified kompas = Adafruit_HMC5883_Unified(SENSOR_ID_KOMPAS);
Adafruit_SSD1306 layar(OLED_WIDTH, OLED_HEIGHT, &Wire, OLED_RESET_PIN);

// Offset kalibrasi (nilai tengah medan magnet sumbu X dan Y)
float offsetX = 0.0;
float offsetY = 0.0;

// Status buzzer (non-blocking: tanpa delay() di loop utama)
bool buzzerBunyi = false;
uint32_t buzzerMulaiMs = 0;
uint32_t buzzerTerakhirMs = 0;

// Pewaktu tugas berkala
uint32_t kompasTerakhirMs = 0;
uint32_t serialTerakhirMs = 0;

// Nilai terakhir yang ditampilkan
float headingTerakhir = 0.0;
float selisihTerakhir = 0.0;

// ---------------- Fungsi bantu ----------------

// Bungkus sudut ke rentang 0..360 derajat.
float bungkus360(float sudut) {
  while (sudut < 0.0) {
    sudut += 360.0;
  }
  while (sudut >= 360.0) {
    sudut -= 360.0;
  }
  return sudut;
}

// Selisih sudut terpendek kiblat - heading, rentang -180..+180.
// Positif = kiblat ada di kanan (putar kanan), negatif = di kiri.
float selisihSudut(float target, float heading) {
  float selisih = target - heading;
  while (selisih > 180.0) {
    selisih -= 360.0;
  }
  while (selisih < -180.0) {
    selisih += 360.0;
  }
  return selisih;
}

// Baca heading kompas (0..360 derajat dari utara sejati).
// Mengembalikan false kalau pembacaan gagal.
bool bacaHeading(float &heading) {
  sensors_event_t event;
  kompas.getEvent(&event);
  float x = event.magnetic.x - offsetX;
  float y = event.magnetic.y - offsetY;
  float radian = atan2(y, x);
  heading = bungkus360(radian * 180.0 / PI + MAGNETIC_DECLINATION_DEG);
  return true;
}

// ---------------- Kalibrasi ----------------

// Minta pengguna memutar alat satu putaran penuh selama 20 detik,
// lalu hitung offset dari nilai tengah tiap sumbu.
void kalibrasiKompas() {
  layar.clearDisplay();
  layar.setTextSize(1);
  layar.setCursor(0, 0);
  layar.println("KALIBRASI KOMPAS");
  layar.println();
  layar.println("Putar alat perlahan");
  layar.println("satu putaran penuh");
  layar.println();
  layar.println("20 detik...");
  layar.display();

  float minX = 10000.0, maxX = -10000.0;
  float minY = 10000.0, maxY = -10000.0;
  uint32_t mulai = millis();
  while (millis() - mulai < CALIBRATION_TIME_MS) {
    sensors_event_t event;
    kompas.getEvent(&event);
    if (event.magnetic.x < minX) minX = event.magnetic.x;
    if (event.magnetic.x > maxX) maxX = event.magnetic.x;
    if (event.magnetic.y < minY) minY = event.magnetic.y;
    if (event.magnetic.y > maxY) maxY = event.magnetic.y;
    // Hitung mundur di layar tiap detik
    uint32_t sisa = (CALIBRATION_TIME_MS - (millis() - mulai)) / 1000 + 1;
    layar.setCursor(0, 56);
    layar.print("Sisa: ");
    layar.print(sisa);
    layar.print(" detik   ");
    layar.display();
    delay(100);
  }
  offsetX = (minX + maxX) / 2.0;
  offsetY = (minY + maxY) / 2.0;

  Serial.print("Kalibrasi selesai. Offset X=");
  Serial.print(offsetX);
  Serial.print(" Y=");
  Serial.println(offsetY);
}

// ---------------- Tampilan OLED ----------------

// Gambar kompas kecil: lingkaran + panah ke arah kiblat relatif
// terhadap arah hadap alat (panah ke atas = sudah menghadap kiblat).
void gambarPanahKiblat(int16_t cx, int16_t cy, int16_t r, float selisih) {
  float sudutRad = selisih * PI / 180.0;  // 0 = lurus ke atas
  int16_t ujungX = cx + (int16_t)(sin(sudutRad) * r);
  int16_t ujungY = cy - (int16_t)(cos(sudutRad) * r);
  layar.drawCircle(cx, cy, r, SSD1306_WHITE);
  layar.drawLine(cx, cy, ujungX, ujungY, SSD1306_WHITE);
  // Kepala panah kecil di ujung
  layar.drawLine(ujungX, ujungY, ujungX - 3, ujungY + 4, SSD1306_WHITE);
  layar.drawLine(ujungX, ujungY, ujungX + 3, ujungY + 4, SSD1306_WHITE);
  // Tanda utara kecil di atas lingkaran
  layar.drawLine(cx, cy - r - 4, cx, cy - r, SSD1306_WHITE);
  layar.setCursor(cx - 2, cy - r - 14);
  layar.print("U");
}

void tampilkanHasil(float heading, float selisih) {
  bool tepat = fabs(selisih) <= TOLERANCE_DEG;
  layar.clearDisplay();
  layar.setTextSize(1);
  layar.setTextColor(SSD1306_WHITE);

  // Baris judul
  layar.setCursor(0, 0);
  layar.print("KIBLAT ");
  layar.print(QIBLA_AZIMUTH_DEG, 1);
  layar.print(" drjt");

  // Heading besar di kiri
  layar.setTextSize(2);
  layar.setCursor(0, 16);
  layar.print((int)heading);
  layar.setTextSize(1);
  layar.print(" drjt");
  layar.setCursor(0, 36);
  layar.print("Selisih: ");
  layar.print((int)selisih);
  layar.print(" drjt");

  // Panah kompas di kanan
  gambarPanahKiblat(102, 34, 16, selisih);

  // Baris status di bawah
  layar.setCursor(0, 54);
  if (tepat) {
    layar.print("PAS - KIBLAT!");
  } else if (selisih > 0) {
    layar.print("Putar KANAN");
  } else {
    layar.print("Putar KIRI");
  }
  layar.display();
}

// ---------------- Buzzer (non-blocking) ----------------

void kelolaBuzzer(bool tepat) {
  uint32_t sekarang = millis();
  if (tepat) {
    // Bunyi "bip" singkat tiap 1 detik selama arah sudah tepat
    if (!buzzerBunyi && sekarang - buzzerTerakhirMs >= BUZZER_INTERVAL_MS) {
      digitalWrite(BUZZER_PIN, HIGH);
      buzzerBunyi = true;
      buzzerMulaiMs = sekarang;
    }
  }
  if (buzzerBunyi && sekarang - buzzerMulaiMs >= BUZZER_BEEP_MS) {
    digitalWrite(BUZZER_PIN, LOW);
    buzzerBunyi = false;
    buzzerTerakhirMs = sekarang;
  }
}

// ---------------- Setup & loop ----------------

void setup() {
  Serial.begin(115200);
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);

  Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN);

  if (!layar.begin(SSD1306_SWITCHCAPVCC, OLED_I2C_ADDRESS)) {
    Serial.println("OLED tidak ditemukan di 0x3C, cek wiring!");
    while (true) {
      delay(1000);
    }
  }
  layar.clearDisplay();
  layar.setTextColor(SSD1306_WHITE);

  if (!kompas.begin()) {
    Serial.println("HMC5883L tidak ditemukan di 0x1E, cek wiring!");
    layar.setCursor(0, 0);
    layar.println("KOMPAS TIDAK");
    layar.println("DITEMUKAN!");
    layar.display();
    while (true) {
      delay(1000);
    }
  }

  kalibrasiKompas();
  Serial.println("Penunjuk arah kiblat siap.");
}

void loop() {
  uint32_t sekarang = millis();

  // Baca kompas + perbarui layar tiap 100 ms
  if (sekarang - kompasTerakhirMs >= COMPASS_UPDATE_MS) {
    kompasTerakhirMs = sekarang;
    if (bacaHeading(headingTerakhir)) {
      selisihTerakhir = selisihSudut(QIBLA_AZIMUTH_DEG, headingTerakhir);
      tampilkanHasil(headingTerakhir, selisihTerakhir);
    }
  }

  // Bunyikan buzzer kalau arah sudah tepat (non-blocking)
  kelolaBuzzer(fabs(selisihTerakhir) <= TOLERANCE_DEG);

  // Cetak debug ke Serial tiap 500 ms
  if (sekarang - serialTerakhirMs >= SERIAL_PRINT_MS) {
    serialTerakhirMs = sekarang;
    Serial.print("Heading: ");
    Serial.print(headingTerakhir, 1);
    Serial.print(" drjt, selisih kiblat: ");
    Serial.print(selisihTerakhir, 1);
    Serial.println(" drjt");
  }
}
