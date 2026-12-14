#pragma once
// Salin file ini menjadi include/secrets.h lalu isi nilainya.
// secrets.h tidak ikut masuk git.

#define WIFI_SSID     "NAMA_WIFI"
#define WIFI_PASSWORD "PASSWORD_WIFI"

// Firebase console > Project settings > General > Web API Key
#define FIREBASE_API_KEY      "REPLACE_WITH_WEB_API_KEY"
// Firebase console > Realtime Database (tanpa slash di akhir)
#define FIREBASE_DATABASE_URL "https://REPLACE-default-rtdb.asia-southeast1.firebasedatabase.app"
// Akun email khusus perangkat (Authentication > Users)
#define FIREBASE_USER_EMAIL    "esp32-pakcoy01@example.com"
#define FIREBASE_USER_PASSWORD "REPLACE_WITH_DEVICE_PASSWORD"
