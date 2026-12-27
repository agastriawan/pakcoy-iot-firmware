#include "sdlog.h"
#include "config.h"
#include "hw.h"
#include <SD.h>
#include <SPI.h>
#include <esp_task_wdt.h>

static bool ok = false;
static const char *PATH_PENDING = "/pending.jsonl";
static const char *PATH_PENDING_TMP = "/pending.tmp";

bool sdBegin() {
  ok = SD.begin(PIN_SD_CS, SPI, SD_SPI_HZ);
  if (ok) {
    if (!SD.exists("/log")) SD.mkdir("/log");
    if (!SD.exists(PATH_PENDING) && SD.exists(PATH_PENDING_TMP)) {
      SD.rename(PATH_PENDING_TMP, PATH_PENDING);
    }
    Serial.println(F("[SD] siap"));
  } else {
    Serial.println(F("[SD] gagal (cek kartu / kabel)"));
  }
  return ok;
}

bool sdOk() { return ok; }

static void ensure() {
  if (!ok) {
    SD.end();
    sdBegin();
  }
}

static void csvNum(File &f, float v, int dec) {
  if (!isnan(v)) f.print(v, dec);
  f.print(',');
}

void sdAppendDaily(const Row &r, bool sent) {
  ensure();
  if (!ok) return;
  uint32_t day = localDayKey(r.ts);
  String path = day ? String("/log/") + day + ".csv" : String("/log/notime.csv");
  bool isNew = !SD.exists(path);
  File f = SD.open(path, FILE_APPEND);
  if (!f) { ok = false; return; }
  if (isNew) {
    f.println(F("timestamp,local_time,soil_auto,soil_manual,soil_auto_adc,soil_manual_adc,"
                "temp,hum,tank_ok,prediction,pump_on,volume_ml,source,note,sent"));
  }
  f.print(r.ts); f.print(',');
  f.print(localIso(r.ts)); f.print(',');
  csvNum(f, r.soil_auto, 1);
  csvNum(f, r.soil_manual, 1);
  f.print(r.adc_auto); f.print(',');
  f.print(r.adc_manual); f.print(',');
  csvNum(f, r.temp, 1);
  csvNum(f, r.hum, 1);
  f.print(r.tank_ok ? 1 : 0); f.print(',');
  f.print(r.prediction); f.print(',');
  f.print(r.pump_on ? 1 : 0); f.print(',');
  csvNum(f, r.volume_ml, 1);
  f.print(r.source); f.print(',');
  f.print(r.note); f.print(',');
  f.println(sent ? 1 : 0);
  f.close();
}

void sdAppendPending(const Row &r) {
  if (r.ts == 0) return;  // tanpa timestamp tidak bisa jadi key history
  ensure();
  if (!ok) return;
  File f = SD.open(PATH_PENDING, FILE_APPEND);
  if (!f) { ok = false; return; }
  f.println(rowToJson(r));
  f.close();
}

bool sdHasPending() {
  if (!ok || !SD.exists(PATH_PENDING)) return false;
  File f = SD.open(PATH_PENDING, FILE_READ);
  bool has = f && f.size() > 0;
  if (f) f.close();
  return has;
}

int sdFlushPending(bool (*sender)(const String &json), int maxRows) {
  if (!sdHasPending()) return 0;
  File in = SD.open(PATH_PENDING, FILE_READ);
  if (!in) return 0;
  SD.remove(PATH_PENDING_TMP);
  File out = SD.open(PATH_PENDING_TMP, FILE_WRITE);
  if (!out) { in.close(); return 0; }

  int sentCount = 0, tried = 0;
  bool stop = false;
  while (in.available()) {
    esp_task_wdt_reset();
    String line = in.readStringUntil('\n');
    line.trim();
    if (line.length() == 0) continue;
    if (!stop && tried < maxRows) {
      tried++;
      if (sender(line)) { sentCount++; continue; }
      stop = true;  // koneksi bermasalah, sisanya disimpan lagi
    }
    out.println(line);
  }
  in.close();
  out.close();
  SD.remove(PATH_PENDING);
  SD.rename(PATH_PENDING_TMP, PATH_PENDING);
  return sentCount;
}
