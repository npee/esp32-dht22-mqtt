#include <WiFi.h>
#include <PubSubClient.h>
#include <time.h>
#include "DHT.h"
#include "secrets.h"

#define DHTPIN 4
#define DHTTYPE DHT22
DHT dht(DHTPIN, DHTTYPE);

// Wi-Fi
const char* ssid = "WIFI_SSID";
const char* pass = "WIFI_PASS";

// MQTT (NAS)
const char* mqtt_host = "192.168.1.3";
const int mqtt_port = 1883;

// Device / Topic
String deviceId = "livingroom-esp32-1";
String topic = "telemetry/home/" + deviceId;

WiFiClient wifiClient;
PubSubClient mqtt(wifiClient);

// ===== Wi-Fi =====
void connectWifi() {
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, pass);
  Serial.print("Connecting WiFi");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println();
  Serial.print("WiFi connected. IP=");
  Serial.println(WiFi.localIP());
}

// ===== Time (NTP) =====
// KST(UTC+9)
void syncTime() {
  configTime(9 * 3600, 0, "pool.ntp.org", "time.nist.gov");
  Serial.print("Syncing time");
  time_t now = time(nullptr);

  // 시간이 잡힐 때까지 대기(대충 epoch가 정상 범위로 들어오면 OK)
  while (now < 1700000000) {
    delay(500);
    Serial.print(".");
    now = time(nullptr);
  }
  Serial.println();
  Serial.println("Time synced.");
}

String nowIso8601Kst() {
  time_t now = time(nullptr);
  struct tm t;
  localtime_r(&now, &t);

  char buf[32];
  // +09:00 고정 표기
  snprintf(buf, sizeof(buf), "%04d-%02d-%02dT%02d:%02d:%02d+09:00",
           t.tm_year + 1900, t.tm_mon + 1, t.tm_mday,
           t.tm_hour, t.tm_min, t.tm_sec);
  return String(buf);
}

// ===== MQTT =====
void connectMqtt() {
  mqtt.setServer(mqtt_host, mqtt_port);

  while (!mqtt.connected()) {
    String clientId = "esp32_001";

    Serial.print("Connecting MQTT as ");
    Serial.print(clientId);
    Serial.print(" ... ");

    if (mqtt.connect(clientId.c_str())) {
      Serial.println("connected");
    } else {
      Serial.print("failed, rc=");
      Serial.print(mqtt.state());
      Serial.println(" retrying in 1s");
      delay(1000);
    }
  }
}

void setup() {
  Serial.begin(115200);
  delay(2000);

  dht.begin();

  connectWifi();
  syncTime();
  connectMqtt();
}

void loop() {
  if (WiFi.status() != WL_CONNECTED) {
    connectWifi();
    syncTime();
  }

  if (!mqtt.connected()) {
    connectMqtt();
  }
  mqtt.loop();

  // DHT22는 최소 2초 간격 권장
  float humidity = dht.readHumidity();
  float tempC = dht.readTemperature();

  if (isnan(humidity) || isnan(tempC)) {
    Serial.println("Failed to read from DHT22 (NaN).");
    delay(2000);
    return;
  }

  String ts = nowIso8601Kst();

  // Spring Boot DTO와 정확히 매칭
  // TelemetryDto(deviceId, ts, tempC, humidity)
  char payload[256];
  snprintf(payload, sizeof(payload),
           "{\"deviceId\":\"%s\",\"ts\":\"%s\",\"tempC\":%.2f,\"humidity\":%.2f}",
           deviceId.c_str(), ts.c_str(), tempC, humidity);

  bool ok = mqtt.publish(topic.c_str(), payload); // QoS0 (PubSubClient 기본)
  Serial.print("Publish ");
  Serial.print(ok ? "OK" : "FAIL");
  Serial.print(" topic=");
  Serial.print(topic);
  Serial.print(" payload=");
  Serial.println(payload);

  delay(5000);
}