// Firmware Sistem Penyiraman Otomatis Cabai (PRD 2)
// Prinsip: keputusan siram berjalan lokal di ESP32. WiFi/Firebase/aplikasi hanya pemantau.

#include <Arduino.h>
#include <esp_task_wdt.h>
#include "config.h"
#include "types.h"
#include "hw.h"
#include "sdlog.h"
#include "flashq.h"
#include "cloud.h"

#if USE_RF_MODEL
#include "model_rf.h"   // hasil ml/train_rf.py (micromlgen)
static Eloquent::ML::Port::RandomForest rf;
static const char *ENGINE = "random_forest";
#else
static const char *ENGINE = "threshold";
#endif

#if defined(RF_SELFTEST) && RF_SELFTEST
#include "test_vectors.h"
#endif

static uint32_t lastCycleMs = 0;
static uint32_t lastCmdPollMs = 0;
static uint32_t lastConfigPollMs = 0;
static uint32_t lastFlushMs = 0;
static uint32_t lastWaterMs = 0;      // millis() siraman terakhir sejak boot (0 = belum)
static bool firstCycle = true;
static bool totalsRestoreChecked = false;

// ---------------------------------------------------------------------------
// Keputusan siram (F-2). Urutan fitur WAJIB sama dengan ml/train_rf.py:
// [soil (% KL), temp (C), hum (%), hour (0-23)]
// ---------------------------------------------------------------------------
static int decide(float soilPct, float temp, float hum, int hour) {
  if (isnan(soilPct)) return -1;  // sensor tanah rusak: jangan siram
#if USE_RF_MODEL
  if (!isnan(temp) && !isnan(hum)) {
    float x[4] = {soilPct, temp, hum, (float)hour};
    return rf.predict(x);
  }
  // DHT gagal: model butuh suhu/kelembapan, pakai aturan ambang sebagai cadangan
#endif
  (void)temp; (void)hum; (void)hour;
  return soilPct < SOIL_THRESHOLD_PCT ? 1 : 0;
}

// Detik sejak siraman terakhir (ambil selisih terkecil antara RTC dan millis)
static uint32_t secondsSinceLastWater(uint32_t nowTs) {
  uint32_t best = UINT32_MAX;
  if (nowTs && gTotals.last_water_ts && nowTs >= gTotals.last_water_ts)
    best = nowTs - gTotals.last_water_ts;
  if (lastWaterMs) {
    uint32_t m = (millis() - lastWaterMs) / 1000;
    if (m < best) best = m;
  }
  return best;
}

static void rolloverDay(uint32_t ts) {
  uint32_t day = localDayKey(ts);
  if (day && day != gTotals.day_key) {
    gTotals.day_key = day;
    gTotals.auto_ml_today = 0;
    gTotals.auto_water_today = 0;
    totalsSave();
    Serial.printf("[DAY] hari baru %lu, total harian direset\n", (unsigned long)day);
  }
}

static void recordWater(const PumpResult &p, uint32_t ts, bool countAuto) {
  gTotals.auto_ml_today += p.ml;
  gTotals.auto_ml_total += p.ml;
  if (countAuto) gTotals.auto_water_today++;
  if (ts) gTotals.last_water_ts = ts;
  lastWaterMs = millis();
  if (lastWaterMs == 0) lastWaterMs = 1;
  totalsSave();
}

// Simpan baris ke microSD + Firebase (atau antrean bila offline) (F-5, F-6)
static void recordRow(const Row &row) {
  bool sent = cloudPushHistory(row);
  sdAppendDaily(row, sent);
  if (!sent) {
    if (sdOk()) sdAppendPending(row);
    if (!sdOk()) flashqAppend(row);  // tanpa microSD: simpan di memori internal
  }
  cloudUpdateLive(row, ENGINE);
  cloudUpdateTotals();
}

static void printRow(const Row &r) {
  Serial.printf("[%s] soilA=%.1f%% (adc %d) soilM=%.1f%% (adc %d) T=%.1fC H=%.1f%% tank=%s "
                "pred=%d pump=%d vol=%.1fmL mode=%s %s %s\n",
                localIso(r.ts).c_str(), r.soil_auto, r.adc_auto, r.soil_manual, r.adc_manual,
                r.temp, r.hum, r.tank_ok ? "OK" : "KOSONG", r.prediction, r.pump_on, r.volume_ml,
                modeToStr(gSettings.mode), r.source, r.note);
}

static Row baseRow(uint32_t ts, const Readings &rd, int pred) {
  Row row;
  row.ts = ts;
  row.soil_auto = rd.soil_auto;
  row.soil_manual = rd.soil_manual;
  row.adc_auto = rd.adc_auto;
  row.adc_manual = rd.adc_manual;
  row.temp = rd.temp;
  row.hum = rd.hum;
  row.tank_ok = rd.tank_ok;
  row.prediction = pred;
  row.pump_on = false;
  row.volume_ml = 0;
  row.source = "cycle";
  row.note = "";
  return row;
}

// Satu siklus kerja: baca sensor -> putuskan -> siram -> catat
static void runCycle() {
  uint32_t ts = nowUtc();
  rolloverDay(ts);

  Readings rd = readSensors();
  int pred = decide(rd.soil_auto, rd.temp, rd.hum, localHour(ts));
  Row row = baseRow(ts, rd, pred);

  if (pred < 0) {
    row.note = "soil_sensor_fault";
  } else if (gSettings.mode == Mode::AUTO && pred == 1) {
    if (!rd.tank_ok) {
      row.note = "tank_empty";
    } else if (gTotals.auto_water_today >= MAX_AUTO_WATER_PER_DAY) {
      row.note = "daily_limit";
    } else if (secondsSinceLastWater(ts) < MIN_GAP_AUTO_S) {
      row.note = "min_gap";
    } else {
      PumpResult p = runPump(gSettings.pump_ms);
      if (p.ms > 0) {
        row.pump_on = true;
        row.volume_ml = p.ml;
        recordWater(p, ts, true);
      }
      row.note = p.aborted ? "tank_empty_during_pump" : "watered";
    }
  }

  printRow(row);
  recordRow(row);
}

static void pollConfig();

// Perintah "Siram sekarang" dari aplikasi (hanya di mode MANUAL_APP)
static void handleCommand() {
  RemoteCommand cmd;
  if (!cloudFetchCommand(cmd) || !cmd.water_now) return;

  uint32_t ts = nowUtc();
  if (gSettings.mode != Mode::MANUAL_APP) {
    pollConfig();
    if (gSettings.mode != Mode::MANUAL_APP) {
      cloudAckCommand("rejected_mode_auto", ts);
      Serial.println(F("[CMD] ditolak: mode bukan MANUAL_APP"));
      return;
    }
  }
  if (secondsSinceLastWater(ts) < MIN_GAP_APP_S) {
    cloudAckCommand("rejected_min_gap", ts);
    Serial.println(F("[CMD] ditolak: jeda minimum"));
    return;
  }

  rolloverDay(ts);
  Readings rd = readSensors();
  int pred = decide(rd.soil_auto, rd.temp, rd.hum, localHour(ts));
  Row row = baseRow(ts, rd, pred);
  row.source = "app";

  const char *result;
  if (!rd.tank_ok) {
    row.note = "tank_empty";
    result = "rejected_tank_empty";
  } else {
    PumpResult p = runPump(gSettings.pump_ms);
    if (p.ms > 0) {
      row.pump_on = true;
      row.volume_ml = p.ml;
      recordWater(p, ts, false);
    }
    row.note = p.aborted ? "tank_empty_during_pump" : "watered";
    result = p.aborted ? "aborted_tank_empty" : "done";
  }
  cloudAckCommand(result, ts);
  Serial.printf("[CMD] siram dari aplikasi: %s\n", result);
  printRow(row);
  recordRow(row);
}

static void pollConfig() {
  bool changed = false;
  if (cloudFetchConfig(changed) && changed) {
    settingsSave();
    Serial.printf("[CFG] mode=%s interval=%lus pump=%lums flow=%.2fmL/s dry=%d wet=%d\n",
                  modeToStr(gSettings.mode), (unsigned long)gSettings.interval_s,
                  (unsigned long)gSettings.pump_ms, gSettings.flow_ml_per_s,
                  gSettings.soil_dry_adc, gSettings.soil_wet_adc);
  }
}

// Bila NVS kosong (mis. setelah flash ulang dengan erase), lanjutkan total dari cloud
static void restoreTotalsOnce() {
  if (totalsRestoreChecked || !cloudReady()) return;
  totalsRestoreChecked = true;
  float cloudTotal = 0;
  if (gTotals.auto_ml_total == 0 && cloudFetchTotals(cloudTotal) && cloudTotal > 0) {
    gTotals.auto_ml_total = cloudTotal;
    totalsSave();
    Serial.printf("[TOT] total dipulihkan dari cloud: %.1f mL\n", cloudTotal);
  }
}

// LED status (F-8): nyala = online, kedip lambat = offline, kedip cepat = tandon kosong/SD error
static void statusLed() {
  static bool tankOkCache = true;
  static uint32_t lastTankCheck = 0;
  if (millis() - lastTankCheck > 2000) {
    lastTankCheck = millis();
    tankOkCache = readTankOk();
  }
  uint32_t period;
  if (!tankOkCache || !sdOk()) period = 200;
  else if (!cloudReady()) period = 1000;
  else { digitalWrite(PIN_LED, HIGH); return; }
  digitalWrite(PIN_LED, (millis() / (period / 2)) % 2);
}

// Perintah Serial untuk kalibrasi dan debugging:
//   status | adc | pump <ms> | cycle
static void handleSerial() {
  if (!Serial.available()) return;
  String line = Serial.readStringUntil('\n');
  line.trim();
  if (line == "adc") {
    Serial.printf("ADC pot otomatis=%d, pot manual=%d\n", readSoilAdc(PIN_SOIL_AUTO),
                  readSoilAdc(PIN_SOIL_MANUAL));
  } else if (line.startsWith("pump ")) {
    uint32_t ms = line.substring(5).toInt();
    PumpResult p = runPump(ms);
    Serial.printf("Pompa nyala %lu ms (%s). Ukur air di gelas ukur lalu hitung mL/detik.\n",
                  (unsigned long)p.ms, p.aborted ? "berhenti: tandon kosong" : "selesai");
  } else if (line == "cycle") {
    runCycle();
  } else if (line == "status") {
    Serial.printf("FW %s engine=%s mode=%s wifi=%d cloud=%d sd=%d time=%s\n", FW_VERSION, ENGINE,
                  modeToStr(gSettings.mode), wifiConnected(), cloudReady(), sdOk(),
                  localIso(nowUtc()).c_str());
    Serial.printf("Total otomatis: hari ini %.1f mL, kumulatif %.1f mL, siraman hari ini %u\n",
                  gTotals.auto_ml_today, gTotals.auto_ml_total, gTotals.auto_water_today);
    Serial.printf("Antrean memori internal: %u byte\n", (unsigned)flashqBytes());
  } else if (line.length()) {
    Serial.println(F("Perintah: status | adc | pump <ms> | cycle"));
  }
}

#if defined(RF_SELFTEST) && RF_SELFTEST
static void runSelfTest() {
  int match = 0;
  for (int i = 0; i < RF_TEST_N; i++) {
    float x[4] = {RF_TEST_X[i][0], RF_TEST_X[i][1], RF_TEST_X[i][2], RF_TEST_X[i][3]};
    int y = rf.predict(x);
    bool ok = y == RF_TEST_Y_PY[i];
    if (ok) match++;
    Serial.printf("[RFTEST] #%02d x=[%.2f, %.2f, %.2f, %.0f] esp32=%d python=%d %s\n", i, x[0],
                  x[1], x[2], x[3], y, RF_TEST_Y_PY[i], ok ? "OK" : "BEDA");
  }
  Serial.printf("[RFTEST] cocok %d/%d -> %s\n", match, RF_TEST_N,
                match == RF_TEST_N ? "LULUS" : "GAGAL");
}
#endif

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.printf("\n=== Penyiraman Cabai FW %s (%s) ===\n", FW_VERSION, ENGINE);

  esp_task_wdt_init(WDT_TIMEOUT_S, true);
  esp_task_wdt_add(NULL);

  settingsLoad();
  hwBegin();
  sdBegin();
  flashqBegin();
  cloudBegin();

#if defined(RF_SELFTEST) && RF_SELFTEST
  runSelfTest();
#endif

  Serial.printf("Mode %s, interval %lus, pompa %lums, debit %.2f mL/s\n", modeToStr(gSettings.mode),
                (unsigned long)gSettings.interval_s, (unsigned long)gSettings.pump_ms,
                gSettings.flow_ml_per_s);
}

void loop() {
  esp_task_wdt_reset();
  cloudLoop();
  timeSyncTick(wifiConnected());
  handleSerial();

  uint32_t now = millis();

  // Siklus utama: langsung saat boot (tunggu jam/WiFi maks 15 detik), lalu tiap interval
  if (firstCycle ? (timeValid() || now > 15000)
                 : (now - lastCycleMs >= gSettings.interval_s * 1000UL)) {
    firstCycle = false;
    lastCycleMs = now;
    runCycle();
  }

  if (cloudReady()) {
    restoreTotalsOnce();
    if (now - lastConfigPollMs >= CONFIG_POLL_MS) {
      lastConfigPollMs = now;
      pollConfig();
    }
    if (now - lastCmdPollMs >= CMD_POLL_MS) {
      lastCmdPollMs = now;
      handleCommand();
    }
    if (now - lastFlushMs >= PENDING_FLUSH_MS) {
      lastFlushMs = now;
      int n = sdFlushPending(cloudPushHistoryJson, PENDING_BATCH);
      if (n) Serial.printf("[SD] %d baris tertunda terkirim\n", n);
      n = flashqFlush(cloudPushHistoryJson, PENDING_BATCH);
      if (n) Serial.printf("[FLASH] %d baris tertunda terkirim\n", n);
    }
  }

  statusLed();
  delay(10);
}
