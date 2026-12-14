#pragma once
#include <Arduino.h>

enum class Mode : uint8_t { AUTO = 0, MANUAL_APP = 1 };

struct Settings {
  Mode mode;
  uint32_t interval_s;
  uint32_t pump_ms;
  float flow_ml_per_s;
  int soil_dry_adc;
  int soil_wet_adc;
};

struct Totals {
  float auto_ml_today;
  float auto_ml_total;
  uint32_t day_key;            // YYYYMMDD waktu lokal
  uint8_t auto_water_today;    // jumlah siraman otomatis hari ini
  uint32_t last_water_ts;      // UTC epoch siraman terakhir (0 = belum pernah)
};

// Satu baris data (dipakai untuk microSD, Firebase history, dan antrean kirim ulang)
struct Row {
  uint32_t ts;          // UTC epoch, 0 bila jam belum valid
  float soil_auto;      // % KL
  float soil_manual;    // % KL
  int adc_auto;
  int adc_manual;
  float temp;           // C, NAN bila DHT gagal
  float hum;            // %, NAN bila DHT gagal
  bool tank_ok;
  int prediction;       // 1 = siram, 0 = tidak, -1 = tidak dihitung (sensor rusak)
  bool pump_on;
  float volume_ml;
  const char *source;   // "cycle" | "app"
  const char *note;     // alasan pompa tidak menyala, dsb.
};

extern Settings gSettings;
extern Totals gTotals;

const char *modeToStr(Mode m);
bool strToMode(const String &s, Mode &out);

void settingsLoad();
void settingsSave();
void totalsSave();

// Serialisasi JSON satu baris (NAN -> null)
String rowToJson(const Row &r);
