#include "flashq.h"
#include "config.h"
#include "hw.h"
#include <FS.h>
#include <LittleFS.h>
#include <esp_task_wdt.h>

static bool ok = false;
static size_t sentPos = 0;  // posisi baris berikutnya yang belum terkirim
static const char *PATH_QUEUE = "/pending.jsonl";

// Bila ESP32 mati saat antrean sedang dikirim, sentPos kembali ke 0 dan baris lama
// dikirim ulang. Ini aman: key history = timestamp, jadi hanya menimpa data yang sama.

bool flashqBegin() {
  ok = LittleFS.begin(true);  // true = format otomatis saat pertama kali dipakai
  Serial.println(ok ? F("[FLASH] siap") : F("[FLASH] gagal"));
  return ok;
}

size_t flashqBytes() {
  if (!ok || !LittleFS.exists(PATH_QUEUE)) return 0;
  File f = LittleFS.open(PATH_QUEUE, FILE_READ);
  if (!f) return 0;
  size_t n = f.size();
  f.close();
  return n;
}

bool flashqAppend(const Row &r) {
  if (!ok || r.ts == 0) return false;
  if (flashqBytes() >= FLASHQ_MAX_BYTES) {
    Serial.println(F("[FLASH] antrean penuh, baris tidak disimpan"));
    return false;
  }
  File f = LittleFS.open(PATH_QUEUE, FILE_APPEND);
  if (!f) return false;
  size_t n = f.println(rowToJson(r));
  f.close();
  Serial.println(n ? F("[FLASH] baris disimpan sementara") : F("[FLASH] gagal menulis"));
  return n > 0;
}

int flashqFlush(bool (*sender)(const String &json), int maxRows) {
  if (flashqBytes() == 0) return 0;
  File f = LittleFS.open(PATH_QUEUE, FILE_READ);
  if (!f) return 0;
  if (!f.seek(sentPos)) { sentPos = 0; f.seek(0); }

  int sent = 0;
  while (sent < maxRows && f.available()) {
    esp_task_wdt_reset();
    String line = f.readStringUntil('\n');
    line.trim();
    if (line.length() > 0) {
      if (!sender(line)) break;  // koneksi bermasalah, lanjut lain waktu
      sent++;
    }
    sentPos = f.position();
  }
  bool done = sentPos >= f.size();
  f.close();
  if (done) {
    LittleFS.remove(PATH_QUEUE);
    sentPos = 0;
  }
  return sent;
}
