#include "types.h"
#include "config.h"
#include <Preferences.h>

Settings gSettings;
Totals gTotals;

static Preferences prefs;

const char *modeToStr(Mode m) { return m == Mode::AUTO ? "AUTO" : "MANUAL_APP"; }

bool strToMode(const String &s, Mode &out) {
  if (s == "AUTO") { out = Mode::AUTO; return true; }
  if (s == "MANUAL_APP") { out = Mode::MANUAL_APP; return true; }
  return false;
}

void settingsLoad() {
  prefs.begin("pakcoy", true);
  gSettings.mode = (Mode)prefs.getUChar("mode", (uint8_t)Mode::AUTO);
  gSettings.interval_s = prefs.getUInt("interval", DEF_INTERVAL_S);
  gSettings.pump_ms = prefs.getUInt("pump_ms", DEF_PUMP_MS);
  gSettings.flow_ml_per_s = prefs.getFloat("flow", DEF_FLOW_ML_PER_S);
  gSettings.soil_dry_adc = prefs.getInt("dry", DEF_SOIL_DRY_ADC);
  gSettings.soil_wet_adc = prefs.getInt("wet", DEF_SOIL_WET_ADC);

  gTotals.auto_ml_today = prefs.getFloat("ml_today", 0);
  gTotals.auto_ml_total = prefs.getFloat("ml_total", 0);
  gTotals.day_key = prefs.getUInt("day", 0);
  gTotals.auto_water_today = prefs.getUChar("n_today", 0);
  gTotals.last_water_ts = prefs.getUInt("last_ts", 0);
  prefs.end();
}

void settingsSave() {
  prefs.begin("pakcoy", false);
  prefs.putUChar("mode", (uint8_t)gSettings.mode);
  prefs.putUInt("interval", gSettings.interval_s);
  prefs.putUInt("pump_ms", gSettings.pump_ms);
  prefs.putFloat("flow", gSettings.flow_ml_per_s);
  prefs.putInt("dry", gSettings.soil_dry_adc);
  prefs.putInt("wet", gSettings.soil_wet_adc);
  prefs.end();
}

void totalsSave() {
  prefs.begin("pakcoy", false);
  prefs.putFloat("ml_today", gTotals.auto_ml_today);
  prefs.putFloat("ml_total", gTotals.auto_ml_total);
  prefs.putUInt("day", gTotals.day_key);
  prefs.putUChar("n_today", gTotals.auto_water_today);
  prefs.putUInt("last_ts", gTotals.last_water_ts);
  prefs.end();
}

static void addNum(String &s, const char *k, float v, int dec) {
  s += '"'; s += k; s += "\":";
  if (isnan(v)) s += "null"; else s += String(v, dec);
  s += ',';
}

String rowToJson(const Row &r) {
  String s = "{";
  s += "\"ts\":"; s += r.ts; s += ',';
  addNum(s, "soil_auto", r.soil_auto, 1);
  addNum(s, "soil_manual", r.soil_manual, 1);
  s += "\"soil_auto_adc\":"; s += r.adc_auto; s += ',';
  s += "\"soil_manual_adc\":"; s += r.adc_manual; s += ',';
  addNum(s, "temp", r.temp, 1);
  addNum(s, "hum", r.hum, 1);
  s += "\"tank_ok\":"; s += r.tank_ok ? "true" : "false"; s += ',';
  s += "\"prediction\":"; s += r.prediction; s += ',';
  s += "\"pump_on\":"; s += r.pump_on ? "true" : "false"; s += ',';
  addNum(s, "volume_ml", r.volume_ml, 1);
  s += "\"source\":\""; s += r.source; s += "\",";
  s += "\"note\":\""; s += r.note; s += "\"";
  s += '}';
  return s;
}
