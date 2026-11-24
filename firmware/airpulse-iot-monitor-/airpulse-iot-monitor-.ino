// ============================================================
//  HAVANIN NABZI — ESP32 Hava Kalitesi Ölçüm Düğümü
// ============================================================

#include <ArduinoJson.h>       // JSON formatında veri oluşturmak için
#include <WiFi.h>              // ESP32 Wi-Fi bağlantısı
#include <Wire.h>              // I2C haberleşmesi
#include <Adafruit_Sensor.h>   // Adafruit sensör altyapısı
#include <Adafruit_BME680.h>   // BME680 sensörü
#include <Preferences.h>       // ESP32 kalıcı hafızası
#include <PubSubClient.h>      // MQTT haberleşmesi

#include "secrets.h"           // Wi-Fi ve MQTT bilgileri (secrets.example.h dosyasını secrets.h adıyla kopyalayıp kendi bilgilerinizi girin)


// ------------------------------------------------------------
// 1. CİHAZ VE MQTT AYARLARI (DEVICE AND MQTT SETTINGS)
// ------------------------------------------------------------

const char* DEVICE_ID = "air-pulse-01";   // Birden fazla cihaz olması durumunda her cihazı ayırt etmek için

// Kalıcı hafızadaki (Preferences) alan adı
const char* PREF_NAMESPACE = "air-pulse";

// Ölçüm verisinin gideceği topic
const char* MQTT_TOPIC_DATA   = "air-pulse/sensor/data";

// Cihazın çevrimiçi/çevrimdışı durumu (retained + Last Will)
const char* MQTT_TOPIC_STATUS = "air-pulse/sensor/status";


// ------------------------------------------------------------
// 2. PIN TANIMLAMALARI (PIN DEFINITIONS)
// ------------------------------------------------------------

#define FAN_PIN    23
#define MQ3_PIN    34
#define MQ4_PIN    35
#define MQ135_PIN  32


// ------------------------------------------------------------
// 3. FAN EŞİKLERİ (FAN THRESHOLDS)
// ------------------------------------------------------------

const int   FAN_MQ135_ESIK    = 800;   // MQ135 değeri bunu aşarsa fan açılır
const float FAN_SICAKLIK_ESIK = 35;    // Sıcaklık bunu aşarsa fan açılır (°C)


// ------------------------------------------------------------
// 4. NESNELER VE DEĞİŞKENLER (OBJECTS AND VARIABLES)
// ------------------------------------------------------------

Preferences preferences;
Adafruit_BME680 bme;
WiFiClient espClient;
PubSubClient mqttClient(espClient);

int oturum_id;                 // Her açılışta 1 artan ölçüm oturumu numarası
int gonderim_sayaci = 0;
unsigned long oturumBaslangic;


// ------------------------------------------------------------
// 5. REFERANS DEĞERLERİ (REFERENCE VALUES)
// ------------------------------------------------------------
// Cihaz açıldığında ölçülen "temiz hava" değerleridir.
// Sonraki ölçümler bu değerlere göre yüzde sapma olarak hesaplanır.

int   referansMQ3 = 0;
int   referansMQ4 = 0;
int   referansMQ135 = 0;
float referansGasRes = 0;


// ------------------------------------------------------------
// 6. HAREKETLİ ORTALAMA - son 10 ölçüm (MOVING AVERAGE - last 10 readings)
// ------------------------------------------------------------

const int FILTRE_BOYUTU = 10;

int mq3_liste[FILTRE_BOYUTU];
int mq4_liste[FILTRE_BOYUTU];
int mq135_liste[FILTRE_BOYUTU];

int filtre_indeksi = 0;

const unsigned long INTERVAL = 60000;   // Veri gönderim aralığı: 1 dakika (ms)
unsigned long lastSendTime = 0;


// ============================================================
// KALICI HAFIZAYI SIFIRLAMA (RESETTING PERSISTENT MEMORY)
// ============================================================

// Oturum numarasını 1'e döndürür.
void hafizayiSifirla() {
  preferences.begin(PREF_NAMESPACE, false);
  preferences.clear();
  preferences.end();

  Serial.println();
  Serial.println(">>> [SİSTEM] Kalıcı hafıza sıfırlandı.");
  Serial.println(">>> [SİSTEM] Oturum no 1'den başlayacak.");
}


// ============================================================
// Wi-Fi BAĞLANTISI (WI-FI CONNECTION)
// ============================================================

void wifiBaglan() {

  Serial.println();
  Serial.println("---------------------------------");
  Serial.println("Wi-Fi bağlantısı başlatılıyor...");
  Serial.println("---------------------------------");

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }

  Serial.println();
  Serial.println("Wi-Fi bağlantısı başarılı!");
  Serial.print("ESP32 IP Adresi: ");
  Serial.println(WiFi.localIP());
}


// ============================================================
// MQTT BROKER'A BAĞLANMA (CONNECTING TO THE MQTT BROKER)
// ============================================================

void mqttBaglan() {

  while (!mqttClient.connected()) {

    Serial.print("MQTT Broker'a bağlanılıyor... ");

    // Her oturum için benzersiz istemci kimliği
    String clientID = String(DEVICE_ID) + "_" + String(oturum_id);

    // Mosquitto'da kullanıcı/parola tanımlıysa kullanılır, değilse anonim bağlanılır.
    const char* kullanici = (strlen(MQTT_USER) > 0) ? MQTT_USER : NULL;
    const char* parola    = (strlen(MQTT_PASSWORD) > 0) ? MQTT_PASSWORD : NULL;

    // Last Will: Cihaz beklenmedik şekilde koparsa broker "offline" mesajı yayınlar.
    bool baglandi = mqttClient.connect(
        clientID.c_str(),
        kullanici,
        parola,
        MQTT_TOPIC_STATUS,   // Will topic
        0,                   // Will QoS: 0 (karşı taraftan onay mesajı beklenmez)
        true,                // Will retained: mesaj broker'da kalıcı tutulur (online/offline durumu için)
        "offline"            // Will mesajı
    );

    if (baglandi) {
      Serial.println("BAĞLANDI!");

      // Çevrimiçi olduğumuzu bildir.
      mqttClient.publish(MQTT_TOPIC_STATUS, "online", true);

      Serial.print("Veri topic'i: ");
      Serial.println(MQTT_TOPIC_DATA);

      Serial.print("Durum topic'i: ");
      Serial.println(MQTT_TOPIC_STATUS);
    }

    else {
      Serial.print("BAĞLANAMADI. Hata kodu: ");
      Serial.println(mqttClient.state());
      delay(5000);
    }
  }
}



void setup() {

  Serial.begin(115200);
  delay(1000);

  // ----------------------------------------------------------
  // FAN
  // ----------------------------------------------------------
  pinMode(FAN_PIN, OUTPUT);
  digitalWrite(FAN_PIN, LOW);   // Başlangıçta fan kapalı

  // ----------------------------------------------------------
  // KALICI HAFIZA: OTURUM NUMARASI (PERSISTENT MEMORY: SESSION NUMBER)
  // ----------------------------------------------------------

  // hafizayiSifirla();   // Oturum numarasını sıfırlamak için bu satırın yorumunu kaldırın, kodu yükleyin, ardından tekrar yorum satırı yapın.

  preferences.begin(PREF_NAMESPACE, false);
  oturum_id = preferences.getInt("sonOturum_id", 0);
  oturum_id++;
  preferences.putInt("sonOturum_id", oturum_id);
  preferences.end();

  Serial.println();
  Serial.println("->->->->->->->->->->->->->->->->->->");
  Serial.println("HAVANIN NABZI BAŞLATILIYOR");
  Serial.println("->->->->->->->->->->->->->->->->->->");

  Serial.print("Cihaz: ");
  Serial.println(DEVICE_ID);
  Serial.print("Oturum No: ");
  Serial.println(oturum_id);

  // ----------------------------------------------------------
  // Wi-Fi VE MQTT AYARLARI (WI-FI AND MQTT SETTINGS)
  // ----------------------------------------------------------
  wifiBaglan();

  mqttClient.setServer(MQTT_SERVER, MQTT_PORT);
  mqttClient.setBufferSize(768);   // JSON'un rahat sığması için

  // ----------------------------------------------------------
  // BME680 BAŞLATMA (BME680 INITIALIZATION)
  // ----------------------------------------------------------
  Serial.println();
  Serial.println("BME680 başlatılıyor...");

  if (!bme.begin()) {
    Serial.println("BME680 bulunamadı! Bağlantıları kontrol et.");
    while (1) {
      delay(1000);
    }
  }

  Serial.println("BME680 başarıyla başlatıldı.");

  bme.setTemperatureOversampling(BME680_OS_8X);
  bme.setHumidityOversampling(BME680_OS_2X);
  bme.setGasHeater(320, 150);   // 320 °C, 150 ms

  // ----------------------------------------------------------
  // REFERANS DEĞERLERİN ALINMASI (CAPTURING REFERENCE VALUES)
  // ----------------------------------------------------------

  Serial.println();
  Serial.println("Referans (başlangıç) değerleri hazırlanıyor...");
  Serial.println("Sensörlerin ısınması için 5 sn bekleniyor...");

  delay(30000);

  if (bme.performReading()) {

    referansMQ3    = analogRead(MQ3_PIN);
    referansMQ4    = analogRead(MQ4_PIN);
    referansMQ135  = analogRead(MQ135_PIN);
    referansGasRes = bme.gas_resistance / 1000.0;   // kOhm

    Serial.println("Referans değerleri:");
    Serial.printf("MQ3: %d\n", referansMQ3);
    Serial.printf("MQ4: %d\n", referansMQ4);
    Serial.printf("MQ135: %d\n", referansMQ135);
    Serial.printf("Gaz direnci: %.2f kOhm\n", referansGasRes);
  }
  else {
    Serial.println("Referans ölçümü alınamadı! Sapma değerleri hatalı olabilir.");
  }

  // ----------------------------------------------------------
  // FİLTRE DİZİLERİNİ REFERANS DEĞERLERLE DOLDUR (FILL FILTER ARRAYS WITH REFERENCE VALUES)
  // ----------------------------------------------------------

  for (int k = 0; k < FILTRE_BOYUTU; k++) {
    mq3_liste[k]   = referansMQ3;
    mq4_liste[k]   = referansMQ4;
    mq135_liste[k] = referansMQ135;
  }

  filtre_indeksi = 0;
  oturumBaslangic = millis();

  // ----------------------------------------------------------
  // MQTT BAĞLANTISI (MQTT CONNECTION)
  // ----------------------------------------------------------
  mqttBaglan();

  Serial.println();
  Serial.println("---------------------------------");
  Serial.println("HAVANIN NABZI UYGULAMASI HAZIR");
  Serial.println("---------------------------------");
  Serial.println("Ölçümler 1 dakikada bir MQTT üzerinden gönderilecek.");
}



void loop() {

  unsigned long currentMillis = millis();

  // ----------------------------------------------------------
  // Wi-Fi VE MQTT BAĞLANTILARINI KONTROL ET (CHECK WI-FI AND MQTT CONNECTIONS)
  // ----------------------------------------------------------
  if (WiFi.status() != WL_CONNECTED) {
    wifiBaglan();
  }

  if (!mqttClient.connected()) {
    mqttBaglan();
  }

  mqttClient.loop();

  // ----------------------------------------------------------
  // BME680 ÖLÇÜMÜ (BME680 READING)
  // ----------------------------------------------------------
  if (!bme.performReading()) {
    Serial.println("BME680 ölçüm hatası!");
    delay(1000);
    return;
  }

  // ----------------------------------------------------------
  // HAM SENSÖR VERİLERİ (RAW SENSOR DATA)
  // ----------------------------------------------------------
  int rawMQ3   = analogRead(MQ3_PIN);
  int rawMQ4   = analogRead(MQ4_PIN);
  int rawMQ135 = analogRead(MQ135_PIN);

  float temperature = bme.temperature;               // °C
  float humidity    = bme.humidity;                  // %
  float gasRes      = bme.gas_resistance / 1000.0;   // kOhm

  // ----------------------------------------------------------
  // HAREKETLİ ORTALAMA (MOVING AVERAGE)
  // ----------------------------------------------------------
  mq3_liste[filtre_indeksi]   = rawMQ3;
  mq4_liste[filtre_indeksi]   = rawMQ4;
  mq135_liste[filtre_indeksi] = rawMQ135;

  long toplamMQ3   = 0;
  long toplamMQ4   = 0;
  long toplamMQ135 = 0;

  for (int i = 0; i < FILTRE_BOYUTU; i++) {
    toplamMQ3   += mq3_liste[i];
    toplamMQ4   += mq4_liste[i];
    toplamMQ135 += mq135_liste[i];
  }

  int fMQ3   = toplamMQ3 / FILTRE_BOYUTU;
  int fMQ4   = toplamMQ4 / FILTRE_BOYUTU;
  int fMQ135 = toplamMQ135 / FILTRE_BOYUTU;

  filtre_indeksi++;
  if (filtre_indeksi >= FILTRE_BOYUTU) {
    filtre_indeksi = 0;
  }

  // ----------------------------------------------------------
  // BAŞLANGIÇ (REFERANS) DEĞERİNE GÖRE SAPMA (DEVIATION FROM THE BASELINE VALUE)
  // ----------------------------------------------------------
  // Sonuç oran olarak tutulur (0.10 = %10 artış); panelde yüzdeye çevrilir.

  float mq3_delta   = (float)(fMQ3   - referansMQ3)   / (referansMQ3 + 1);
  float mq4_delta   = (float)(fMQ4   - referansMQ4)   / (referansMQ4 + 1);
  float mq135_delta = (float)(fMQ135 - referansMQ135) / (referansMQ135 + 1);
  float gas_delta   = (gasRes - referansGasRes) / (referansGasRes + 0.1);

  // ----------------------------------------------------------
  // FAN KONTROLÜ (havalandırma) (FAN CONTROL - ventilation)
  // ----------------------------------------------------------
  bool fanKontrol = (fMQ135 > FAN_MQ135_ESIK || temperature > FAN_SICAKLIK_ESIK);
  digitalWrite(FAN_PIN, fanKontrol ? HIGH : LOW);

  // ----------------------------------------------------------
  // MQTT VERİ GÖNDERİMİ (MQTT DATA PUBLISHING)
  // ----------------------------------------------------------
  if (currentMillis - lastSendTime >= INTERVAL) {

    lastSendTime = currentMillis;
    gonderim_sayaci++;

    unsigned long gecenSure = (currentMillis - oturumBaslangic) / 1000;

    StaticJsonDocument<640> json;

    // Kimlik ve zaman
    json["device_id"]       = DEVICE_ID;
    json["oturum_id"]       = oturum_id;
    json["saniye_t"]        = gecenSure;
    json["gonderim_sayaci"] = gonderim_sayaci;

    // Ham MQ değerleri
    json["mq3"]   = rawMQ3;
    json["mq4"]   = rawMQ4;
    json["mq135"] = rawMQ135;

    // Filtrelenmiş MQ değerleri
    json["mq3_filtered"]   = fMQ3;
    json["mq4_filtered"]   = fMQ4;
    json["mq135_filtered"] = fMQ135;

    // Başlangıca göre sapmalar
    json["mq3_delta"]   = mq3_delta;
    json["mq4_delta"]   = mq4_delta;
    json["mq135_delta"] = mq135_delta;
    json["gas_delta"]   = gas_delta;

    // BME680
    json["temperature"]    = temperature;
    json["humidity"]       = humidity;
    json["gas_resistance"] = gasRes;

    // Fan
    json["fan"] = fanKontrol;

    char payload[640];
    serializeJson(json, payload);

    bool basarili = mqttClient.publish(MQTT_TOPIC_DATA, payload);

    // --------------------------------------------------------
    // SERİ MONİTÖR
    // --------------------------------------------------------
    Serial.println();
    Serial.println("=================================");
    Serial.println("MQTT VERİ GÖNDERİMİ");
    Serial.println("=================================");

    Serial.printf("Gönderim No: %d\n", gonderim_sayaci);
    Serial.printf("Topic: %s\n", MQTT_TOPIC_DATA);
    Serial.printf("Gönderim durumu: %s\n", basarili ? "BAŞARILI" : "BAŞARISIZ");

    Serial.println();
    Serial.println("Gönderilen JSON:");
    Serial.println(payload);

    Serial.println();
    Serial.println("----------- SENSÖR PANELİ -----------");

    Serial.printf("MQ3 (ham / filtreli): %d / %d\n", rawMQ3, fMQ3);
    Serial.printf("MQ4 (ham / filtreli): %d / %d\n", rawMQ4, fMQ4);
    Serial.printf("MQ135 (ham / filtreli): %d / %d\n", rawMQ135, fMQ135);

    Serial.printf("Sapma MQ3 / MQ4 / MQ135: %.2f / %.2f / %.2f\n", mq3_delta, mq4_delta, mq135_delta);

    Serial.printf("Sıcaklık: %.2f °C\n", temperature);
    Serial.printf("Nem: %.2f %%\n", humidity);
    Serial.printf("Gaz direnci: %.2f kOhm\n", gasRes);

    Serial.printf("Fan: %s\n", fanKontrol ? "AÇIK" : "KAPALI");
    Serial.println("------------------------------------");
  }

  delay(10);   // Loop'un çok hızlı dönmesini engeller
}
