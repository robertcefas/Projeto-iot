/*
  ===========================================================================
   LUMEN HOME — Hub IoT da Casa Inteligente (ESP32)
   Firmware 1.0.0 · Simulação no Wokwi (https://wokwi.com)
  ---------------------------------------------------------------------------
   O hub lê os sensores, aciona os atuadores e conversa com o painel do
   cliente por mensagens JSON (uma por linha), a 115200 baud:

     Painel -> Hub (comando):
       {"dispositivo":"luzes","comodo":"sala","acao":"intensidade","valor":70}
     Hub -> Painel (telemetria a cada 3 s / eventos):
       {"tipo":"telemetria","temp":24.1,"umid":55,"lux":640,...}
       {"tipo":"evento","mensagem":"Presenca na garagem ..."}

   Hoje o canal é a Serial (Serial Monitor do Wokwi ou USB + Web Serial no
   painel). Para MQTT basta trocar publicar()/lerComandos() por um cliente
   PubSubClient (veja o README, secao "Como integrar de verdade").

   Sensores reais no circuito : DHT22 (temp/umidade), LDR (luz externa),
                                PIR (presença na garagem)
   Sensores fictícios (modelo) : temperatura do forno, temperatura da água,
                                nível da banheira
   Atuadores                   : 5 LEDs PWM (luzes), LED azul (compressor do
                                ar), LED vermelho (resistência do forno),
                                LED laranja (aquecedor de água), relé
                                (válvula de água), 2 servos (cortinas),
                                buzzer (avisos)
  ===========================================================================
*/
#include <Arduino.h>
#include <DHTesp.h>
#include <ESP32Servo.h>
#include <ArduinoJson.h>

// ----------------------------- Pinagem -------------------------------------
#define PIN_DHT            15
#define PIN_LDR            34
#define PIN_PIR            27
#define PIN_LUZ_SALA        4
#define PIN_LUZ_COZINHA    16
#define PIN_LUZ_QUARTO     17
#define PIN_LUZ_BANHEIRO    5
#define PIN_LUZ_GARAGEM    18
#define PIN_AR_COMPRESSOR  23
#define PIN_FORNO          19
#define PIN_AQUECEDOR      21
#define PIN_VALVULA_AGUA   26
#define PIN_SERVO_SALA     13
#define PIN_SERVO_QUARTO   14
#define PIN_BUZZER         25

const unsigned long INTERVALO_TELEMETRIA = 3000;  // ms
const unsigned long TEMPO_LUZ_GARAGEM    = 30000; // ms acesa após detecção

DHTesp dht;
Servo servoSala, servoQuarto;

// ----------------------------- Estado --------------------------------------
struct Luz { const char* nome; const char* id; uint8_t pino; bool ligada; int intensidade; };
Luz luzes[] = {
  {"Sala",     "sala",     PIN_LUZ_SALA,     true,  70},
  {"Cozinha",  "cozinha",  PIN_LUZ_COZINHA,  true,  85},
  {"Quarto",   "quarto",   PIN_LUZ_QUARTO,   false, 40},
  {"Banheiro", "banheiro", PIN_LUZ_BANHEIRO, false, 60},
  {"Garagem",  "garagem",  PIN_LUZ_GARAGEM,  false, 100},
};
const int N_LUZES = sizeof(luzes) / sizeof(luzes[0]);

struct {
  bool ligado = true; String modo = "auto"; String ventilacao = "auto"; int setpoint = 23;
} ar;

struct { bool ligado = false; int alvo = 38; float temp = 24; } chuveiro;
struct { bool enchendo = false; int alvo = 37; float temp = 24; float nivel = 0; } banheira;
struct { bool ligado = false; int alvo = 180; float temp = 25; bool preaquecido = false;
         unsigned long fimTimer = 0; int timerMin = 0; } forno;

struct Cortina { const char* nome; Servo* servo; int alvo; int pos; };
Cortina cortinas[] = { {"Sala", &servoSala, 100, 100}, {"Quarto", &servoQuarto, 30, 30} };

struct { bool ativo = true; String abrir = "06:30"; String fechar = "18:30"; String ultimo = ""; } agenda;

bool sensorAutoGaragem = true;
bool presencaGaragem = false;
bool pirAnterior = false;
unsigned long desligaGaragemEm = 0;

float tempAmb = 0, umidAmb = 0; int lux = 0;

// Relógio interno (sincronizado pelo painel). Começa 06:29:45 para a
// programação das cortinas disparar logo na demonstração.
long segundosBase = 6L * 3600 + 29 * 60 + 45;
unsigned long millisBase = 0;

unsigned long ultimaTelemetria = 0, ultimaSimulacao = 0;
unsigned long nTelemetria = 0;
String bufferSerial = "";

// Protótipos
void imprimirTelemetria(bool completa);

// ----------------------------- Utilidades ----------------------------------
String horaAtual(bool comSegundos) {
  long s = (segundosBase + (millis() - millisBase) / 1000) % 86400;
  char b[9];
  if (comSegundos) sprintf(b, "%02ld:%02ld:%02ld", s / 3600, (s / 60) % 60, s % 60);
  else             sprintf(b, "%02ld:%02ld", s / 3600, (s / 60) % 60);
  return String(b);
}

void registrar(const String& txt) { Serial.println("[" + horaAtual(true) + "] " + txt); }

void bip(int freq, int ms) { tone(PIN_BUZZER, freq, ms); }

void publicarEvento(const String& msg) {
  registrar(">> " + msg);
  JsonDocument d;
  d["tipo"] = "evento";
  d["topico"] = "casa/hub/evento";
  d["mensagem"] = msg;
  d["hora"] = horaAtual(false);
  serializeJson(d, Serial);
  Serial.println();
}

Luz* buscarLuz(const String& id) {
  for (int i = 0; i < N_LUZES; i++) if (id == luzes[i].id) return &luzes[i];
  return nullptr;
}
Cortina* buscarCortina(const String& id) {
  if (id == "sala") return &cortinas[0];
  if (id == "quarto") return &cortinas[1];
  return nullptr;
}

// ----------------------------- Atuadores -----------------------------------
void aplicarLuzes() {
  for (int i = 0; i < N_LUZES; i++)
    analogWrite(luzes[i].pino, luzes[i].ligada ? map(luzes[i].intensidade, 0, 100, 0, 255) : 0);
}

void aplicarAtuadores() {
  aplicarLuzes();

  // Ar-condicionado: brilho do LED = potência do compressor
  int pwmAr = 0;
  if (ar.ligado) {
    if (ar.modo == "ventilar") pwmAr = 30;
    else pwmAr = constrain((int)(fabs(tempAmb - ar.setpoint) * 80) + 40, 40, 255);
  }
  analogWrite(PIN_AR_COMPRESSOR, pwmAr);

  // Forno: resistência ligada enquanto abaixo do alvo (controle liga/desliga)
  bool resistencia = forno.ligado && forno.temp < forno.alvo;
  digitalWrite(PIN_FORNO, resistencia);

  // Água: válvula (relé) e aquecedor
  bool valvula = chuveiro.ligado || banheira.enchendo;
  digitalWrite(PIN_VALVULA_AGUA, valvula);
  bool aquecendo = (chuveiro.ligado && chuveiro.temp < chuveiro.alvo + 0.5) ||
                   (banheira.enchendo && banheira.temp < banheira.alvo + 0.5);
  digitalWrite(PIN_AQUECEDOR, aquecendo);
}

// ----------------------------- Sensores ------------------------------------
void lerSensores() {
  // O DHT22 só pode ser lido a cada ~2 s
  static unsigned long ultimaLeituraDHT = 0;
  if (ultimaLeituraDHT == 0 || millis() - ultimaLeituraDHT >= 2000) {
    ultimaLeituraDHT = millis();
    TempAndHumidity th = dht.getTempAndHumidity();
    if (!isnan(th.temperature)) { tempAmb = th.temperature; umidAmb = th.humidity; }
  }

  // Conversão do módulo LDR do Wokwi para lux (ADC 12 bits, 3.3 V)
  int adc = analogRead(PIN_LDR);
  float v = adc / 4095.0 * 3.3;
  if (v > 0.01 && v < 3.29) {
    float r = 2000.0 * v / (1 - v / 3.3);
    lux = (int)pow(50e3 * pow(10, 0.7) / r, 1 / 0.7);
  }

  // PIR da garagem (borda de subida = chegada)
  bool pir = digitalRead(PIN_PIR);
  if (pir && !pirAnterior) {
    presencaGaragem = true;
    String msg = "Presenca detectada na garagem";
    if (sensorAutoGaragem) {
      Luz* g = buscarLuz("garagem");
      g->ligada = true;
      desligaGaragemEm = millis() + TEMPO_LUZ_GARAGEM;
      msg += " - luz da garagem acionada";
    }
    publicarEvento(msg);
    bip(1800, 80);
  }
  pirAnterior = pir;
  if (desligaGaragemEm && millis() > desligaGaragemEm && !pir) {
    desligaGaragemEm = 0;
    presencaGaragem = false;
    buscarLuz("garagem")->ligada = false;
    registrar("Garagem sem movimento ha 30 s - luz da garagem desligada");
  }
}

// Modelo térmico fictício (executa 1x por segundo)
void simularProcessos() {
  // Chuveiro
  chuveiro.temp += ((chuveiro.ligado ? chuveiro.alvo : 24) - chuveiro.temp) * (chuveiro.ligado ? 0.25 : 0.1);

  // Banheira
  if (banheira.enchendo) {
    banheira.nivel = min(100.0f, banheira.nivel + 1.5f);
    banheira.temp += (banheira.alvo - banheira.temp) * 0.12;
    if (banheira.nivel >= 100) {
      banheira.enchendo = false;
      publicarEvento("Banheira cheia: valvula fechada automaticamente");
      bip(1200, 300);
    }
  } else if (banheira.nivel > 0) banheira.temp += (26 - banheira.temp) * 0.003;

  // Forno
  if (forno.ligado) {
    float passo = (forno.alvo - forno.temp) * 0.07;
    forno.temp += min(6.0f, passo) + random(-4, 5) / 10.0;
    if (!forno.preaquecido && forno.temp >= forno.alvo - 3) {
      forno.preaquecido = true;
      publicarEvento("Forno pre-aquecido a " + String(forno.alvo) + " C");
      bip(2000, 150); delay(200); bip(2000, 150);
    }
    if (forno.fimTimer && millis() >= forno.fimTimer) {
      forno.ligado = false; forno.fimTimer = 0; forno.timerMin = 0;
      publicarEvento("Timer do forno encerrado: forno desligado");
      bip(2500, 600);
    }
  } else forno.temp += (25 - forno.temp) * 0.015;

  // Cortinas: o servo anda 5% por segundo até a posição alvo
  for (auto& c : cortinas) {
    if (c.pos != c.alvo) {
      int passo = constrain(c.alvo - c.pos, -5, 5);
      c.pos += passo;
      c.servo->write(map(c.pos, 0, 100, 0, 180));
      if (c.pos == c.alvo) registrar("Cortina " + String(c.nome) + " parada em " + String(c.pos) + "% aberta");
    }
  }

  // Programação automática das cortinas
  String hm = horaAtual(false);
  if (agenda.ativo && hm != agenda.ultimo && (hm == agenda.abrir || hm == agenda.fechar)) {
    agenda.ultimo = hm;
    bool abrir = hm == agenda.abrir;
    for (auto& c : cortinas) c.alvo = abrir ? 100 : 0;
    publicarEvento(String("Programacao: cortinas ") + (abrir ? "abrindo" : "fechando") + " (" + hm + ")");
  }
}

// ----------------------------- Comandos ------------------------------------
void processarComando(const String& linha) {
  if (linha == "status" || linha == "ajuda") { imprimirTelemetria(true); return; }

  JsonDocument doc;
  DeserializationError erro = deserializeJson(doc, linha);
  if (erro) { registrar("[ERRO] Comando invalido (" + String(erro.c_str()) + "): " + linha); return; }

  String disp   = doc["dispositivo"] | "";
  String acao   = doc["acao"] | "";
  String comodo = doc["comodo"] | "";
  JsonVariant valor = doc["valor"];
  String resp = "";

  if (disp == "ar") {
    if (acao == "energia")    { ar.ligado = valor.as<bool>(); resp = String("Ar-condicionado ") + (ar.ligado ? "LIGADO" : "DESLIGADO"); }
    if (acao == "setpoint")   { ar.setpoint = constrain(valor.as<int>(), 16, 30); resp = "Ar-condicionado ajustado para " + String(ar.setpoint) + " C"; }
    if (acao == "modo")       { ar.modo = valor.as<String>(); resp = "Ar-condicionado no modo " + ar.modo; }
    if (acao == "ventilacao") { ar.ventilacao = valor.as<String>(); resp = "Ventilacao do ar: " + ar.ventilacao; }
  }
  else if (disp == "luzes") {
    Luz* l = buscarLuz(comodo);
    if (!l) { registrar("[ERRO] Comodo desconhecido: " + comodo); return; }
    if (acao == "energia") {
      l->ligada = valor.as<bool>();
      if (comodo == "garagem") desligaGaragemEm = 0;
      resp = String("Luz ") + l->nome + (l->ligada ? " acionada" : " desligada");
    }
    if (acao == "intensidade") {
      l->intensidade = constrain(valor.as<int>(), 0, 100); l->ligada = l->intensidade > 0;
      resp = String("Luz ") + l->nome + " em " + String(l->intensidade) + "%";
    }
    if (acao == "sensor_auto") {
      sensorAutoGaragem = valor.as<bool>();
      resp = String("Sensor de presenca da garagem ") + (sensorAutoGaragem ? "em modo automatico" : "em modo manual");
    }
  }
  else if (disp == "chuveiro") {
    if (acao == "energia")     { chuveiro.ligado = valor.as<bool>(); resp = String("Chuveiro: agua ") + (chuveiro.ligado ? "ABERTA" : "FECHADA"); }
    if (acao == "temperatura") { chuveiro.alvo = constrain(valor.as<int>(), 25, 45); resp = "Temperatura do chuveiro: " + String(chuveiro.alvo) + " C"; }
  }
  else if (disp == "banheira") {
    if (acao == "encher")      { banheira.enchendo = valor.as<bool>(); resp = String("Banheira: ") + (banheira.enchendo ? "enchendo" : "valvula fechada"); }
    if (acao == "esvaziar")    { banheira.enchendo = false; banheira.nivel = 0; resp = "Banheira: ralo aberto, esvaziando"; }
    if (acao == "temperatura") { banheira.alvo = constrain(valor.as<int>(), 25, 42); resp = "Temperatura da banheira: " + String(banheira.alvo) + " C"; }
  }
  else if (disp == "forno") {
    if (acao == "energia") {
      forno.ligado = valor.as<bool>(); forno.preaquecido = false;
      if (!forno.ligado) { forno.fimTimer = 0; forno.timerMin = 0; }
      resp = String("Forno ") + (forno.ligado ? "LIGADO - alvo " + String(forno.alvo) + " C" : "DESLIGADO");
    }
    if (acao == "temperatura") { forno.alvo = constrain(valor.as<int>(), 50, 280); forno.preaquecido = false; resp = "Forno ajustado para " + String(forno.alvo) + " C"; }
    if (acao == "timer") {
      forno.timerMin = valor.as<int>();
      forno.fimTimer = forno.timerMin ? millis() + forno.timerMin * 60000UL : 0;
      if (forno.timerMin) forno.ligado = true;
      resp = forno.timerMin ? "Timer do forno: " + String(forno.timerMin) + " min" : "Timer do forno cancelado";
    }
  }
  else if (disp == "cortinas") {
    if (acao == "posicao") {
      Cortina* c = buscarCortina(comodo);
      if (!c) { registrar("[ERRO] Cortina desconhecida: " + comodo); return; }
      c->alvo = constrain(valor.as<int>(), 0, 100);
      resp = String("Cortina ") + c->nome + " movendo para " + String(c->alvo) + "% aberta";
    }
    if (acao == "agenda") {
      agenda.ativo  = valor["ativo"] | agenda.ativo;
      agenda.abrir  = valor["abrir"] | agenda.abrir.c_str();
      agenda.fechar = valor["fechar"] | agenda.fechar.c_str();
      resp = "Programacao das cortinas: " + String(agenda.ativo ? "ATIVA" : "DESATIVADA") +
             " - abrir " + agenda.abrir + " - fechar " + agenda.fechar;
    }
  }
  else if (disp == "sistema" && acao == "sincronizar_hora") {
    String h = valor.as<String>(); // "HH:MM"
    segundosBase = h.substring(0, 2).toInt() * 3600L + h.substring(3, 5).toInt() * 60L;
    millisBase = millis();
    resp = "Relogio sincronizado: " + horaAtual(false);
  }

  if (resp == "") { registrar("[ERRO] Acao nao reconhecida: " + disp + "/" + acao); return; }
  registrar("<< CMD #" + String((int)(doc["id"] | 0)) + " - " + resp);
  bip(2400, 25);
  aplicarAtuadores();
}

void lerComandos() {
  while (Serial.available()) {
    char ch = Serial.read();
    if (ch == '\n' || ch == '\r') {
      bufferSerial.trim();
      if (bufferSerial.length()) processarComando(bufferSerial);
      bufferSerial = "";
    } else bufferSerial += ch;
  }
}

// ----------------------------- Telemetria ----------------------------------
int potenciaW() {
  int p = 85;
  if (ar.ligado) p += ar.modo == "ventilar" ? 120 : 500 + (int)(min(1.0f, fabsf(tempAmb - ar.setpoint) / 3) * 900);
  for (int i = 0; i < N_LUZES; i++) if (luzes[i].ligada) p += 12 * luzes[i].intensidade / 100;
  if (chuveiro.ligado) p += 5500;
  if (banheira.enchendo) p += 3000;
  if (forno.ligado) p += forno.temp < forno.alvo - 3 ? 2400 : 900;
  return p;
}

void imprimirTelemetria(bool completa) {
  nTelemetria++;
  Serial.println();
  Serial.println("========== TELEMETRIA #" + String(nTelemetria) + " - " + horaAtual(true) + " ==========");
  Serial.printf("Temperatura: %.1f C | Umidade: %.0f %% | Luz externa: %d lux\n", tempAmb, umidAmb, lux);
  Serial.printf("Ar-condicionado: %s | modo %s | alvo %d C | ventilacao %s\n",
                ar.ligado ? "LIGADO" : "desligado", ar.modo.c_str(), ar.setpoint, ar.ventilacao.c_str());
  Serial.print("Luzes: ");
  for (int i = 0; i < N_LUZES; i++) {
    Serial.print(luzes[i].nome);
    Serial.print(luzes[i].ligada ? "=" + String(luzes[i].intensidade) + "% " : "=off ");
  }
  Serial.println();
  Serial.printf("Garagem: %s | sensor %s\n", presencaGaragem ? "PRESENCA DETECTADA" : "sem movimento",
                sensorAutoGaragem ? "automatico" : "manual");
  Serial.printf("Chuveiro: %s (%.1f C / alvo %d C) | Banheira: %.0f%% - %.1f C%s\n",
                chuveiro.ligado ? "AGUA ABERTA" : "fechado", chuveiro.temp, chuveiro.alvo,
                banheira.nivel, banheira.temp, banheira.enchendo ? " - enchendo" : "");
  Serial.printf("Forno: %s | %.0f C / alvo %d C", forno.ligado ? "LIGADO" : "desligado", forno.temp, forno.alvo);
  if (forno.fimTimer) Serial.printf(" | timer %lus", (forno.fimTimer - millis()) / 1000);
  Serial.println();
  Serial.printf("Cortinas: Sala %d%% - Quarto %d%% | Programacao %s (abre %s, fecha %s)\n",
                cortinas[0].pos, cortinas[1].pos, agenda.ativo ? "ativa" : "desligada",
                agenda.abrir.c_str(), agenda.fechar.c_str());
  Serial.printf("Consumo estimado: %d W\n", potenciaW());

  // Mesma informação em JSON (é isto que o painel lê / o MQTT publicaria)
  JsonDocument d;
  d["tipo"] = "telemetria";
  d["topico"] = "casa/hub/telemetria";
  d["temp"] = round(tempAmb * 10) / 10.0;
  d["umid"] = (int)umidAmb;
  d["lux"] = lux;
  d["presenca_garagem"] = presencaGaragem;
  d["forno_temp"] = (int)forno.temp;
  d["chuveiro_temp"] = round(chuveiro.temp * 10) / 10.0;
  d["banheira_nivel"] = (int)banheira.nivel;
  d["banheira_temp"] = round(banheira.temp * 10) / 10.0;
  d["cortina_sala"] = cortinas[0].pos;
  d["cortina_quarto"] = cortinas[1].pos;
  d["potencia_w"] = potenciaW();
  d["hora"] = horaAtual(false);
  serializeJson(d, Serial);
  Serial.println();
  if (completa) {
    Serial.println("Exemplo de comando: {\"dispositivo\":\"luzes\",\"comodo\":\"sala\",\"acao\":\"intensidade\",\"valor\":40}");
  }
}

// ----------------------------- Setup / Loop --------------------------------
void setup() {
  Serial.begin(115200);
  delay(300);

  for (int i = 0; i < N_LUZES; i++) pinMode(luzes[i].pino, OUTPUT);
  pinMode(PIN_AR_COMPRESSOR, OUTPUT);
  pinMode(PIN_FORNO, OUTPUT);
  pinMode(PIN_AQUECEDOR, OUTPUT);
  pinMode(PIN_VALVULA_AGUA, OUTPUT);
  pinMode(PIN_BUZZER, OUTPUT);
  pinMode(PIN_PIR, INPUT);

  dht.setup(PIN_DHT, DHTesp::DHT22);
  servoSala.attach(PIN_SERVO_SALA, 500, 2400);
  servoQuarto.attach(PIN_SERVO_QUARTO, 500, 2400);
  for (auto& c : cortinas) c.servo->write(map(c.pos, 0, 100, 0, 180));

  millisBase = millis();
  Serial.println();
  Serial.println("==============================================");
  Serial.println("  LUMEN HOME - Hub IoT ESP32-LUMEN-01 v1.0.0");
  Serial.println("  Canal: Serial 115200 (pronto para MQTT)");
  Serial.println("  Digite 'status' ou cole um comando JSON");
  Serial.println("==============================================");
  Serial.println("{\"tipo\":\"status\",\"topico\":\"casa/hub/status\",\"hub\":\"ESP32-LUMEN-01\",\"online\":true}");

  lerSensores();
  aplicarAtuadores();
  bip(1500, 100);
}

void loop() {
  lerComandos();
  lerSensores();

  if (millis() - ultimaSimulacao >= 1000) {
    ultimaSimulacao = millis();
    simularProcessos();
    aplicarAtuadores();
  }
  if (millis() - ultimaTelemetria >= INTERVALO_TELEMETRIA) {
    ultimaTelemetria = millis();
    imprimirTelemetria(false);
  }
  delay(20);
}
