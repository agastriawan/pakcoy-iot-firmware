#pragma once
#include <Arduino.h>
#include "types.h"

bool sdBegin();
bool sdOk();
// Tulis baris ke log harian /log/YYYYMMDD.csv (F-5)
void sdAppendDaily(const Row &r, bool sent);
// Antrean baris yang belum terkirim ke Firebase (JSON per baris)
void sdAppendPending(const Row &r);
bool sdHasPending();
// Kirim ulang antrean. sender mengembalikan true bila berhasil.
// Mengembalikan jumlah baris yang berhasil dikirim.
int sdFlushPending(bool (*sender)(const String &json), int maxRows);
