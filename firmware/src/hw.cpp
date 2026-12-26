#include "hw.h"
#include "config.h"
#include <DHT.h>
#include <RTClib.h>
#include <Wire.h>
#include <time.h>
#include <esp_sntp.h>
#include <esp_task_wdt.h>

static DHT dht(PIN_DHT, DHT22);

#if defined(WOKWI_SIM) && WOKWI_SIM
static RTC_DS1307 rtc;
static bool rtcLostPower() { return !rtc.isrunning(); }
#else
static RTC_DS3231 rtc;
static bool rtcLostPower() { return rtc.lostPower(); }
#endif

static bool rtcOk = false;      // modul terdeteksi
static bool rtcValid = false;   // jam di RTC bisa dipercaya
static const uint32_t MIN_VALID_EPOCH = 1700000000UL;  // Nov 2023

// ---------------- Relay / pompa ----------------
static void relayWrite(bool on) {
#if RELAY_ACTIVE_LOW
  // Modul relay 5 V tidak bisa dimatikan dengan HIGH 3,3 V: untuk OFF pin dilepas (INPUT).
  if (on) {
    pinMode(PIN_RELAY, OUTPUT);
    digitalWrite(PIN_RELAY, LOW);
  } else {
    pinMode(PIN_RELAY, INPUT);
  }
#else
  pinMode(PIN_RELAY, OUTPUT);
  digitalWrite(PIN_RELAY, on ? HIGH : LOW);
#endif
}

void relayOff() { relayWrite(false); }

void hwBegin() {
  // Matikan relay secepat mungkin agar pompa tidak menyala saat boot
  relayWrite(false);

  pinMode(PIN_FLOAT, INPUT_PULLUP);
  pinMode(PIN_LED, OUTPUT);
  analogReadResolution(12);
  analogSetPinAttenuation(PIN_SOIL_AUTO, ADC_11db);
  analogSetPinAttenuation(PIN_SOIL_MANUAL, ADC_11db);

  dht.begin();

  Wire.begin();
  rtcOk = rtc.begin();
  if (!rtcOk) {
    Serial.println(F("[RTC] tidak terdeteksi"));
  } else if (rtcLostPower()) {
    Serial.println(F("[RTC] kehilangan daya, menunggu sinkron NTP"));
  } else {
    uint32_t t = rtc.now().unixtime();
    rtcValid = t > MIN_VALID_EPOCH;
    if (rtcValid) {
      struct timeval tv = {(time_t)t, 0};
      settimeofday(&tv, nullptr);
    }
  }
}

// ---------------- Sensor ----------------
int readSoilAdc(int pin) {
  long sum = 0;
  for (int i = 0; i < SOIL_SAMPLES; i++) {
    sum += analogRead(pin);
    delay(5);
  }
  return (int)(sum / SOIL_SAMPLES);
}

float adcToPct(int adc) {
  if (adc < ADC_FAULT_LOW || adc > ADC_FAULT_HIGH) return NAN;
  int dry = gSettings.soil_dry_adc, wet = gSettings.soil_wet_adc;
  if (dry == wet) return NAN;
  // Sensor kapasitif: makin basah makin kecil nilai ADC
  float pct = (float)(dry - adc) * 100.0f / (float)(dry - wet);
  if (pct < 0) pct = 0;
  if (pct > 100) pct = 100;
  return pct;
}

bool readTankOk() {
  int ok = 0;
  for (int i = 0; i < 5; i++) {
    if (digitalRead(PIN_FLOAT) == FLOAT_OK_LEVEL) ok++;
    delay(2);
  }
  return ok >= 3;
}

Readings readSensors() {
  Readings r;
  r.adc_auto = readSoilAdc(PIN_SOIL_AUTO);
  r.adc_manual = readSoilAdc(PIN_SOIL_MANUAL);
  r.soil_auto = adcToPct(r.adc_auto);
  r.soil_manual = adcToPct(r.adc_manual);

  r.temp = NAN;
  r.hum = NAN;
  for (int i = 0; i < 3 && (isnan(r.temp) || isnan(r.hum)); i++) {
    if (i > 0) delay(2100);  // DHT22 minimal 2 detik antar bacaan
    r.temp = dht.readTemperature();
    r.hum = dht.readHumidity();
  }
  r.tank_ok = readTankOk();
  return r;
}

PumpResult runPump(uint32_t ms) {
  PumpResult res = {0, 0, false};
  if (ms == 0) return res;
  if (ms > MAX_PUMP_MS) ms = MAX_PUMP_MS;
  if (!readTankOk()) { res.aborted = true; return res; }

  uint32_t start = millis();
  relayWrite(true);
  digitalWrite(PIN_LED, HIGH);
  while (millis() - start < ms) {
    if (digitalRead(PIN_FLOAT) != FLOAT_OK_LEVEL && !readTankOk()) {
      res.aborted = true;
      break;
    }
    esp_task_wdt_reset();
    delay(20);
  }
  relayWrite(false);
  digitalWrite(PIN_LED, LOW);

  res.ms = millis() - start;
  res.ml = (res.ms / 1000.0f) * gSettings.flow_ml_per_s;
  return res;
}

// ---------------- Waktu ----------------
uint32_t nowUtc() {
  if (rtcOk && rtcValid) {
    uint32_t t = rtc.now().unixtime();
    if (t > MIN_VALID_EPOCH) return t;
  }
  time_t t = time(nullptr);
  return (t > (time_t)MIN_VALID_EPOCH) ? (uint32_t)t : 0;
}

bool timeValid() { return nowUtc() != 0; }

int localHour(uint32_t utc) {
  if (utc == 0) return 12;  // fallback bila jam belum valid
  return DateTime(utc + TZ_OFFSET_S).hour();
}

uint32_t localDayKey(uint32_t utc) {
  if (utc == 0) return 0;
  DateTime d(utc + TZ_OFFSET_S);
  return (uint32_t)d.year() * 10000UL + d.month() * 100UL + d.day();
}

String localIso(uint32_t utc) {
  if (utc == 0) return String("");
  DateTime d(utc + TZ_OFFSET_S);
  char buf[20];
  snprintf(buf, sizeof(buf), "%04d-%02d-%02d %02d:%02d:%02d", d.year(), d.month(), d.day(),
           d.hour(), d.minute(), d.second());
  return String(buf);
}

// Sinkron NTP -> RTC saat WiFi tersambung, diulang tiap NTP_RESYNC_MS
void timeSyncTick(bool wifiConnected) {
  static bool started = false;
  static bool synced = false;
  static uint32_t lastSyncMs = 0;

  if (!wifiConnected) return;
  if (!started) {
    configTime(0, 0, "pool.ntp.org", "time.google.com", "id.pool.ntp.org");
    started = true;
    return;
  }
  if (synced && millis() - lastSyncMs > NTP_RESYNC_MS) {
    synced = false;
    sntp_set_sync_status(SNTP_SYNC_STATUS_RESET);
  }
  if (!synced && sntp_get_sync_status() == SNTP_SYNC_STATUS_COMPLETED) {
    time_t t = time(nullptr);
    if (t > (time_t)MIN_VALID_EPOCH) {
      synced = true;
      lastSyncMs = millis();
      if (rtcOk) {
        rtc.adjust(DateTime((uint32_t)t));
        rtcValid = true;
      }
      Serial.printf("[NTP] sinkron: %s WIB\n", localIso((uint32_t)t).c_str());
    }
  }
}
