#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>

// ===================== CONFIGURAÇÕES =====================
const char* API_URL   = "https://aquacore-ingest.ederluiz34.workers.dev";
const char* DEVICE_ID = "esp32-tanque-01";

const char* WIFI_SSID = "Wokwi-GUEST";
const char* WIFI_PASS = "";

// Pinos
const int TRIG       = 5;
const int ECHO       = 18;
const int LED_ALERTA = 15;
const int BTN_PAUSA  = 4;

// Tanque
const float ALTURA_CM    = 400.0;
const float NIVEL_ALERTA = 20.0;

// Intervalo entre envios
const unsigned long INTERVALO_MS = 10000;

// ===================== VARIÁVEIS =====================
bool pausado = false;
unsigned long ultimoEnvio = 0;
bool estadoAnteriorBotao = HIGH;

// ===================== SENSOR =====================
float medirDistancia() {
  digitalWrite(TRIG, LOW);
  delayMicroseconds(2);
  digitalWrite(TRIG, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG, LOW);

  long us = pulseIn(ECHO, HIGH, 30000);
  if (us == 0) return -1;

  return us * 0.0343 / 2.0;
}

float lerDistanciaMedia() {
  float soma = 0;
  int quantidade = 0;

  for (int i = 0; i < 5; i++) {
    float d = medirDistancia();
    if (d >= 2 && d <= 450) {
      soma += d;
      quantidade++;
    }
    delay(60);
  }

  if (quantidade == 0) return -1;
  return soma / quantidade;
}

// ===================== ENVIO =====================
int enviarUmaVez(float distancia, float nivel) {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("ERRO: WiFi desconectado");
    WiFi.reconnect();
    return -2;
  }

  WiFiClientSecure client;
  client.setInsecure();
  client.setTimeout(20);
  client.setHandshakeTimeout(30);

  HTTPClient http;
  http.setReuse(false);
  http.setConnectTimeout(20000);
  http.setTimeout(20000);

  if (!http.begin(client, API_URL)) {
    Serial.println("ERRO: Falha ao iniciar HTTPS");
    return -3;
  }

  http.addHeader("Content-Type", "application/json");
  http.addHeader("Connection", "close");

  String body = String("{\"device_id\":\"") + DEVICE_ID +
                "\",\"quantity\":\"nivel_reservatorio\"" +
                ",\"value\":" + String(nivel, 1) +
                ",\"unit\":\"%\"" +
                ",\"distance_cm\":" + String(distancia, 1) +
                ",\"source\":\"sensor\"}";

  Serial.println("JSON enviado:");
  Serial.println(body);

  int codigo = http.POST(body);

  Serial.printf("HTTP STATUS: %d\n", codigo);
  Serial.println("RESPOSTA DO SERVIDOR:");

  if (codigo > 0) {
    Serial.println(http.getString());
  } else {
    Serial.println(http.errorToString(codigo));
  }

  http.end();
  client.stop();
  return codigo;
}

void enviar(float distancia, float nivel) {
  for (int tentativa = 1; tentativa <= 2; tentativa++) {
    Serial.printf("Tentativa %d de 2...\n", tentativa);

    int codigo = enviarUmaVez(distancia, nivel);

    if (codigo >= 200 && codigo < 300) {
      Serial.println("DADOS ENVIADOS COM SUCESSO!");
      return;
    }

    Serial.println("Falha no envio.");
    if (tentativa < 2) delay(3000);
  }

  Serial.println("ERRO: Nao foi possivel enviar os dados.");
}

// ===================== SETUP =====================
void setup() {
  Serial.begin(115200);

  pinMode(TRIG, OUTPUT);
  pinMode(ECHO, INPUT);
  pinMode(LED_ALERTA, OUTPUT);
  pinMode(BTN_PAUSA, INPUT_PULLUP);

  digitalWrite(TRIG, LOW);
  digitalWrite(LED_ALERTA, LOW);

  Serial.println();
  Serial.println("=================================");
  Serial.println("       AQUACORE MISSION CONTROL");
  Serial.println("=================================");
  Serial.println("Iniciando WiFi...");

  WiFi.begin(WIFI_SSID, WIFI_PASS, 6);

  while (WiFi.status() != WL_CONNECTED) {
    delay(250);
    Serial.print(".");
  }

  Serial.println("\nWiFi conectado!");
  Serial.print("IP do ESP32: ");
  Serial.println(WiFi.localIP());
  Serial.println("Sistema iniciado!");

  ultimoEnvio = millis() - INTERVALO_MS;
}

// ===================== LOOP =====================
void loop() {
  bool estadoBotao = digitalRead(BTN_PAUSA);

  if (estadoAnteriorBotao == HIGH && estadoBotao == LOW) {
    pausado = !pausado;
    Serial.println(pausado ? "ENVIO PAUSADO" : "ENVIO RETOMADO");

    if (!pausado) ultimoEnvio = millis() - INTERVALO_MS;
    delay(50);
  }
  estadoAnteriorBotao = estadoBotao;

  if (millis() - ultimoEnvio >= INTERVALO_MS) {
    ultimoEnvio = millis();

    if (pausado) {
      Serial.println("Sistema pausado.");
      return;
    }

    float distancia = lerDistanciaMedia();

    if (distancia < 0) {
      Serial.println("ERRO: Leitura invalida do sensor.");
      return;
    }

    float nivel = ((ALTURA_CM - distancia) / ALTURA_CM) * 100.0;
    nivel = constrain(nivel, 0.0, 100.0);

    digitalWrite(LED_ALERTA, nivel < NIVEL_ALERTA ? HIGH : LOW);

    Serial.println();
    Serial.println("========== LEITURA ==========");
    Serial.printf("Distancia: %.1f cm\n", distancia);
    Serial.printf("Nivel: %.1f %%\n", nivel);
    Serial.printf("Alerta: %s\n", nivel < NIVEL_ALERTA ? "NIVEL BAIXO" : "NORMAL");
    Serial.println("=============================");

    enviar(distancia, nivel);
  }
}
