#include <WiFi.h>
#include <PubSubClient.h>
#include <ModbusMaster.h>

// ==================== WIFI CONFIG ====================
const char* ssid = "yourwifiname";
const char* password = "yourwifipassword";

// ==================== MQTT CONFIG ====================
const char* mqtt_server = "test.mosquitto.org";
const int mqtt_port = 1883;
const char* mqtt_client_id = "ESP32_Modbus_Client";
const char* mqtt_sub_topic = "esp32/relay1/cmd";     // to receive relay control
const char* mqtt_pub_topic = "esp32/relay1/status";  // to publish JSON status

WiFiClient espClient;
PubSubClient client(espClient);

// ==================== MODBUS CONFIG ====================
#define MODBUS_EN_PIN  4
#define MODBUS_RO_PIN 18
#define MODBUS_DI_PIN 19
#define MODBUS_SERIAL_BAUD 9600
#define MODBUS_PARITY SERIAL_8N1
#define MODBUS_SLAVE_ID 1
#define MODBUS_ADDRESS 0x0001
#define MODBUS_QUANTITY 2


ModbusMaster modbus;

// ==================== RELAY CONFIG ====================
#define RELAY1_PIN 5
#define RELAY_ACTIVE_HIGH false  // false = off, true = on

bool relayState = false;

// ==================== MODBUS FUNCTIONS ====================
void modbusPreTransmission() {
  digitalWrite(MODBUS_EN_PIN, HIGH);
  delay(10);
}
void modbusPostTransmission() {
  digitalWrite(MODBUS_EN_PIN, LOW);
  delay(10);
}

// ==================== WIFI & MQTT FUNCTIONS ====================
void reconnectMQTT() {
  while (!client.connected()) {
    Serial.print("Connecting to MQTT...");
    if (client.connect(mqtt_client_id)) {
      Serial.println("connected!");
      client.subscribe(mqtt_sub_topic);
    } else {
      Serial.print("failed, rc=");
      Serial.print(client.state());
      Serial.println(" retrying in 3s");
      delay(3000);
    }
  }
}

// ==================== MQTT CALLBACK ====================
void callback(char* topic, byte* payload, unsigned int length) {
  String msg = "";
  for (int i = 0; i < length; i++) msg += (char)payload[i];
  msg.trim();

  Serial.print("Received MQTT msg [");
  Serial.print(topic);
  Serial.print("]: ");
  Serial.println(msg);

 if (msg == "1") {
  relayState = true;
} else if (msg == "0") {
  relayState = false;
}

// Write relay output according to relay type (active high or low)
digitalWrite(RELAY1_PIN, relayState ? (RELAY_ACTIVE_HIGH ? HIGH : LOW)
                                    : (RELAY_ACTIVE_HIGH ? LOW : HIGH));

  // Publish updated JSON status after receiving new command
  float temperature = 0, humidity = 0;
  poolingAndPublish(temperature, humidity);
}

// ==================== PUBLISH JSON FUNCTION ====================
void publishJSON(float temperature, float humidity) {
  String relayStatus = relayState ? "on" : "off";
  String payload = "{";
  payload += "\"temperature\":" + String(temperature, 1) + ",";
  payload += "\"humidity\":" + String(humidity, 1) + ",";
  payload += "\"relay\":\"" + relayStatus + "\"";
  payload += "}";

  client.publish(mqtt_pub_topic, payload.c_str());
  Serial.println("Published JSON: " + payload);
}

// ==================== MODBUS READING FUNCTION ====================
bool poolingAndPublish(float &temperature, float &humidity) {
  int result = modbus.readInputRegisters(MODBUS_ADDRESS, MODBUS_QUANTITY);

  if (result == modbus.ku8MBSuccess) {
    int hasil0 = modbus.getResponseBuffer(0x00);
    int hasil1 = modbus.getResponseBuffer(0x01);

    temperature = hasil0 / 10.0;
    humidity = hasil1 / 10.0;
    if (humidity > 100.0) humidity -= 100.0;

    Serial.printf("Temp: %.1f C, Hum: %.1f %%RH\n", temperature, humidity);
    publishJSON(temperature, humidity);
    return true;
  } else {
    Serial.println("Failed to read Modbus data");
    return false;
  }
}

// ==================== SETUP ====================
void setup() {
  Serial.begin(115200);

  pinMode(MODBUS_EN_PIN, OUTPUT);
  digitalWrite(MODBUS_EN_PIN, LOW);
  pinMode(RELAY1_PIN, OUTPUT);
  // Ensure relay starts OFF at boot
  digitalWrite(RELAY1_PIN, RELAY_ACTIVE_HIGH ? LOW : HIGH);


  WiFi.begin(ssid, password);
  Serial.print("Connecting to WiFi...");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("Connected!");

  client.setServer(mqtt_server, mqtt_port);
  client.setCallback(callback);

  Serial2.begin(MODBUS_SERIAL_BAUD, MODBUS_PARITY, MODBUS_RO_PIN, MODBUS_DI_PIN);
  modbus.begin(MODBUS_SLAVE_ID, Serial2);
  modbus.preTransmission(modbusPreTransmission);
  modbus.postTransmission(modbusPostTransmission);
}

// ==================== LOOP ====================
void loop() {
  if (!client.connected()) reconnectMQTT();
  client.loop();

  static unsigned long lastRead = 0;
  if (millis() - lastRead >= 5000) { // read every 5 seconds
    float temperature = 0, humidity = 0;
    poolingAndPublish(temperature, humidity);
    lastRead = millis();
  }
}
