#pragma once
// Konfigurasi perangkat keras dan angka default (lihat "Keputusan teknis" di PRD).

#define FW_VERSION "1.0.0"
#define DEVICE_ID "pakcoy01"

// ---------- Pin ESP32 DevKit V1 ----------
#define PIN_SOIL_AUTO   35   // ADC1, pot otomatis (sensor 2, pot kiri)
#define PIN_SOIL_MANUAL 34   // ADC1, pot manual (sensor 1, pot kanan; hanya dipantau)
#define PIN_DHT         4
#define PIN_SD_CS       5    // SCK 18, MISO 19, MOSI 23 (VSPI)
#define SD_SPI_HZ       1000000 // 1 MHz (bawaan 4 MHz): lebih tahan gangguan kabel jumper
#define PIN_FLOAT       27   // INPUT_PULLUP, kabel lain ke GND
#define PIN_RELAY       26
#define PIN_LED         2    // LED bawaan board
// RTC DS3231: SDA 21, SCL 22 (I2C bawaan)

// Modul relay umumnya aktif LOW. Ubah ke 0 bila relay menyala dengan HIGH.
#ifndef RELAY_ACTIVE_LOW
#define RELAY_ACTIVE_LOW 1
#endif

// Level pin float switch saat tandon BERISI air.
// Switch tertutup (terhubung ke GND) saat ada air -> LOW. Balik bila pemasangan terbalik.
#ifndef FLOAT_OK_LEVEL
#define FLOAT_OK_LEVEL LOW
#endif

// Zona waktu WIB (UTC+7). RTC menyimpan UTC.
#define TZ_OFFSET_S (7L * 3600L)

// ---------- Default (bisa diubah dari aplikasi lewat /config) ----------
#define DEF_INTERVAL_S      300     // 5 menit -> 288 baris/hari
#define DEF_PUMP_MS         3000    // 3 detik per siraman
#define DEF_FLOW_ML_PER_S   25.0f   // uji dosis 3 s, 26 Des 2026 (~75 mL)
#define DEF_SOIL_DRY_ADC    3270    // sensor di udara kering = 0% KL
#define DEF_SOIL_WET_ADC    1440    // sensor 2, 15 menit setelah siram (25 Des 2026); cek ulang setelah 24 jam

// ---------- Pengaman pompa (F-3) ----------
#define MAX_PUMP_MS             10000   // durasi maksimum satu siraman
#define MIN_GAP_AUTO_S          1800    // jeda minimum antar siraman otomatis (30 menit)
#define MIN_GAP_APP_S           60      // jeda minimum untuk perintah siram dari aplikasi
#define MAX_AUTO_WATER_PER_DAY  10

// ---------- Keputusan & sensor ----------
#define SOIL_THRESHOLD_PCT  60.0f   // siram bila < 60% KL (aturan versi awal)
#define SOIL_SAMPLES        16      // jumlah bacaan ADC yang dirata-rata
#define ADC_FAULT_LOW       100     // bacaan di luar rentang ini dianggap sensor rusak/tercabut
#define ADC_FAULT_HIGH      4000

// ---------- Jaringan ----------
#define CMD_POLL_MS         5000UL      // cek /command tiap 5 detik
#define CONFIG_POLL_MS      30000UL     // cek /config tiap 30 detik
#define PENDING_FLUSH_MS    30000UL     // kirim ulang data tertunda
#define PENDING_BATCH       20          // baris tertunda per kali kirim
#define FLASHQ_MAX_BYTES    700000      // batas antrean di memori internal (sekitar 1 minggu)
#define WIFI_RETRY_MS       30000UL
#define NTP_RESYNC_MS       (6UL * 3600UL * 1000UL)

#define WDT_TIMEOUT_S       60

#ifndef USE_RF_MODEL
#define USE_RF_MODEL 0
#endif
