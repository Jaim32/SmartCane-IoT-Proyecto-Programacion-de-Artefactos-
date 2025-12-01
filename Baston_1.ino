

#include <WiFi.h>
#include "Adafruit_MQTT.h"
#include "Adafruit_MQTT_Client.h"
#include <TinyGPSPlus.h>

/************** CONFIGURACIÓN Wi-Fi **************/
#define WLAN_SSID     "wifi"
#define WLAN_PASS     "contra"

/************** CONFIGURACIÓN Adafruit IO **************/
#define AIO_SERVER      "io.adafruit.com"
#define AIO_SERVERPORT  1883
#define AIO_USERNAME    "user"
#define AIO_KEY         "key"

/************** CLIENTE MQTT **************/
WiFiClient client;
Adafruit_MQTT_Client mqtt(&client, AIO_SERVER, AIO_SERVERPORT, AIO_USERNAME, AIO_KEY);

/************** FEEDS Adafruit IO **************/
// Ubicación (Map)
Adafruit_MQTT_Publish gpsLocation = Adafruit_MQTT_Publish(
  &mqtt, AIO_USERNAME "/feeds/map" //adapatar segun feeds a utilizar
);

// Luminosidad (LDR)
Adafruit_MQTT_Publish ldrFeed = Adafruit_MQTT_Publish(
  &mqtt, AIO_USERNAME "/feeds/ldrb" //adaptar segun feeds a utilizat
);

/************** Pines sensores y GPS **************/
#define TRIG1 5
#define ECHO1 18
#define TRIG2 4
#define ECHO2 19
#define VIBRADOR 25
#define LDR_PIN 34   // Entrada analógica LDR

HardwareSerial GPS_Serial(2);
TinyGPSPlus gps;

/************** Variables **********************/
long duracion1, duracion2;
float distancia1, distancia2;

int valorLuz = 0;
String ambiente = "";

// Intervalos
unsigned long tiempoActual = 0;
unsigned long ultimoTiempoLectura = 0;
const unsigned long intervaloLectura = 100;

unsigned long ultimoPrintUltrasonicos = 0;
const unsigned long intervaloPrintUltrasonicos = 3000; // distancia para los ultrasonicos 

unsigned long ultimoCambioVibrador = 0;
const unsigned long intervaloIntermitente = 120;

unsigned long ultimoLDR = 0;
const unsigned long intervaloLDR = 10000; // LDR cada 10 segundo

// ⏱ Intervalo dinámico para GPS
unsigned long ultimoGPS = 0;
unsigned long intervaloGPS = 20000; // Valor por defecto (20s para el envio en luz)

bool vibradorEstado = false;

/************** Reconexión Wi-Fi y MQTT **********************/
unsigned long ultimoIntentoWiFi = 0;
unsigned long ultimoIntentoMQTT = 0;

const unsigned long intervaloWiFi = 10000;
const unsigned long intervaloMQTT = 10000;

/************** SETUP **************/
void setup() {
  Serial.begin(115200);
  WiFi.mode(WIFI_STA);

  GPS_Serial.begin(9600, SERIAL_8N1, 16, 17); // GPS: RX=16, TX=17

  Serial.println("Iniciando sistema...");

  pinMode(TRIG1, OUTPUT);
  pinMode(ECHO1, INPUT);
  pinMode(TRIG2, OUTPUT);
  pinMode(ECHO2, INPUT);
  pinMode(VIBRADOR, OUTPUT);
  pinMode(LDR_PIN, INPUT);

  digitalWrite(VIBRADOR, LOW);

  Serial.println("Sistema iniciado: todo listo.");
}

/************** RECONEXIÓN NO BLOQUEANTE WiFi **************/
void checkWiFi() {
  if (WiFi.status() == WL_CONNECTED) return;
  
  if (millis() - ultimoIntentoWiFi >= intervaloWiFi) {
    ultimoIntentoWiFi = millis();
    Serial.println("🔄 Intentando reconectar WiFi...");
    WiFi.begin(WLAN_SSID, WLAN_PASS);
  }
}

/************** RECONEXIÓN NO BLOQUEANTE MQTT **************/
void checkMQTT() {
  if (WiFi.status() != WL_CONNECTED) return;
  if (mqtt.connected()) return;

  if (millis() - ultimoIntentoMQTT >= intervaloMQTT) {
    ultimoIntentoMQTT = millis();
    Serial.print("🔄 Intentando reconectar MQTT... ");

    int8_t ret = mqtt.connect();

    if (ret == 0) {
      Serial.println("✅ Conectado a Adafruit IO");
    } else {
      Serial.print("❌ Error: ");
      Serial.println(mqtt.connectErrorString(ret));
      mqtt.disconnect();
    }
  }
}

/************** LOOP PRINCIPAL **************/
void loop() {

  tiempoActual = millis();

  // Mantener conexiones
  checkWiFi();
  checkMQTT();

  mqtt.processPackets(5);
  if (!mqtt.ping()) mqtt.disconnect();

  /************** ULTRASÓNICOS **************/
  if (tiempoActual - ultimoTiempoLectura >= intervaloLectura) {
    ultimoTiempoLectura = tiempoActual;

    // Sensor 1 (frontal)
    digitalWrite(TRIG1, LOW);
    delayMicroseconds(2);
    digitalWrite(TRIG1, HIGH);
    delayMicroseconds(10);
    digitalWrite(TRIG1, LOW);

    duracion1 = pulseIn(ECHO1, HIGH, 10000);
    distancia1 = duracion1 * 0.034 / 2;

    // Sensor 2 (profundidad hacia el suelo)
    digitalWrite(TRIG2, LOW);
    delayMicroseconds(2);
    digitalWrite(TRIG2, HIGH);
    delayMicroseconds(10);
    digitalWrite(TRIG2, LOW);

    duracion2 = pulseIn(ECHO2, HIGH, 10000);
    distancia2 = duracion2 * 0.034 / 2;
  }


  // Imprimir distancias cada 3 segundos
if (tiempoActual - ultimoPrintUltrasonicos >= intervaloPrintUltrasonicos) {
    ultimoPrintUltrasonicos = tiempoActual;

    Serial.print("Distancia frontal (sensor 1): ");
    Serial.print(distancia1);
    Serial.println(" cm");

    Serial.print("Profundidad (sensor 2): ");
    Serial.print(distancia2);
    Serial.println(" cm");

    Serial.println("-------------------------------");
}


  /************** VIBRADOR (frontal continuo, profundidad intermitente) **************/
  // Sensor 1 → obstáculos cerca (< 15 cm), vibración continua
  if (distancia1 > 0 && distancia1 < 15) {

    digitalWrite(VIBRADOR, HIGH);
  }
  // Sensor 2 → profundidad: si distancia hacia abajo > 20 cm, vibración intermitente
  else if (distancia2 > 20) {

    if (tiempoActual - ultimoCambioVibrador >= intervaloIntermitente) {
      ultimoCambioVibrador = tiempoActual;
      vibradorEstado = !vibradorEstado;
      digitalWrite(VIBRADOR, vibradorEstado);
    }
  }
  // Si no hay ni obstáculo frontal ni hoyo profundo, sin vibración
  else {
    digitalWrite(VIBRADOR, LOW);
    vibradorEstado = false;
  }

  /************** LDR (cada 1 segundo) **************/
  if (tiempoActual - ultimoLDR >= intervaloLDR) {
    ultimoLDR = tiempoActual;

    valorLuz = analogRead(LDR_PIN);

    if (valorLuz < 1500) {
      ambiente = "🌑 Oscuro";
      intervaloGPS = 10000;   // GPS cada 10 segundos
    }
    else if (valorLuz < 3000) {
      ambiente = " Luz media";
      intervaloGPS = 20000;   // GPS cada 20 segundos
    }
    else {
      ambiente = "☀️ Luminoso";
      intervaloGPS = 20000;
    }

    Serial.print("Luz: ");
    Serial.print(valorLuz);
    Serial.print(" → ");
    Serial.print(ambiente);
    Serial.print(" | Intervalo GPS = ");
    Serial.print(intervaloGPS / 1000);
    Serial.println("s");

    if (WiFi.status() == WL_CONNECTED && mqtt.connected()) {
      if (ldrFeed.publish((float)valorLuz))
        Serial.println("✅ LDR enviado");
      else
        Serial.println("❌ Error enviando LDR");
    }
  }

  /************** GPS: decodificación continua **************/
  while (GPS_Serial.available()) gps.encode(GPS_Serial.read());

  /************** ENVÍO GPS según intervalo dinámico **************/
  if (tiempoActual - ultimoGPS >= intervaloGPS) {
    ultimoGPS = tiempoActual;

    if (gps.location.isValid() &&
        WiFi.status() == WL_CONNECTED &&
        mqtt.connected()) {

      float lat = gps.location.lat();
      float lon = gps.location.lng();
      float alt = gps.altitude.meters();

      Serial.println("\n--- Enviando ubicación ---");
      Serial.printf("Lat: %.6f | Lon: %.6f | Alt: %.2f\n", lat, lon, alt);

      char payload[100];
      snprintf(payload, sizeof(payload),
               "{\"lat\":%.6f,\"lon\":%.6f,\"ele\":%.2f}",
               lat, lon, alt);

      if (gpsLocation.publish(payload))
        Serial.println("✅ Ubicación enviada");
      else
        Serial.println("❌ Error enviando ubicación");
    }
    else {
      Serial.println("⚠️ No se pudo enviar GPS (sin señal o sin conexión).");
    }
  }
}
