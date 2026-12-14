# PRD Sistem Penyiraman Otomatis Pakcoy

Dec 14, 2026 · @BarudakDev

## Ringkasan sistem

Ada empat software yang perlu dibuat: pipeline training Random Forest, firmware ESP32, backend Firebase, dan aplikasi mobile. Model Random Forest memang harus dilatih sendiri, tetapi keputusan siram dijalankan **di ESP32**, bukan di aplikasi mobile atau laptop. Dengan begitu sistem tetap jalan selama 20 hari uji pot walaupun HP mati atau laptop dimatikan.

Peran masing-masing input dan output:

- **Input utama** = sensor (kelembapan tanah, suhu, kelembapan udara) yang dibaca ESP32, bukan aplikasi.
- **Output utama** = relay yang menyalakan pompa, juga dikendalikan ESP32.
- **Aplikasi mobile** = layar pemantauan dan kendali: menampilkan data sensor dan keputusan model, mengganti mode, menyiram manual, dan mencatat penyiraman pot manual. Aplikasi bersifat opsional untuk operasi; sistem tidak bergantung padanya.
- **Firebase** = jembatan antara ESP32 dan aplikasi, pengganti server laptop. Paket gratis (Spark) cukup.

&#91;embedded content: system architecture · 4 software parts\]

Model dilatih sekali di laptop lalu ditanam ke ESP32; setelah itu laptop tidak diperlukan, dan Firebase serta aplikasi hanya memantau dan mengendalikan.

| No | Software | Dijalankan di | Bahasa / tools | Kapan dipakai |
| --- | --- | --- | --- | --- |
| 1 | Pipeline ML Random Forest | Laptop / Google Colab | Python, scikit-learn, micromlgen | Sekali sebelum uji pot (latih ulang bila perlu) |
| 2 | Firmware ESP32 | ESP32 | C++ (Arduino IDE / PlatformIO) | Terus-menerus selama 20 hari |
| 3 | Backend cloud | Firebase Realtime Database | Konfigurasi + security rules, tanpa kode server | Terus-menerus |
| 4 | Aplikasi mobile | HP Android | Flutter atau Kodular / MIT App Inventor | Saat ingin memantau atau mengendalikan |

Hardware: ESP32, 2 sensor tanah kapasitif v2.0 (satu per pot), DHT22, RTC DS3231, modul microSD SPI 3,3 V, relay 5 V 1 channel + pompa mini submersible 3–5 V, float switch di tandon air, adaptor 5 V 3 A. Tidak ada sensor aliran air, jadi volume air dihitung dari durasi pompa × debit hasil kalibrasi.

## PRD 1: Pipeline machine learning (Random Forest)

**Tujuan:** menghasilkan model Random Forest kecil yang memutuskan "siram" atau "tidak siram" dari data sensor, lalu mengekspornya menjadi file `.h` yang bisa ditanam di firmware ESP32.

**Pengguna:** anggota tim yang memegang bagian ML (dijalankan di laptop atau Google Colab, tidak perlu menyala saat uji pot).

### Input dan output

| Item | Isi |
| --- | --- |
| Fitur (input model) | kelembapan tanah (%), suhu udara (°C), kelembapan udara (%), jam dalam sehari (0–23) |
| Label (output model) | 1 = siram, 0 = tidak siram |
| Output pipeline | `model_rf.h` (kode C dari micromlgen), laporan metrik, grafik confusion matrix dan feature importance |

### Kebutuhan fungsional

1. **Pengumpulan data:** membaca CSV dari microSD ESP32 (atau ekspor Firebase) dengan kolom: timestamp, soil, temp, hum, label.
2. **Pelabelan:** label awal dibuat dengan aturan pakar untuk pakcoy (misalnya siram bila kelembapan tanah di bawah ambang yang ditentukan dari literatur), lalu dicek manual oleh tim. Ambang pastinya dikutip dari referensi di BAB II.
3. **Pra-proses:** buang data kosong atau di luar rentang sensor, kalibrasi nilai ADC tanah ke persen (titik kering di udara dan titik basah di air).
4. **Training:** `RandomForestClassifier` dengan pembagian 80/20 terstratifikasi dan 5-fold cross-validation. Hyperparameter dibatasi agar muat di ESP32: `n_estimators` 10–20, `max_depth` ≤ 6.
5. **Evaluasi:** accuracy, precision, recall, F1, confusion matrix, feature importance. Angka ini masuk BAB III.
6. **Ekspor:** `micromlgen.port(model)` → `model_rf.h`, lalu uji bahwa prediksi C di ESP32 sama dengan prediksi Python untuk 20 sampel uji.

### Kebutuhan non-fungsional

- Ukuran `model_rf.h` hasil kompilasi muat di flash ESP32 dengan sisa ruang untuk WiFi dan Firebase (targetkan di bawah \~100 KB).
- Notebook dapat dijalankan ulang dari awal (seed acak tetap, misalnya `random_state=42`).

### Kriteria selesai

- [ ] Dataset berlabel tersimpan sebagai CSV di repo/Drive kelompok
- [ ] Notebook training berjalan dari awal sampai akhir tanpa error
- [ ] Metrik evaluasi dan grafik tersimpan untuk BAB III
- [ ] `model_rf.h` lolos uji kesamaan prediksi Python vs ESP32

**Risiko:** data sendiri baru ada setelah beberapa hari pengamatan. Cadangannya: latih versi awal dari dataset publik penyiraman tanaman (misalnya dari Kaggle), lalu latih ulang dengan data pot sendiri.

## PRD 2: Firmware ESP32

**Tujuan:** membaca sensor, menjalankan model Random Forest di perangkat, menyalakan pompa pot otomatis, mencatat volume air, lalu menyimpan data ke microSD dan mengirimnya ke Firebase.

**Prinsip utama:** firmware harus tetap menyiram dengan benar walaupun WiFi putus, Firebase tidak bisa diakses, atau aplikasi tidak dibuka.

### Siklus kerja (setiap interval, misalnya 5 menit)

1. Baca kelembapan tanah kedua pot, suhu, kelembapan udara, dan status float switch; ambil rata-rata beberapa bacaan untuk meredam noise.
2. Ambil jam dari RTC DS3231; saat WiFi tersambung, RTC disinkronkan ke NTP.
3. Bila mode **AUTO**: jalankan `model_rf.h` → bila hasil = siram, nyalakan pompa selama durasi tetap (misalnya 3 detik) lalu hitung volumenya dari durasi × debit pompa hasil kalibrasi. Pompa tidak dinyalakan bila float switch menandakan tandon kosong.
4. Bila mode **MANUAL\_APP**: pompa hanya menyala saat ada perintah dari aplikasi.
5. Tulis satu baris ke microSD: timestamp, soil\_auto, soil\_manual, temp, hum, tank\_ok, prediksi, pompa\_on, volume\_ml.
6. Kirim data yang sama ke Firebase bila WiFi tersambung; bila tidak, tandai baris sebagai belum terkirim dan kirim ulang nanti.

### Kebutuhan fungsional

| ID | Kebutuhan |
| --- | --- |
| F-1 | Kalibrasi sensor tanah (nilai ADC kering dan basah) disimpan di flash dan bisa diubah dari aplikasi |
| F-2 | Inferensi Random Forest berjalan lokal di ESP32 |
| F-3 | Pengaman pompa: maksimal durasi per siraman dan jeda minimum antar siraman (misalnya 30 menit) agar tidak banjir bila sensor rusak; pompa dikunci bila tandon kosong (float switch) agar tidak jalan kering |
| F-4 | Hitung volume air (mL) = durasi pompa × debit hasil kalibrasi; simpan total harian dan kumulatif |
| F-5 | Log CSV harian di microSD (satu file per hari) |
| F-6 | Sinkron ke Firebase: data terbaru, riwayat, dan baca perintah (mode, siram manual, interval) |
| F-7 | Reconnect WiFi otomatis tanpa menghentikan logika siram |
| F-8 | LED atau Serial Monitor menampilkan status untuk debugging |

### Kebutuhan non-fungsional

- Berjalan 20 hari tanpa restart manual; watchdog timer aktif.
- Setelah listrik padam dan menyala lagi, mode dan total volume dilanjutkan dari flash/microSD.
- Bisa diuji dulu di simulasi Wokwi (sensor tanah diganti potensiometer, pompa diganti LED).

### Kriteria selesai

- [ ] Simulasi Wokwi berjalan dengan model RF tertanam
- [ ] Uji meja 24 jam tanpa crash dengan hardware asli
- [ ] Debit pompa sudah dikalibrasi dengan gelas ukur (3 kali ukur, catat rata-rata mL/detik)
- [ ] Data tetap tercatat di microSD saat WiFi sengaja dimatikan

## PRD 3: Backend cloud (Firebase Realtime Database)

**Tujuan:** menjadi tempat pertukaran data antara ESP32 dan aplikasi tanpa server laptop. Tidak ada kode server; yang dibuat hanya struktur data, akun, dan security rules.

### Struktur data

```
/devices/pakcoy01/
  live/        soil_auto, soil_manual, temp, hum, tank_ok, prediction, pump_on, updated_at
  config/      mode (AUTO | MANUAL_APP), interval_s, pump_ms, flow_ml_per_s, soil_dry_adc, soil_wet_adc
  command/     water_now (true/false), requested_at
  totals/      auto_ml_today, auto_ml_total, manual_ml_total
  history/<timestamp>/   soil_auto, soil_manual, temp, hum, prediction, pump_on, volume_ml
  manual_log/<timestamp>/ volume_ml, note, by
```

### Kebutuhan

| ID | Kebutuhan |
| --- | --- |
| B-1 | Satu proyek Firebase milik kelompok, paket Spark (gratis) |
| B-2 | Autentikasi: ESP32 memakai akun email khusus perangkat; aplikasi memakai akun anggota tim |
| B-3 | Security rules: hanya akun yang login yang bisa baca/tulis; ESP32 tidak boleh menulis ke `config` |
| B-4 | `history` dikirim tiap interval; ukuran 20 hari × 288 baris/hari tetap jauh di bawah kuota gratis |
| B-5 | Ekspor JSON/CSV dari konsol Firebase untuk analisis BAB III |

### Kriteria selesai

- [ ] ESP32 berhasil menulis `live` dan `history`
- [ ] Aplikasi berhasil membaca `live` dan menulis `command`
- [ ] Akses tanpa login ditolak oleh rules

## PRD 4: Aplikasi mobile

**Tujuan:** memantau kondisi pot dan keputusan model secara real-time, mengendalikan pompa bila perlu, dan mencatat penyiraman pot manual supaya perbandingan pemakaian air bisa dihitung.

**Pengguna:** empat anggota kelompok (dan dosen saat demo). Platform: Android.

### Layar dan fitur

| Layar | Isi | Prioritas |
| --- | --- | --- |
| Login | Email dan password Firebase | Wajib |
| Dashboard | Kelembapan tanah kedua pot, suhu, kelembapan udara, keputusan RF terakhir (siram / tidak), status pompa, status tandon air, waktu update terakhir, indikator perangkat online/offline | Wajib |
| Kontrol | Pilih mode AUTO atau MANUAL\_APP; tombol "Siram sekarang" (hanya aktif di mode MANUAL\_APP, dengan konfirmasi) | Wajib |
| Catat siraman manual | Form volume (mL) + catatan, untuk pot manual yang disiram dengan gelas ukur | Wajib |
| Riwayat | Grafik kelembapan tanah per hari dan daftar kejadian siram | Wajib |
| Perbandingan air | Total air pot otomatis vs pot manual (mL) dan persentase penghematan | Wajib |
| Pengaturan | Interval baca, durasi pompa, kalibrasi tanah | Opsional |

### Kebutuhan non-fungsional

- Data dashboard muncul dalam ≤ 5 detik setelah ESP32 mengirim.
- Bila data terakhir lebih tua dari 2× interval, tampilkan peringatan "perangkat offline".
- Teks antarmuka dalam bahasa Inggris agar konsisten dengan paper dan presentasi.

### Pilihan teknologi

- **Kodular / MIT App Inventor:** paling cepat dibuat, ada komponen Firebase siap pakai; grafik terbatas.
- **Flutter + paket `firebase_database` dan `fl_chart`:** tampilan dan grafik lebih bagus; perlu belajar Dart.

### Kriteria selesai

- [ ] Dashboard menampilkan data live dari ESP32
- [ ] Ganti mode dan tombol siram dari aplikasi benar-benar menggerakkan pompa
- [ ] Catatan siraman manual tersimpan di `manual_log`
- [ ] Layar perbandingan menampilkan angka penghematan air
- [ ] File APK bisa dipasang di HP anggota kelompok

## Keputusan teknis

Semua angka di bagian ini adalah nilai awal yang dipakai untuk coding. Penyiraman mulai saat tanah di bawah 60% kapasitas lapang (KL) dan diisi sampai sekitar 80% KL. Aplikasi dibuat dengan Kodular.

### Pin ESP32 (DevKit V1)

| Komponen | Pin ESP32 | Catatan |
| --- | --- | --- |
| Sensor tanah pot otomatis (AOUT) | GPIO34 | ADC1, khusus input. Pin ADC2 tidak bisa dibaca saat WiFi aktif |
| Sensor tanah pot manual (AOUT) | GPIO35 | ADC1. Hanya dipantau, tidak memicu pompa |
| DHT22 (DATA) | GPIO4 | Modul sudah punya pull-up |
| RTC DS3231 (SDA, SCL) | GPIO21, GPIO22 | I2C bawaan, VCC ke 3,3 V |
| microSD (CS, SCK, MISO, MOSI) | GPIO5, 18, 19, 23 | SPI bawaan (VSPI), VCC ke 3,3 V |
| Float switch | GPIO32 | `INPUT_PULLUP`, kabel satunya ke GND |
| Relay (IN) | GPIO26 | VCC relay ke 5 V; cek apakah modul aktif LOW |
| Pompa | Relay COM–NO dari jalur 5 V | Dioda 1N4007 terbalik paralel di terminal pompa |
| Daya | Adaptor 5 V 3 A → DC jack → VIN ESP32, relay, pompa | Kapasitor 470 µF di jalur 5 V dekat pompa untuk meredam lonjakan |

### Angka default firmware

| Parameter | Nilai awal | Alasan |
| --- | --- | --- |
| Interval baca sensor | 5 menit | 288 baris per hari, cukup rapat untuk tanah di pot |
| Durasi pompa per siraman | 3 detik | Dikalibrasi ulang agar satu siraman menaikkan tanah dari \~60% ke \~80% KL |
| Jeda minimum antar siraman | 30 menit | Air perlu waktu meresap sebelum sensor membaca kenaikan |
| Batas siraman per hari | 10 kali | Pengaman bila sensor rusak atau tercabut |

### Ambang dan pelabelan data

- Kelembapan tanah dinyatakan dalam % KL. Titik 100% = bacaan sensor 24 jam setelah pot disiram sampai jenuh dan dibiarkan menetes (metode drainase bebas). Titik 0% = sensor di udara kering.
- Label siram = 1 bila tanah < 60% KL, selain itu 0. [Studi pakchoi di Agronomy (MDPI, 2020)](https://mdpi.com/2073-4395/10/9/1257) memulai irigasi di bawah 60% KL dan mengisi sampai 80% KL. [Penelitian Undip](https://eprints2.undip.ac.id/id/eprint/56923/1/SKRIPSI%20FARHANI%20NIZA%20-1-30.pdf) menemukan 80% KL memberi hasil pakcoy terbaik, tidak berbeda nyata dengan 100% KL.
- Sumber data: data pot sendiri dari tahap pengumpulan data (4 hari). Dataset publik hanya cadangan bila pot belum siap.
- Label dari aturan ambang dikoreksi manual bila tanaman tampak layu. Tanpa koreksi ini, Random Forest hanya mempelajari ulang ambang; hal ini perlu ditulis sebagai keterbatasan di paper.

### Aplikasi

Kodular, karena komponen Firebase-nya siap pakai dan waktu pengerjaan singkat. Flutter hanya dipakai bila ada anggota yang sudah menguasai Dart.

### Protokol pot manual

- Disiram 2 kali sehari, pukul 07.00 dan 16.00. Pola pagi dan sore termasuk perlakuan terbaik dalam [studi frekuensi penyiraman pakcoy di UNISDA](https://e-jurnal.unisda.ac.id/index.php/agro/article/download/9624/3952).
- Volume per siraman tetap selama 20 hari. Di hari pertama, ukur dengan gelas ukur berapa mL air yang dibutuhkan sampai air mulai menetes dari lubang bawah pot.
- Penyiram bergiliran sesuai jadwal kelompok. Setiap siraman dicatat di aplikasi (layar "Catat siraman manual").

### Kondisi kedua pot

- Ukuran pot atau polybag sama, media tanam sama (tanah dan kompos 1:1, ditimbang sama berat).
- Bibit berumur sama dengan jumlah daun yang sama, dipindah tanam di hari yang sama.
- Kedua pot diletakkan berdampingan dengan cahaya dan naungan yang sama.

## Urutan pengerjaan

Firmware dan Firebase dikerjakan duluan karena keduanya menghasilkan data untuk melatih model; aplikasi bisa dikerjakan paralel.

1. Siapkan proyek Firebase dan struktur data (PRD 3).
2. Firmware versi awal tanpa ML: baca sensor, log ke microSD dan Firebase, siram dengan aturan ambang (PRD 2). Uji dulu di Wokwi.
3. Kumpulkan dan beri label data beberapa hari dari pot (atau pakai dataset publik sebagai awal).
4. Latih Random Forest dan ekspor `model_rf.h` (PRD 1).
5. Tanam model ke firmware dan ganti aturan ambang dengan prediksi RF.
6. Aplikasi mobile: dashboard dan kontrol dulu, lalu riwayat dan perbandingan air (PRD 4).
7. Uji pot 20 hari: pot otomatis vs pot manual, lalu ekspor data untuk BAB III.

| Software | Penanggung jawab |
| --- | --- |
| Pipeline ML |  |
| Firmware ESP32 |  |
| Firebase |  |
| Aplikasi mobile |  |

## Keputusan yang belum diambil

- Ukuran breadboard pinjaman kampus: bila bukan 830 titik, tata letak rangkaian disesuaikan.
- Debit pompa (mL/detik) baru diketahui setelah kalibrasi; durasi pompa 3 detik bisa berubah.
