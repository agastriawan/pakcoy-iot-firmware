#pragma once
#include <Arduino.h>
#include "types.h"

struct Readings {
  int adc_auto, adc_manual;
  float soil_auto, soil_manual;   // % KL, NAN bila sensor rusak
  float temp, hum;                // NAN bila DHT gagal
  bool tank_ok;
};

struct PumpResult {
  uint32_t ms;        // durasi nyala sebenarnya
  float ml;           // volume = durasi x debit
  bool aborted;       // berhenti karena tandon kosong
};

void hwBegin();

// Sensor
Readings readSensors();
int readSoilAdc(int pin);
float adcToPct(int adc);
bool readTankOk();

// Pompa (blocking, maksimal MAX_PUMP_MS, berhenti bila tandon kosong)
PumpResult runPump(uint32_t ms);
void relayOff();

// Waktu
uint32_t nowUtc();            // 0 bila jam belum valid
bool timeValid();
int localHour(uint32_t utc);
uint32_t localDayKey(uint32_t utc);   // YYYYMMDD
String localIso(uint32_t utc);        // "YYYY-MM-DD HH:MM:SS"
void timeSyncTick(bool wifiConnected);
