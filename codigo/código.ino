#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <UniversalTelegramBot.h>
#include <ArduinoJson.h>
#include <ESP32Servo.h>

#define WIFI_SSID           "TU_WIFI_AQUI"
#define WIFI_PASS           "TU_CONTRASEÑA_AQUI"
#define BOT_TOKEN           "TU_TOKEN_AQUI"
#define CHAT_ID_AUTORIZADO  "TU_CHAT_ID_AQUI"

// Servo en GPIO 18 (señal), alimentado con fuente externa de 5V
const int PIN_SERVO = 18;
const int PIN_LED   = 4; // LED de estado

// Calibración del mecanismo
const int ANGULO_CERRADO = 0;
const int ANGULO_ABIERTO = 90;
const unsigned long TIEMPO_ABIERTO_MS = 600;
const unsigned long TIEMPO_CIERRE_MS  = 400;
const int MAX_PORCIONES = 5;

const unsigned long INTERVALO_BOT_MS = 1000;
const unsigned long COOLDOWN_MS      = 5000;
const unsigned long TIMEOUT_WIFI_MS  = 15000;

WiFiClientSecure clienteSeguro;
UniversalTelegramBot bot(BOT_TOKEN, clienteSeguro);
Servo servo;

unsigned long ultimaConsultaBot = 0;
unsigned long ultimoDispensado  = 0;
unsigned long porcionesTotales  = 0;

// Reintenta la conexión Wi-Fi; parpadea el LED mientras busca red.
bool conectarWiFi() {
  if (WiFi.status() == WL_CONNECTED) return true;

  Serial.print("Conectando a Wi-Fi");
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);

  unsigned long inicio = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - inicio < TIMEOUT_WIFI_MS) {
    digitalWrite(PIN_LED, !digitalRead(PIN_LED));
    delay(300);
    Serial.print(".");
  }

  bool ok = (WiFi.status() == WL_CONNECTED);
  digitalWrite(PIN_LED, ok ? HIGH : LOW);
  Serial.println(ok ? "\nWi-Fi conectado" : "\nNo se pudo conectar");
  return ok;
}

// Abre y cierra el servo 'n' veces para soltar las porciones.
void dispensar(int n) {
  for (int i = 0; i < n; i++) {
    servo.write(ANGULO_ABIERTO);
    delay(TIEMPO_ABIERTO_MS);
    servo.write(ANGULO_CERRADO);
    delay(TIEMPO_CIERRE_MS);
    porcionesTotales++;
  }
}

// Valida el número de porciones y el tiempo de espera antes de mover el servo.
void atenderDispensado(const String &chat_id, int n) {
  if (n < 1 || n > MAX_PORCIONES) {
    bot.sendMessage(chat_id, "Usa un número de porciones entre 1 y " + String(MAX_PORCIONES) + ".", "");
    return;
  }
  if (ultimoDispensado != 0 && millis() - ultimoDispensado < COOLDOWN_MS) {
    bot.sendMessage(chat_id, "Espera unos segundos antes de dispensar otra vez.", "");
    return;
  }
  bot.sendMessage(chat_id, "Dispensando " + String(n) + " porción(es)...", "");
  dispensar(n);
  ultimoDispensado = millis();
  bot.sendMessage(chat_id, "Listo. Total dispensado: " + String(porcionesTotales) + " porciones.", "");
}

// Lee los mensajes nuevos y ejecuta el comando correspondiente.
void procesarMensajes(int numNuevos) {
  for (int i = 0; i < numNuevos; i++) {
    String chat_id = String(bot.messages[i].chat_id);
    String texto   = bot.messages[i].text;
    texto.trim();

    // Filtro de seguridad: solo atiende al chat autorizado.
    if (chat_id != String(CHAT_ID_AUTORIZADO)) {
      Serial.println("Chat no autorizado: " + chat_id);
      bot.sendMessage(chat_id, "No autorizado.", "");
      continue;
    }

    if (texto == "/start") {
      bot.sendMessage(chat_id,
        "Dispensador listo.\n/alimentar - 1 porción\n/porcion N - N porciones\n/estado - estado del equipo", "");
    } else if (texto == "/alimentar") {
      atenderDispensado(chat_id, 1);
    } else if (texto.startsWith("/porcion")) {
      int n = texto.substring(8).toInt();
      atenderDispensado(chat_id, n);
    } else if (texto == "/estado") {
      String msg = "Wi-Fi: " + WiFi.SSID() + " (" + String(WiFi.RSSI()) + " dBm)\n";
      msg += "Encendido hace: " + String(millis() / 60000) + " min\n";
      msg += "Porciones dispensadas: " + String(porcionesTotales);
      bot.sendMessage(chat_id, msg, "");
    } else {
      bot.sendMessage(chat_id, "Comando no reconocido. Usa /start para ver la lista.", "");
    }
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_LED, OUTPUT);

  servo.setPeriodHertz(50);
  servo.attach(PIN_SERVO, 500, 2400);
  servo.write(ANGULO_CERRADO);

  clienteSeguro.setCACert(TELEGRAM_CERTIFICATE_ROOT);
  conectarWiFi();
}

void loop() {
  if (WiFi.status() != WL_CONNECTED) {
    if (!conectarWiFi()) return;
  }

  if (millis() - ultimaConsultaBot >= INTERVALO_BOT_MS) {
    ultimaConsultaBot = millis();

    int numNuevos = bot.getUpdates(bot.last_message_received + 1);
    while (numNuevos) {
      procesarMensajes(numNuevos);
      numNuevos = bot.getUpdates(bot.last_message_received + 1);
    }
  }
}
