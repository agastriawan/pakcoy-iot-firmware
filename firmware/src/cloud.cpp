#include "cloud.h"
#include "config.h"
#include "hw.h"
#include <WiFi.h>
#include <Firebase_ESP_Client.h>
#include "addons/TokenHelper.h"

#if __has_include("secrets.h")
#include "secrets.h"
#else
#warning "include/secrets.h belum ada, memakai secrets.example.h (isi dulu sebelum upload)"
#include "secrets.example.h"
#endif

#if defined(WOKWI_SIM) && WOKWI_SIM
#undef WIFI_SSID
#undef WIFI_PASSWORD
#define WIFI_SSID "Wokwi-GUEST"
#define WIFI_PASSWORD ""
#endif

static FirebaseData fbdo;
static FirebaseAuth fbAuth;
static FirebaseConfig fbCfg;
static bool fbStarted = false;
static uint32_t lastWifiTry = 0;
static const String BASE = String("/devices/") + DEVICE_ID;

void cloudBegin() {
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  lastWifiTry = millis();

  fbCfg.api_key = FIREBASE_API_KEY;
  fbCfg.database_url = FIREBASE_DATABASE_URL;
  fbAuth.user.email = FIREBASE_USER_EMAIL;
  fbAuth.user.password = FIREBASE_USER_PASSWORD;
  fbCfg.token_status_callback = tokenStatusCallback;
  fbCfg.timeout.serverResponse = 10 * 1000;
  fbCfg.timeout.socketConnection = 10 * 1000;
  fbdo.setBSSLBufferSize(4096, 1024);
  fbdo.setResponseSize(4096);
}

bool wifiConnected() { return WiFi.status() == WL_CONNECTED; }

void cloudLoop() {
  if (!wifiConnected()) {
    // Reconnect tanpa blocking; logika siram tetap berjalan
    if (millis() - lastWifiTry > WIFI_RETRY_MS) {
      lastWifiTry = millis();
      Serial.println(F("[WiFi] mencoba sambung ulang..."));
      WiFi.disconnect();
      WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    }
    return;
  }
  if (!fbStarted) {
    Serial.printf("[WiFi] tersambung, IP %s\n", WiFi.localIP().toString().c_str());
    Firebase.begin(&fbCfg, &fbAuth);
    fbStarted = true;
  }
}

bool cloudReady() { return fbStarted && wifiConnected() && Firebase.ready(); }

bool cloudPushHistoryJson(const String &json) {
  if (!cloudReady()) return false;
  FirebaseJson j;
  if (!j.setJsonData(json)) return true;  // baris rusak: buang saja
  FirebaseJsonData d;
  if (!j.get(d, "ts") || d.intValue <= 0) return true;
  String path = BASE + "/history/" + String((uint32_t)d.intValue);
  if (Firebase.RTDB.setJSON(&fbdo, path, &j)) return true;
  Serial.printf("[FB] history gagal: %s\n", fbdo.errorReason().c_str());
  return false;
}

bool cloudPushHistory(const Row &r) {
  if (r.ts == 0) return false;
  return cloudPushHistoryJson(rowToJson(r));
}

static void setNum(FirebaseJson &j, const char *k, float v) {
  if (isnan(v)) j.set(k); else j.set(k, v);  // set(k) = null
}

bool cloudUpdateLive(const Row &r, const char *engine) {
  if (!cloudReady()) return false;
  FirebaseJson j;
  setNum(j, "soil_auto", r.soil_auto);
  setNum(j, "soil_manual", r.soil_manual);
  j.set("soil_auto_adc", r.adc_auto);
  j.set("soil_manual_adc", r.adc_manual);
  setNum(j, "temp", r.temp);
  setNum(j, "hum", r.hum);
  j.set("tank_ok", r.tank_ok);
  j.set("prediction", r.prediction);
  j.set("pump_on", r.pump_on);
  j.set("volume_ml", r.volume_ml);
  j.set("note", r.note);
  j.set("updated_at", (int)r.ts);
  j.set("mode", modeToStr(gSettings.mode));
  j.set("interval_s", (int)gSettings.interval_s);
  j.set("engine", engine);
  j.set("fw", FW_VERSION);
  j.set("rssi", WiFi.RSSI());
  if (Firebase.RTDB.updateNode(&fbdo, BASE + "/live", &j)) return true;
  Serial.printf("[FB] live gagal: %s\n", fbdo.errorReason().c_str());
  return false;
}

bool cloudUpdateTotals() {
  if (!cloudReady()) return false;
  FirebaseJson j;
  j.set("auto_ml_today", gTotals.auto_ml_today);
  j.set("auto_ml_total", gTotals.auto_ml_total);
  return Firebase.RTDB.updateNode(&fbdo, BASE + "/totals", &j);
}

bool cloudFetchTotals(float &autoTotal) {
  if (!cloudReady()) return false;
  if (!Firebase.RTDB.getFloat(&fbdo, BASE + "/totals/auto_ml_total")) return false;
  autoTotal = fbdo.to<float>();
  return true;
}

bool cloudFetchConfig(bool &changed) {
  changed = false;
  if (!cloudReady()) return false;
  if (!Firebase.RTDB.getJSON(&fbdo, BASE + "/config")) return false;
  FirebaseJson &j = fbdo.to<FirebaseJson>();
  FirebaseJsonData d;
  Settings s = gSettings;

  if (j.get(d, "mode")) {
    Mode m;
    if (strToMode(d.to<String>(), m)) s.mode = m;
  }
  if (j.get(d, "interval_s")) {
    int v = d.to<int>();
    if (v >= 60 && v <= 3600) s.interval_s = v;
  }
  if (j.get(d, "pump_ms")) {
    int v = d.to<int>();
    if (v >= 500 && v <= MAX_PUMP_MS) s.pump_ms = v;
  }
  if (j.get(d, "flow_ml_per_s")) {
    float v = d.to<float>();
    if (v > 0 && v <= 200) s.flow_ml_per_s = v;
  }
  if (j.get(d, "soil_dry_adc")) {
    int v = d.to<int>();
    if (v >= 0 && v <= 4095) s.soil_dry_adc = v;
  }
  if (j.get(d, "soil_wet_adc")) {
    int v = d.to<int>();
    if (v >= 0 && v <= 4095) s.soil_wet_adc = v;
  }
  if (s.soil_dry_adc == s.soil_wet_adc) {  // kalibrasi tidak valid
    s.soil_dry_adc = gSettings.soil_dry_adc;
    s.soil_wet_adc = gSettings.soil_wet_adc;
  }

  changed = s.mode != gSettings.mode || s.interval_s != gSettings.interval_s ||
            s.pump_ms != gSettings.pump_ms || s.flow_ml_per_s != gSettings.flow_ml_per_s ||
            s.soil_dry_adc != gSettings.soil_dry_adc || s.soil_wet_adc != gSettings.soil_wet_adc;
  if (changed) gSettings = s;
  return true;
}

bool cloudFetchCommand(RemoteCommand &cmd) {
  cmd.water_now = false;
  cmd.requested_at = 0;
  if (!cloudReady()) return false;
  if (!Firebase.RTDB.getJSON(&fbdo, BASE + "/command")) return false;
  FirebaseJson &j = fbdo.to<FirebaseJson>();
  FirebaseJsonData d;
  if (j.get(d, "water_now")) cmd.water_now = d.typeNum == FirebaseJson::JSON_BOOL ? d.boolValue : d.intValue != 0;
  if (j.get(d, "requested_at")) cmd.requested_at = d.to<double>();
  return true;
}

bool cloudAckCommand(const char *result, uint32_t ts) {
  if (!cloudReady()) return false;
  FirebaseJson j;
  j.set("water_now", false);
  j.set("last_result", result);
  j.set("done_at", (int)ts);
  return Firebase.RTDB.updateNode(&fbdo, BASE + "/command", &j);
}
