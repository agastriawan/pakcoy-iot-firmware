# Panduan Setup Firebase (PRD 3)

Proyek ini menggunakan **Firebase Realtime Database** paket **Spark (gratis)** tanpa kode server.

## 1. Buat Proyek & Realtime Database

1. Buka [Firebase Console](https://console.firebase.google.com/) dan buat proyek baru (mis. `pakcoy-iot`).
2. Di menu kiri, pilih **Build → Realtime Database → Create Database**.
3. Pilih lokasi server (disarankan `asia-southeast1` / Singapura) dan mulai dalam **Locked mode**.
4. Catat **Database URL** (contoh: `https://pakcoy-iot-default-rtdb.asia-southeast1.firebasedatabase.app`, tanpa `/` di akhir).

## 2. Aktifkan Authentication (Akun Perangkat & Anggota)

Sesuai kebutuhan B-2, ESP32 memakai akun email khusus perangkat, sedangkan anggota tim memakai akun masing-masing.

1. Di menu kiri, pilih **Build → Authentication → Get started**.
2. Pada tab **Sign-in method**, aktifkan **Email/Password**.
3. Pada tab **Users**, klik **Add user** untuk membuat:
   - **1 akun khusus ESP32** (mis. `esp32-pakcoy01@example.com` + password kuat).
   - **Akun anggota tim** (4 anggota kelompok).
4. Catat **User UID** masing-masing akun dari daftar Users.

## 3. Impor Struktur Data Awal (`seed.json`)

1. Buka [`firebase/seed.json`](seed.json), ganti placeholder UID:
   - `REPLACE_WITH_ESP32_ACCOUNT_UID` → UID akun ESP32.
   - `REPLACE_WITH_MEMBER_1_UID` s.d. `4` → UID akun anggota tim (hapus jika kurang dari 4).
2. Di Firebase Console → **Realtime Database → Data**, klik ikon tiga titik (⋮) di root atau buat node `/devices/pakcoy01`, lalu pilih **Import JSON** dan unggah `seed.json` ke path `/devices/pakcoy01`.

Struktur akhir di database:
```text
/devices/pakcoy01/
  meta/       device_uid, members/<uid>: true
  config/     mode, interval_s, pump_ms, flow_ml_per_s, soil_dry_adc, soil_wet_adc
  command/    water_now, requested_at
  totals/     auto_ml_today, auto_ml_total, manual_ml_total
  live/       (diisi otomatis oleh ESP32)
  history/    (diisi otomatis oleh ESP32)
  manual_log/ (diisi oleh aplikasi mobile nanti)
```

## 4. Terapkan Security Rules (`database.rules.json`)

- **Melalui Console:** buka tab **Rules** di Realtime Database, salin seluruh isi [`firebase/database.rules.json`](database.rules.json), lalu klik **Publish**.
- **Atau melalui Firebase CLI:** salin `.firebaserc.example` menjadi `.firebaserc`, isi ID proyek Anda, lalu jalankan `firebase deploy --only database` di folder `firebase/`.

Ringkasan aturan akses:
- Akses tanpa login (`auth == null`) ditolak.
- ESP32 (`device_uid`) hanya boleh menulis `live`, `history`, `totals/auto_ml_today`, `totals/auto_ml_total`, dan memperbarui `command` (ack). ESP32 **tidak bisa** menulis `config` maupun `meta`.
- Anggota tim (`members/<uid> === true`) bisa membaca semua data perangkat, mengubah `config`, mengirim `command`, serta mencatat `manual_log` dan `totals/manual_ml_total`.

## 5. Isi Kredensial Firmware & Verifikasi

1. Ambil **Web API Key** dari **Project Settings (ikon gerigi) → General → Web API Key**.
2. Salin `firmware/include/secrets.example.h` menjadi `firmware/include/secrets.h` dan isi `WIFI_SSID`, `WIFI_PASSWORD`, `FIREBASE_API_KEY`, `FIREBASE_DATABASE_URL`, `FIREBASE_USER_EMAIL`, dan `FIREBASE_USER_PASSWORD`.
3. Untuk menguji rules sebelum upload firmware, gunakan **Rules Playground** di tab Rules Realtime Database:
   - Simulasikan `get` / `set` tanpa autentikasi → **Denied**.
   - Simulasikan `set` ke `/devices/pakcoy01/config/mode` dengan UID ESP32 → **Denied**.
   - Simulasikan `set` ke `/devices/pakcoy01/live` dengan UID ESP32 → **Allowed**.
