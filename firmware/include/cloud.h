#pragma once
#include <Arduino.h>
#include "types.h"

struct RemoteCommand {
  bool water_now;
  double requested_at;
};

void cloudBegin();
void cloudLoop();           // reconnect WiFi + mulai Firebase saat WiFi tersambung (F-7)
bool wifiConnected();
bool cloudReady();

bool cloudPushHistory(const Row &r);
bool cloudPushHistoryJson(const String &json);   // untuk antrean kirim ulang
bool cloudUpdateLive(const Row &r, const char *engine);
bool cloudUpdateTotals();
// Ambil /config. changed = true bila ada nilai yang berubah dan valid.
bool cloudFetchConfig(bool &changed);
bool cloudFetchCommand(RemoteCommand &cmd);
bool cloudAckCommand(const char *result, uint32_t ts);
// Ambil total dari cloud (dipakai bila NVS kosong setelah flash ulang)
bool cloudFetchTotals(float &autoTotal);
