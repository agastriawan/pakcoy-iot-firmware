#pragma once
#include <Arduino.h>
#include "types.h"

// Antrean cadangan di memori internal ESP32 (LittleFS).
// Dipakai bila WiFi/Firebase putus dan microSD tidak tersedia.
bool flashqBegin();
bool flashqAppend(const Row &r);
size_t flashqBytes();  // ukuran antrean (0 = kosong)
// Kirim ulang paling banyak maxRows baris. Mengembalikan jumlah yang terkirim.
int flashqFlush(bool (*sender)(const String &json), int maxRows);
