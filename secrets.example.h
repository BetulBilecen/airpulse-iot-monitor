// Bu dosyayı "secrets.h" adıyla kopyala ve kendi bilgilerinle doldur.
// secrets.h dosyasını .gitignore'a ekle; GitHub'a sadece bu örnek dosya gitsin.

#pragma once

#define WIFI_SSID      "_bb_"
#define WIFI_PASSWORD  "20032031"

#define MQTT_SERVER    "192.168.1.10"   // Mosquitto'nun çalıştığı bilgisayarın IP'si
#define MQTT_PORT      1883

// Mosquitto'da kullanıcı/parola tanımlamadıysan boş bırak ("")
#define MQTT_USER      ""
#define MQTT_PASSWORD  ""
