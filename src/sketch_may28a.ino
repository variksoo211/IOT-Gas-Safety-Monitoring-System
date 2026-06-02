#include <WiFi.h>
#include <HTTPClient.h>
#include <PubSubClient.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <DHT.h>

// ---------- Pins ----------
#define DHTPIN 27
#define DHTTYPE DHT22

#define MQ2_PIN 34
#define RELAY_PIN 12     // Active LOW
#define BUZZER_PIN 17
#define LED_PIN 16

#define OLED_SDA 21
#define OLED_SCL 22

// ---------- Threshold ----------
#define GAS_THRESHOLD 1500

// ---------- OLED ----------
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_RESET -1

DHT dht(DHTPIN, DHTTYPE);
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

// ---------- WiFi ----------
const char* ssid = "HONOR X6a";
const char* password = "123412340";

// ---------- MQTT ----------
const char* mqtt_server = "broker.hivemq.com";
WiFiClient espClient;
PubSubClient mqttClient(espClient);

// ---------- ThingSpeak ----------
String thingSpeakKey = "5254RKHHQOJOFMX0";

// ---------- InfluxDB ----------
String influxUrl = "http://informatica-iot.freeddns.org:8086/api/v2/write?org=studenteUniurb&bucket=corsoIoT&precision=s";
String influxToken = "YibU849rnAlse6HjpcnRtmvS-sguB5E23IeNXQg47tsYteVJndEYRknou-C57NLDGGXl-K-GrxytlHxGAI2OPQ==";

// ---------- Variables ----------
float temperature = 0;
float humidity = 0;
int gasValue = 0;
int alarmStatus = 0;
int fanStatus = 0;
int smsStatus = 0;

bool smsSent = false;

unsigned long lastCloudSend = 0;
const unsigned long cloudInterval = 20000;

// ---------- WiFi ----------
void connectWiFi() {
  WiFi.begin(ssid, password);
  Serial.print("Connecting WiFi");

  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }

  Serial.println("\nWiFi Connected");
  Serial.print("IP: ");
  Serial.println(WiFi.localIP());
}

// ---------- MQTT ----------
void reconnectMQTT() {
  while (!mqttClient.connected()) {
    Serial.print("Connecting MQTT...");

    String clientId = "ESP32-Youssef-";
    clientId += String(random(0xffff), HEX);

    if (mqttClient.connect(clientId.c_str())) {
      Serial.println("Connected");
    } else {
      Serial.print("Failed rc=");
      Serial.println(mqttClient.state());
      delay(2000);
    }
  }
}

// ---------- OLED ----------
void updateOLED() {
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);

  display.setCursor(0, 0);
  display.println("IoT Gas Safety");

  display.setCursor(0, 14);
  display.print("Temp: ");
  display.print(temperature);
  display.println(" C");

  display.setCursor(0, 26);
  display.print("Hum : ");
  display.print(humidity);
  display.println(" %");

  display.setCursor(0, 38);
  display.print("Gas : ");
  display.println(gasValue);

  display.setCursor(0, 52);
  display.print("Status: ");
  display.println(alarmStatus ? "DANGER" : "SAFE");

  display.display();
}

// ---------- Cloud ----------
void sendToThingSpeak() {
  HTTPClient http;

  String url = "https://api.thingspeak.com/update?api_key=" + thingSpeakKey +
               "&field1=" + String(temperature) +
               "&field2=" + String(humidity) +
               "&field3=" + String(gasValue) +
               "&field4=" + String(alarmStatus) +
               "&field5=" + String(fanStatus) +
               "&field6=" + String(smsStatus);

  http.begin(url);
  int code = http.GET();

  Serial.print("ThingSpeak HTTP code: ");
  Serial.println(code);

  http.end();
}

void sendToInfluxDB() {
  HTTPClient http;

  String lineProtocol = "esercitazione,location=urbino,room=real_hardware "
                        "temperature=" + String(temperature) +
                        ",humidity=" + String(humidity) +
                        ",gas=" + String(gasValue) +
                        ",alarm=" + String(alarmStatus) +
                        ",fan=" + String(fanStatus) +
                        ",sms=" + String(smsStatus);

  http.begin(influxUrl);
  http.addHeader("Authorization", "Token " + influxToken);
  http.addHeader("Content-Type", "text/plain");

  int code = http.POST(lineProtocol);

  Serial.print("InfluxDB HTTP code: ");
  Serial.println(code);

  http.end();
}

void publishMQTT() {
  if (!mqttClient.connected()) {
    reconnectMQTT();
  }

  mqttClient.loop();

  mqttClient.publish("ysf_aidi/iot/temperature", String(temperature).c_str(), true);
  mqttClient.publish("ysf_aidi/iot/humidity", String(humidity).c_str(), true);
  mqttClient.publish("ysf_aidi/iot/gas", String(gasValue).c_str(), true);
  mqttClient.publish("ysf_aidi/iot/alarm", String(alarmStatus).c_str(), true);
  mqttClient.publish("ysf_aidi/iot/fan", String(fanStatus).c_str(), true);
  mqttClient.publish("ysf_aidi/iot/sms", String(smsStatus).c_str(), true);

  Serial.println("MQTT Data Published");
}

// ---------- Setup ----------
void setup() {
  Serial.begin(115200);

  pinMode(RELAY_PIN, OUTPUT);
  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(LED_PIN, OUTPUT);

  // Relay active LOW
  digitalWrite(RELAY_PIN, HIGH);  
  digitalWrite(BUZZER_PIN, LOW);
  digitalWrite(LED_PIN, LOW);

  Wire.begin(OLED_SDA, OLED_SCL);
  dht.begin();

  if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println("OLED not found");
    while (true);
  }

  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.println("System Starting...");
  display.display();

  connectWiFi();

  mqttClient.setServer(mqtt_server, 1883);
}

// ---------- Loop ----------
void loop() {
  temperature = dht.readTemperature();
  humidity = dht.readHumidity();
  gasValue = analogRead(MQ2_PIN);

  bool danger = gasValue > GAS_THRESHOLD;

  if (danger) {
    alarmStatus = 1;
    fanStatus = 1;

    digitalWrite(RELAY_PIN, LOW);   // Fan ON
    digitalWrite(BUZZER_PIN, HIGH);
    digitalWrite(LED_PIN, HIGH);

    if (!smsSent) {
      smsStatus = 1;
      smsSent = true;
      Serial.println("SMS ALERT SIMULATED");
    }

  } else {
    alarmStatus = 0;
    fanStatus = 0;
    smsStatus = 0;
    smsSent = false;

    digitalWrite(RELAY_PIN, HIGH);  // Fan OFF
    digitalWrite(BUZZER_PIN, LOW);
    digitalWrite(LED_PIN, LOW);
  }

  updateOLED();

  Serial.print("Temp: ");
  Serial.print(temperature);
  Serial.print(" | Hum: ");
  Serial.print(humidity);
  Serial.print(" | Gas: ");
  Serial.print(gasValue);
  Serial.print(" | Status: ");
  Serial.println(alarmStatus ? "DANGER" : "SAFE");

  if (millis() - lastCloudSend >= cloudInterval) {
    lastCloudSend = millis();

    publishMQTT();
    sendToThingSpeak();
    sendToInfluxDB();

    Serial.println("----------------------");
  }

  delay(1000);
}