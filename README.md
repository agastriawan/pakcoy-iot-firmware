# Sistem Penyiraman Otomatis Pakcoy — Firmware & Firebase

Repositori ini berisi **Firmware ESP32 (PRD 2)** dan konfigurasi **Backend Firebase Realtime Database (PRD 3)** untuk sistem penyiraman otomatis tanaman pakcoy.

- Repo ML (PRD 1): `pakcoy-iot-ml`
- Repo Mobile (PRD 4): `pakcoy-iot-mobile`

## Struktur

```text
.
├── PRD Sistem Penyiraman Otomatis Pakcoy.md
├── firebase/                  # PRD 3: Struktur data & Security Rules RTDB
│   ├── database.rules.json
│   ├── seed.json
│   ├── firebase.json
│   ├── .firebaserc.example
│   └── SETUP.md
└── firmware/                  # PRD 2: Firmware ESP32 (PlatformIO)
    ├── platformio.ini
    ├── wokwi.toml & diagram.json
    ├── include/               # config.h, hw.h, sdlog.h, cloud.h, types.h, secrets.example.h
    └── src/                   # main.cpp, hw.cpp, sdlog.cpp, cloud.cpp, settings.cpp
```

## 1. Setup Firebase (PRD 3)
Ikuti panduan langkah demi langkah di [firebase/SETUP.md](firebase/SETUP.md) untuk membuat proyek Spark, akun perangkat ESP32 & anggota tim, mengimpor `seed.json`, dan menerapkan `database.rules.json`.

## 2. Firmware ESP32 & Simulasi Wokwi (PRD 2)
1. Salin `firmware/include/secrets.example.h` menjadi `firmware/include/secrets.h` dan isi kredensial WiFi serta Firebase.
2. Build firmware awal (aturan ambang `< 60%` KL):
   ```powershell
   cd firmware
   python -m platformio run -e esp32dev
   ```
3. Upload & buka Serial Monitor (`115200` baud):
   ```powershell
   python -m platformio run -e esp32dev -t upload -t monitor
   ```
4. **Simulasi Wokwi:** build environment `wokwi` (`python -m platformio run -e wokwi`), lalu jalankan simulasi memakai `firmware/wokwi.toml` dan `firmware/diagram.json`.
5. **Perintah Serial Monitor untuk kalibrasi & debug:**
   - `status` — cek versi firmware, engine (`threshold`/`random_forest`), mode, WiFi, cloud, SD, dan total air.
   - `adc` — baca nilai ADC mentah kedua sensor tanah (`soil_dry_adc` dan `soil_wet_adc`).
   - `pump <ms>` — nyalakan pompa selama `<ms>` milidetik (maks `10000`) untuk kalibrasi debit air dengan gelas ukur.
   - `cycle` — jalankan satu siklus baca sensor dan pencatatan secara langsung.

## 3. Tanam Model Random Forest dari `pakcoy-iot-ml`
Setelah melatih model di repo `pakcoy-iot-ml`, salin `model_rf.h` dan `test_vectors.h` ke `firmware/include/` (atau gunakan flag `--install` bila kedua repo berada dalam satu folder induk):
1. Uji kesamaan prediksi Python vs ESP32 (20 sampel uji):
   ```powershell
   cd firmware
   python -m platformio run -e esp32dev_rftest -t upload -t monitor
   ```
   Pastikan muncul `[RFTEST] cocok 20/20 -> LULUS`.
2. Upload firmware final berbasis Random Forest:
   ```powershell
   python -m platformio run -e esp32dev_rf -t upload
   ```
