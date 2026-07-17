/*
  AutoHydro Control System V1
  ESP32 Dev Module
  Menggunakan millis() untuk semua timing, tanpa delay() kecuali boot animasi opsional.
  Relay Active LOW: LOW = ON, HIGH = OFF.
*/

#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <DHT.h>
#include <WiFiManager.h>
#include <Firebase_ESP_Client.h>
#include <addons/TokenHelper.h>
#include <addons/RTDBHelper.h>

#define FIREBASE_API_KEY "AIzaSyBemjX2Kt5_qG72EmWm3zm14NZr1jGW7tc"
#define FIREBASE_DATABASE_URL "https://smart-dosing-system-default-rtdb.asia-southeast1.firebasedatabase.app"

// ======================== PIN DEFINISI ========================
// HC-SR04
#define TRIG_PIN  18
#define ECHO_PIN  19

// DHT11
#define DHTPIN    4
#define DHTTYPE   DHT11

// Relay (Active LOW)
#define PUMP_A_PIN    32
#define PUMP_B_PIN    33
#define PUMP_NUTR_PIN 26
#define AGITATOR_PIN  27

// LCD I2C
#define LCD_ADDR    0x27
#define LCD_COLS    16
#define LCD_ROWS    2

// ======================== KONSTANTA ========================
// Durasi (ms)
const unsigned long DURASI_PUMP_A    = 15000UL;   // 15 detik
const unsigned long DURASI_NUTRISI   = 2000UL;     // 2 detik
const unsigned long DURASI_AGITATOR  = 10000UL;    // 10 detik
const unsigned long LCD_SWITCH_INTERVAL = 3000UL;  // 3 detik
const unsigned long SENSOR_INTERVAL  = 500UL;      // 500 ms
const unsigned long BOOT_DURATION    = 2000UL;     // 2 detik boot screen

// Kalibrasi HC-SR04 (cm)
const float LEVEL_MIN = 6.0;   // Air habis -> mulai siklus
const float LEVEL_MAX = 3.7;   // Tangki penuh -> stop Pump B

// Jumlah sampel untuk moving average
const int SAMPLE_COUNT = 5;

// ======================== OBJEK GLOBAL ========================
LiquidCrystal_I2C lcd(LCD_ADDR, LCD_COLS, LCD_ROWS);
DHT dht(DHTPIN, DHTTYPE);

FirebaseData fbdo;
FirebaseData streamFbdo; // Untuk stream manual control
FirebaseAuth auth;
FirebaseConfig config;
bool signupOK = false;

// ======================== VARIABEL GLOBAL ========================
// State machine
enum SystemState {
  STATE_BOOT,
  STATE_IDLE,            // Monitoring, menunggu level >= 6 cm
  STATE_PUMP_A,
  STATE_PUMP_NUTRISI,
  STATE_AGITATOR,
  STATE_PUMP_B,
  STATE_MANUAL
};
SystemState currentState = STATE_BOOT;

// Timing
unsigned long stateStartTime = 0;   // millis saat state dimulai
unsigned long lastSensorJarak = 0;
unsigned long lastSensorSuhu = 0;
unsigned long lastLcdSwitch = 0;
int lcdPage = 0;  // 0,1,2
unsigned long lastFirebaseUpdate = 0;

// Sensor readings
float jarak = 0.0;        // hasil filter
float suhu = 0.0;
float kelembaban = 0.0;
bool dhtValid = false;    // apakah pembacaan DHT berhasil

// Moving average untuk HC-SR04
float jarakSamples[SAMPLE_COUNT];
int sampleIndex = 0;
bool samplesFilled = false;

// Firebase Control
String controlMode = "AUTO";       // "IDLE", "AUTO", "MANUAL"
bool manualWaterPump = false;
bool manualNutrientPump = false;
bool manualAgitator = false;
bool manualPumpB = false;
unsigned long lastFirebaseControlRead = 0;

// ======================== DEKLARASI FUNGSI ========================
float bacaJarak();                // baca raw HC-SR04
float filterJarak(float raw);     // tambahkan ke moving average
void setRelay(int pin, bool on);  // true=ON (LOW), false=OFF (HIGH)
void matikanSemuaRelay();
void updateSensorJarak();
void updateSensorSuhu();
void updateLcd();
void tampilkanHalaman(int page);
void tampilkanStatus(const char* status);

// Callback Firebase Stream
void streamCallback(FirebaseStream data) {
  if (data.dataType() == "json") {
    FirebaseJson* json = data.jsonObjectPtr();
    FirebaseJsonData jsonData;
    
    json->get(jsonData, "mode");
    if (jsonData.success) controlMode = jsonData.stringValue;
    
    json->get(jsonData, "waterPump");
    if (jsonData.success) manualWaterPump = jsonData.boolValue;
    
    json->get(jsonData, "nutrientPump");
    if (jsonData.success) manualNutrientPump = jsonData.boolValue;
    
    json->get(jsonData, "agitator");
    if (jsonData.success) manualAgitator = jsonData.boolValue;
    
    json->get(jsonData, "pumpB");
    if (jsonData.success) manualPumpB = jsonData.boolValue;
  } else if (data.dataType() == "string") {
     String path = data.dataPath();
     if (path == "/mode") controlMode = data.stringData();
  } else if (data.dataType() == "boolean") {
     String path = data.dataPath();
     if (path == "/waterPump") manualWaterPump = data.boolData();
     else if (path == "/nutrientPump") manualNutrientPump = data.boolData();
     else if (path == "/agitator") manualAgitator = data.boolData();
     else if (path == "/pumpB") manualPumpB = data.boolData();
  }
}

void streamTimeoutCallback(bool timeout) {
  if (timeout) Serial.println("Stream timeout...");
}

// ======================== SETUP ========================
void setup() {
  Serial.begin(115200);
  Serial.println("AutoHydro V1 Starting...");

  // Inisialisasi pin relay sebagai OUTPUT dan matikan semua
  pinMode(PUMP_A_PIN, OUTPUT);
  pinMode(PUMP_B_PIN, OUTPUT);
  pinMode(PUMP_NUTR_PIN, OUTPUT);
  pinMode(AGITATOR_PIN, OUTPUT);
  matikanSemuaRelay();

  // Inisialisasi HC-SR04
  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);
  digitalWrite(TRIG_PIN, LOW);

  // Inisialisasi DHT
  dht.begin();

  // Inisialisasi LCD
  lcd.init();
  lcd.backlight();
  lcd.clear();

  // Tampilkan WiFi Setup info
  lcd.setCursor(0, 0);
  lcd.print("WiFi Setup...");
  lcd.setCursor(0, 1);
  lcd.print("Connect to AP   ");
  
  WiFiManager wm;
  bool res = wm.autoConnect("AutoHydro_AP");
  if(!res) {
    Serial.println("Gagal konek WiFi");
    lcd.setCursor(0, 1);
    lcd.print("WiFi Failed     ");
    delay(3000);
    ESP.restart();
  } else {
    Serial.println("Berhasil Konek WiFi");
  }

  // Tampilkan Firebase Info
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Connecting to   ");
  lcd.setCursor(0, 1);
  lcd.print("Firebase...     ");

  config.api_key = FIREBASE_API_KEY;
  config.database_url = FIREBASE_DATABASE_URL;
  if (Firebase.signUp(&config, &auth, "", "")) {
    Serial.println("Firebase sign up OK");
    signupOK = true;
  }
  config.token_status_callback = tokenStatusCallback;
  Firebase.begin(&config, &auth);
  Firebase.reconnectWiFi(true);

  // Setup Firebase Stream untuk menerima kontrol dengan cepat (non-blocking)
  if (!Firebase.RTDB.beginStream(&streamFbdo, "dosing_system/control")) {
    Serial.printf("Stream begin error: %s\n", streamFbdo.errorReason().c_str());
  }
  Firebase.RTDB.setStreamCallback(&streamFbdo, streamCallback, streamTimeoutCallback);

  lcd.clear();

  // Inisialisasi moving average
  for (int i = 0; i < SAMPLE_COUNT; i++) {
    jarakSamples[i] = 0.0;
  }

  // Baca sensor pertama kali
  updateSensorJarak();
  updateSensorSuhu();

  // State start
  currentState = STATE_BOOT;
  stateStartTime = millis();

  // Tampilkan boot screen
  lcd.setCursor(0, 0);
  lcd.print("AUTOHYDRO V1");
  lcd.setCursor(0, 1);
  lcd.print("   BOOTING...");
}

// ======================== LOOP ========================
void loop() {
  unsigned long now = millis();

  // Update Jarak setiap 500 ms
  if (now - lastSensorJarak >= SENSOR_INTERVAL) {
    lastSensorJarak = now;
    updateSensorJarak();
  }

  // Update Suhu setiap 2000 ms (menghindari blokir dari DHT)
  if (now - lastSensorSuhu >= 2000) {
    lastSensorSuhu = now;
    updateSensorSuhu();
  }

  // Override state berdasarkan controlMode
  if (currentState != STATE_BOOT) {
    if (controlMode == "MANUAL" && currentState != STATE_MANUAL) {
      currentState = STATE_MANUAL;
      stateStartTime = now;
      matikanSemuaRelay();
      Serial.println("State: MANUAL");
    } else if (controlMode == "IDLE" && currentState != STATE_IDLE) {
      currentState = STATE_IDLE;
      stateStartTime = now;
      matikanSemuaRelay();
      Serial.println("State: IDLE (Forced)");
    } else if (controlMode == "AUTO" && currentState == STATE_MANUAL) {
      currentState = STATE_IDLE;
      stateStartTime = now;
      matikanSemuaRelay();
      Serial.println("State: AUTO (Kembali ke IDLE)");
    }
  }

  // State machine
  switch (currentState) {
    case STATE_BOOT:
      if (now - stateStartTime >= BOOT_DURATION) {
        // Pindah ke IDLE
        currentState = STATE_IDLE;
        stateStartTime = now;
        matikanSemuaRelay();
        Serial.println("State: IDLE");
      }
      break;

    case STATE_IDLE:
      // Monitoring level, jika level >= 6 cm maka mulai siklus
      if (controlMode == "AUTO" && jarak >= LEVEL_MIN) {
        // Mulai Pump A
        currentState = STATE_PUMP_A;
        stateStartTime = now;
        setRelay(PUMP_A_PIN, true);   // ON (LOW)
        Serial.println("State: PUMP_A ON");
      }
      break;

    case STATE_PUMP_A:
      if (now - stateStartTime >= DURASI_PUMP_A) {
        // Matikan Pump A
        setRelay(PUMP_A_PIN, false);  // OFF (HIGH)
        Serial.println("Pump A OFF");
        // Lanjut ke Pump Nutrisi
        currentState = STATE_PUMP_NUTRISI;
        stateStartTime = now;
        setRelay(PUMP_NUTR_PIN, true); // ON
        Serial.println("State: PUMP_NUTRISI ON");
      }
      break;

    case STATE_PUMP_NUTRISI:
      if (now - stateStartTime >= DURASI_NUTRISI) {
        setRelay(PUMP_NUTR_PIN, false); // OFF
        Serial.println("Pump Nutrisi OFF");
        // Lanjut ke Agitator
        currentState = STATE_AGITATOR;
        stateStartTime = now;
        setRelay(AGITATOR_PIN, true);   // ON
        Serial.println("State: AGITATOR ON");
      }
      break;

    case STATE_AGITATOR:
      if (now - stateStartTime >= DURASI_AGITATOR) {
        setRelay(AGITATOR_PIN, false);  // OFF
        Serial.println("Agitator OFF");
        // Lanjut ke Pump B
        currentState = STATE_PUMP_B;
        stateStartTime = now;
        setRelay(PUMP_B_PIN, true);     // ON
        Serial.println("State: PUMP_B ON");
      }
      break;

    case STATE_PUMP_B:
      // Monitoring level, jika <= 3.7 cm maka stop
      if (jarak <= LEVEL_MAX) {
        setRelay(PUMP_B_PIN, false);    // OFF
        Serial.println("Pump B OFF (tank penuh)");
        // Kembali ke IDLE
        currentState = STATE_IDLE;
        stateStartTime = now;
        Serial.println("State: IDLE");
      }
      break;

    case STATE_MANUAL:
      // Diatur oleh dashboard, eksekusi relay (relay active LOW ditangani oleh setRelay)
      setRelay(PUMP_A_PIN, manualWaterPump);
      setRelay(PUMP_NUTR_PIN, manualNutrientPump);
      setRelay(AGITATOR_PIN, manualAgitator);
      setRelay(PUMP_B_PIN, manualPumpB);
      break;

    default:
      // fallback ke IDLE
      currentState = STATE_IDLE;
      stateStartTime = now;
      matikanSemuaRelay();
      break;
  }

  // Update LCD setiap 3 detik (ganti halaman)
  if (now - lastLcdSwitch >= LCD_SWITCH_INTERVAL) {
    lastLcdSwitch = now;
    lcdPage = (lcdPage + 1) % 3;  // 0,1,2
    updateLcd();
  }

  // Update Firebase setiap 2 detik
  if (Firebase.ready() && signupOK && (now - lastFirebaseUpdate >= 2000)) {
    lastFirebaseUpdate = now;
    
    Firebase.RTDB.setFloat(&fbdo, "dosing_system/jarak", jarak);
    Firebase.RTDB.setFloat(&fbdo, "dosing_system/suhu", suhu);
    Firebase.RTDB.setFloat(&fbdo, "dosing_system/kelembapan", kelembaban);
    
    String statusStr = "UNKNOWN";
    if (currentState == STATE_IDLE) statusStr = "SIAGA";
    else if (currentState == STATE_PUMP_A || currentState == STATE_PUMP_NUTRISI || currentState == STATE_AGITATOR) statusStr = "ISI AIR";
    else if (currentState == STATE_PUMP_B) statusStr = "PENUH";
    else if (currentState == STATE_MANUAL) statusStr = "MANUAL";
    
    Firebase.RTDB.setString(&fbdo, "dosing_system/status", statusStr);
    
    // State mode
    String stateStr = controlMode;
    if (currentState == STATE_BOOT) stateStr = "BOOT";
    Firebase.RTDB.setString(&fbdo, "dosing_system/state", stateStr);

    // Kirim status pompa aktual (relay active LOW -> true jika pin LOW)
    FirebaseJson jsonStatus;
    jsonStatus.set("water", !digitalRead(PUMP_A_PIN));
    jsonStatus.set("nutrient", !digitalRead(PUMP_NUTR_PIN));
    jsonStatus.set("agitator", !digitalRead(AGITATOR_PIN));
    jsonStatus.set("pumpB", !digitalRead(PUMP_B_PIN));
    Firebase.RTDB.setJSON(&fbdo, "dosing_system/pump_status", &jsonStatus);
  }

  // Debug serial (opsional, bisa di-comment)
  // static unsigned long lastDebug = 0;
  // if (now - lastDebug >= 2000) {
  //   lastDebug = now;
  //   Serial.print("Jarak: "); Serial.print(jarak); Serial.print(" cm, State: ");
  //   Serial.println(currentState);
  // }
}

// ======================== IMPLEMENTASI FUNGSI ========================

// Baca jarak dari HC-SR04 (raw)
float bacaJarak() {
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(2);
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);
  long duration = pulseIn(ECHO_PIN, HIGH, 30000UL); // timeout 30ms
  if (duration == 0) {
    // Tidak ada echo, return nilai tidak valid (misal -1)
    return -1.0;
  }
  float jarak = duration * 0.034 / 2.0;  // cm
  return jarak;
}

// Filter moving average
float filterJarak(float raw) {
  if (raw < 0) return jarak; // jika invalid, kembalikan nilai terakhir

  jarakSamples[sampleIndex] = raw;
  sampleIndex = (sampleIndex + 1) % SAMPLE_COUNT;
  if (sampleIndex == 0) samplesFilled = true;

  int count = samplesFilled ? SAMPLE_COUNT : sampleIndex;
  float sum = 0.0;
  for (int i = 0; i < count; i++) {
    sum += jarakSamples[i];
  }
  return sum / count;
}

// Set relay: on = true -> LOW (aktif), on = false -> HIGH (mati)
void setRelay(int pin, bool on) {
  digitalWrite(pin, on ? LOW : HIGH);
}

void matikanSemuaRelay() {
  setRelay(PUMP_A_PIN, false);
  setRelay(PUMP_B_PIN, false);
  setRelay(PUMP_NUTR_PIN, false);
  setRelay(AGITATOR_PIN, false);
}

// Baca sensor jarak HC-SR04
void updateSensorJarak() {
  float raw = bacaJarak();
  if (raw >= 0) {
    jarak = filterJarak(raw);
    if (jarak > 30.0) jarak = 30.0;
  }
}

// Baca DHT11
void updateSensorSuhu() {
  float h = dht.readHumidity();
  float t = dht.readTemperature();
  if (!isnan(h) && !isnan(t)) {
    kelembaban = h;
    suhu = t;
    dhtValid = true;
  }
}

// Update LCD berdasarkan halaman dan status
void updateLcd() {
  lcd.clear();
  switch (lcdPage) {
    case 0:
      // Halaman 1: Status
      lcd.setCursor(0, 0);
      lcd.print("AUTOHYDRO V1");
      lcd.setCursor(0, 1);
      // Tentukan status
      if (currentState == STATE_BOOT) {
        lcd.print("BOOTING...");
      } else if (currentState == STATE_IDLE) {
        lcd.print("AUTO READY");
      } else if (currentState == STATE_PUMP_A) {
        lcd.print("PUMP A");
      } else if (currentState == STATE_PUMP_NUTRISI) {
        lcd.print("DOSING");
      } else if (currentState == STATE_AGITATOR) {
        lcd.print("MIXING");
      } else if (currentState == STATE_PUMP_B) {
        lcd.print("TRANSFER");
      } else if (currentState == STATE_MANUAL) {
        lcd.print("MANUAL MODE");
      } else {
        lcd.print("UNKNOWN");
      }
      break;

    case 1:
      // Halaman 2: Level Air
      lcd.setCursor(0, 0);
      lcd.print("LEVEL AIR");
      lcd.setCursor(0, 1);
      lcd.print(jarak, 1);
      lcd.print(" cm");
      break;

    case 2:
      // Halaman 3: Suhu & Kelembaban
      lcd.setCursor(0, 0);
      if (dhtValid) {
        lcd.print("TEMP:");
        lcd.print(suhu, 1);
        lcd.print(" C");
      } else {
        lcd.print("TEMP: --.- C");
      }
      lcd.setCursor(0, 1);
      if (dhtValid) {
        lcd.print("HUM:");
        lcd.print(kelembaban, 1);
        lcd.print(" %");
      } else {
        lcd.print("HUM: --.- %");
      }
      break;
  }
}

// Fungsi untuk update LCD dari state (tampilkan status tanpa ganti halaman)
// Digunakan untuk keperluan inisialisasi, tidak dipakai di loop karena halaman berganti otomatis
void tampilkanStatus(const char* status) {
  lcd.setCursor(0, 1);
  lcd.print("                "); // clear line
  lcd.setCursor(0, 1);
  lcd.print(status);
}