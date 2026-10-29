/*
  CardioIA Conectada · Fase 3, Capítulo 1 · Grupo 20 · FIAP Graduação ON em IA
  Autor: Bruno de Souza Leite (RM567213)

  Pulseira cardíaca simulada no Wokwi com ESP32.

  - Sensores: DHT22 (temperatura e umidade) e um botão que simula o batimento
    cardíaco. Cada toque é um batimento, e o firmware calcula o BPM pelo
    intervalo entre os toques.
  - Edge Computing: toda leitura entra primeiro num buffer local na RAM. Sem
    conexão, a pulseira continua medindo e guardando. Quando a conexão volta,
    ela envia tudo o que ficou guardado e esvazia o buffer.
  - Fog/Cloud: com conexão, as leituras seguem por MQTT para o broker público
    da HiveMQ, de onde o Node-RED monta o dashboard.

  A conectividade é simulada pela chave deslizante no pino 13: para a direita,
  online; para a esquerda, offline. A variável booleana pedida no enunciado é
  `conectividadeSimulada`.
*/

#include <WiFi.h>
#include <PubSubClient.h>
#include <DHTesp.h>
#include <time.h>

// ===================== Pinos =====================
const int PINO_DHT = 15;         // DHT22: temperatura e umidade
const int PINO_BOTAO = 4;        // botão de batimento: um toque = um batimento
const int PINO_CHAVE_WIFI = 13;  // chave que liga e desliga a conectividade simulada
const int PINO_LED_ONLINE = 26;  // LED verde: conectado ao broker
const int PINO_LED_ALERTA = 27;  // LED vermelho: leitura fora dos limites

// ===================== Rede e MQTT =====================
const char* WIFI_SSID = "Wokwi-GUEST";  // rede aberta do simulador Wokwi
const char* WIFI_SENHA = "";
const int WIFI_CANAL = 6;               // canal fixo acelera a conexão no Wokwi
const char* MQTT_BROKER = "broker.hivemq.com";
const uint16_t MQTT_PORTA = 1883;
const char* TOPICO_BASE = "fiap/cardioia/g20";
const char* DISPOSITIVO = "pulseira-01";  // identifica a pulseira nos tópicos

// ===================== Limites clínicos =====================
// O dashboard do Node-RED usa os mesmos limites.
const float LIMITE_FEBRE_C = 38.0;
const int LIMITE_TAQUICARDIA_BPM = 120;
const int LIMITE_BRADICARDIA_BPM = 50;

// ===================== Amostragem e buffer =====================
// Modelo de negócio: a pulseira mede a cada 5 s, e o paciente pode passar
// algumas horas longe do Wi-Fi (passeio, exame, deslocamento). O buffer guarda
// cerca de 3,5 h de leituras normais e, em separado, cerca de 26 min de
// leituras em alerta. Assim, uma leitura de alerta nunca é descartada para
// abrir espaço para leituras normais.
const unsigned long INTERVALO_LEITURA_MS = 5000;
const int CAPACIDADE_NORMAL = 2560;   // 2560 x 5 s = 3 h 33 min
const int CAPACIDADE_ALERTA = 320;    // 320 x 5 s = 26 min de alerta contínuo
const int ENVIOS_POR_LOTE = 10;       // o atraso sai em lotes pequenos...
const unsigned long INTERVALO_LOTE_MS = 100;  // ...a cada 100 ms, sem travar o loop
const uint32_t ATRASO_MINIMO_S = 10;  // leitura que esperou mais que isso chega marcada como atrasada

// Bits do campo `flags` de cada leitura
const uint8_t F_FEBRE = 0x01;
const uint8_t F_TAQUICARDIA = 0x02;
const uint8_t F_BRADICARDIA = 0x04;
const uint8_t F_BPM_AUTO = 0x08;  // BPM do modo automático (ninguém tocou o botão)
const uint8_t F_ERRO_DHT = 0x10;
const uint8_t F_ALERTAS = F_FEBRE | F_TAQUICARDIA | F_BRADICARDIA;

// Cada leitura ocupa 16 bytes; as 2880 posições somam cerca de 46 KB de RAM.
struct Leitura {
  uint32_t seq;      // número sequencial
  uint32_t uptimeS;  // segundos desde o boot, usados para reconstruir o horário real
  int16_t tempX10;   // temperatura x 10 (36,5 °C vira 365)
  uint16_t umidX10;  // umidade x 10
  uint16_t bpm;
  uint8_t flags;
};

// Fila circular: quando enche, descarta a leitura mais antiga e conta o descarte.
struct Fila {
  Leitura* dados;
  int capacidade;
  int inicio;
  int tamanho;
  uint32_t descartadas;

  Fila(Leitura* d, int c) : dados(d), capacidade(c), inicio(0), tamanho(0), descartadas(0) {}

  void inserir(const Leitura& l) {
    if (tamanho == capacidade) {
      inicio = (inicio + 1) % capacidade;
      tamanho--;
      descartadas++;
    }
    dados[(inicio + tamanho) % capacidade] = l;
    tamanho++;
  }

  const Leitura& primeira() const { return dados[inicio]; }

  void removerPrimeira() {
    inicio = (inicio + 1) % capacidade;
    tamanho--;
  }
};

Leitura memoriaNormal[CAPACIDADE_NORMAL];
Leitura memoriaAlerta[CAPACIDADE_ALERTA];
Fila filaNormal(memoriaNormal, CAPACIDADE_NORMAL);
Fila filaAlerta(memoriaAlerta, CAPACIDADE_ALERTA);

DHTesp dht;
WiFiClient redeTcp;
PubSubClient mqtt(redeTcp);

String idCliente;
String topicoTelemetria;
String topicoStatus;

bool conectividadeSimulada = false;  // variável booleana do enunciado, lida da chave
bool relogioConfigurado = false;
uint32_t contadorSeq = 0;
unsigned long ultimaLeituraMs = 0;
unsigned long ultimaTentativaWifiMs = 0;
unsigned long ultimaTentativaMqttMs = 0;
unsigned long conectadoDesdeMs = 0;
unsigned long ultimoLoteMs = 0;

// ===================== Batimentos (botão) =====================
// A interrupção guarda o instante dos últimos 8 toques.
const int MAX_BATIDAS = 8;
volatile uint32_t batidas[MAX_BATIDAS];
volatile uint8_t proximaBatida = 0;
volatile uint8_t totalBatidas = 0;
volatile uint32_t ultimaBatidaMs = 0;

void IRAM_ATTR aoTocarBotao() {
  uint32_t agora = millis();
  if (agora - ultimaBatidaMs < 200) return;  // ignora o repique do botão (limite de 300 bpm)
  ultimaBatidaMs = agora;
  batidas[proximaBatida] = agora;
  proximaBatida = (proximaBatida + 1) % MAX_BATIDAS;
  if (totalBatidas < MAX_BATIDAS) totalBatidas++;
}

// BPM pelos toques dos últimos 15 s. Devolve 0 se ninguém tocou nos últimos 6 s.
int bpmPeloBotao() {
  uint32_t copia[MAX_BATIDAS];
  uint8_t total, proxima;
  noInterrupts();
  total = totalBatidas;
  proxima = proximaBatida;
  for (int i = 0; i < MAX_BATIDAS; i++) copia[i] = batidas[i];
  interrupts();

  uint32_t agora = millis();
  if (total < 2) return 0;
  uint32_t maisRecente = copia[(proxima + MAX_BATIDAS - 1) % MAX_BATIDAS];
  if (agora - maisRecente > 6000) return 0;

  uint32_t maisAntiga = maisRecente;
  int usadas = 1;
  for (int k = 2; k <= total; k++) {
    uint32_t t = copia[(proxima + MAX_BATIDAS - k) % MAX_BATIDAS];
    if (agora - t > 15000) break;
    maisAntiga = t;
    usadas++;
  }
  if (usadas < 2 || maisRecente == maisAntiga) return 0;
  return (int)lround(60000.0 * (usadas - 1) / (maisRecente - maisAntiga));
}

// Sem toques recentes, simula um pulso de repouso (64 a 84 bpm) para o
// gráfico não ficar vazio. Tocar o botão volta ao BPM medido.
int bpmAutomatico() {
  static float bpm = 72.0;
  bpm += random(-20, 21) / 10.0;
  bpm = constrain(bpm, 64.0, 84.0);
  return (int)lround(bpm);
}

// ===================== Horário e JSON =====================
bool relogioSincronizado() { return time(nullptr) > 1700000000; }

// Horário real (UTC) da leitura: hora atual menos o tempo que ela esperou no buffer.
uint32_t horarioDaLeitura(const Leitura& l) {
  if (!relogioSincronizado()) return 0;
  uint32_t esperaS = millis() / 1000 - l.uptimeS;
  return (uint32_t)time(nullptr) - esperaS;
}

void montarJson(const Leitura& l, char* destino, size_t tamanho) {
  uint32_t esperaS = millis() / 1000 - l.uptimeS;
  snprintf(destino, tamanho,
           "{\"dispositivo\":\"%s\",\"seq\":%lu,\"ts\":%lu,\"uptime_s\":%lu,"
           "\"temperatura\":%.1f,\"umidade\":%.1f,\"bpm\":%u,\"fonte_bpm\":\"%s\","
           "\"alerta\":%s,\"febre\":%s,\"taquicardia\":%s,\"bradicardia\":%s,"
           "\"erro_dht\":%s,\"atrasado\":%s}",
           DISPOSITIVO, (unsigned long)l.seq, (unsigned long)horarioDaLeitura(l),
           (unsigned long)l.uptimeS, l.tempX10 / 10.0, l.umidX10 / 10.0, (unsigned)l.bpm,
           (l.flags & F_BPM_AUTO) ? "auto" : "botao",
           (l.flags & F_ALERTAS) ? "true" : "false",
           (l.flags & F_FEBRE) ? "true" : "false",
           (l.flags & F_TAQUICARDIA) ? "true" : "false",
           (l.flags & F_BRADICARDIA) ? "true" : "false",
           (l.flags & F_ERRO_DHT) ? "true" : "false",
           esperaS > ATRASO_MINIMO_S ? "true" : "false");
}

// ===================== Leitura dos sensores =====================
void registrarLeitura() {
  TempAndHumidity th = dht.getTempAndHumidity();
  bool erroDht = isnan(th.temperature) || isnan(th.humidity);

  int bpm = bpmPeloBotao();
  bool automatico = bpm == 0;
  if (automatico) bpm = bpmAutomatico();

  Leitura l;
  l.seq = ++contadorSeq;
  l.uptimeS = millis() / 1000;
  l.tempX10 = erroDht ? 0 : (int16_t)lround(th.temperature * 10);
  l.umidX10 = erroDht ? 0 : (uint16_t)lround(th.humidity * 10);
  l.bpm = bpm;
  l.flags = 0;
  if (automatico) l.flags |= F_BPM_AUTO;
  if (erroDht) l.flags |= F_ERRO_DHT;
  if (!erroDht && th.temperature > LIMITE_FEBRE_C) l.flags |= F_FEBRE;
  if (bpm > LIMITE_TAQUICARDIA_BPM) l.flags |= F_TAQUICARDIA;
  if (bpm < LIMITE_BRADICARDIA_BPM) l.flags |= F_BRADICARDIA;

  // Decisão local (edge): o LED vermelho acende mesmo sem conexão.
  bool alerta = l.flags & F_ALERTAS;
  digitalWrite(PINO_LED_ALERTA, alerta ? HIGH : LOW);

  // Store-and-forward: toda leitura passa pelo buffer antes de ir para a nuvem.
  (alerta ? filaAlerta : filaNormal).inserir(l);

  if (erroDht) {
    Serial.printf("[LEITURA #%lu] falha no DHT22 | BPM=%d (%s)\n", (unsigned long)l.seq, bpm,
                  automatico ? "auto" : "botao");
  } else {
    Serial.printf("[LEITURA #%lu] T=%.1f °C  U=%.1f %%  BPM=%d (%s)\n", (unsigned long)l.seq,
                  th.temperature, th.humidity, bpm, automatico ? "auto" : "botao");
  }
  if (l.flags & F_FEBRE) Serial.printf("[ALERTA] febre: %.1f °C\n", th.temperature);
  if (l.flags & F_TAQUICARDIA) Serial.printf("[ALERTA] taquicardia: %d bpm\n", bpm);
  if (l.flags & F_BRADICARDIA) Serial.printf("[ALERTA] bradicardia: %d bpm\n", bpm);
  if (!conectividadeSimulada || !mqtt.connected()) {
    Serial.printf("[OFFLINE] guardada no buffer local (normais %d/%d, alertas %d/%d, descartadas %lu)\n",
                  filaNormal.tamanho, CAPACIDADE_NORMAL, filaAlerta.tamanho, CAPACIDADE_ALERTA,
                  (unsigned long)(filaNormal.descartadas + filaAlerta.descartadas));
  }
}

// ===================== Conexão =====================
void publicarStatus() {
  char json[200];
  snprintf(json, sizeof json,
           "{\"online\":true,\"dispositivo\":\"%s\",\"fila_normal\":%d,\"fila_alerta\":%d,"
           "\"capacidade\":%d,\"descartadas\":%lu,\"rssi\":%d}",
           DISPOSITIVO, filaNormal.tamanho, filaAlerta.tamanho, CAPACIDADE_NORMAL + CAPACIDADE_ALERTA,
           (unsigned long)(filaNormal.descartadas + filaAlerta.descartadas), (int)WiFi.RSSI());
  mqtt.publish(topicoStatus.c_str(), json, true);  // retido: quem abrir o dashboard vê o último status
}

void conectarMqtt() {
  Serial.printf("[MQTT] conectando a %s:%u...\n", MQTT_BROKER, MQTT_PORTA);
  // Last Will: se a conexão cair sem aviso, o broker publica "offline" no status.
  if (mqtt.connect(idCliente.c_str(), nullptr, nullptr, topicoStatus.c_str(), 0, true, "{\"online\":false}")) {
    conectadoDesdeMs = millis();
    Serial.printf("[MQTT] conectado; %d leituras esperando no buffer\n", filaNormal.tamanho + filaAlerta.tamanho);
    publicarStatus();
  } else {
    Serial.printf("[MQTT] falha (estado %d); nova tentativa em 3 s\n", mqtt.state());
  }
}

void iniciarWifi() {
  WiFi.begin(WIFI_SSID, WIFI_SENHA, WIFI_CANAL);
  ultimaTentativaWifiMs = millis();
}

void gerenciarConexao() {
  bool chaveOnline = digitalRead(PINO_CHAVE_WIFI) == HIGH;
  if (chaveOnline != conectividadeSimulada) {
    conectividadeSimulada = chaveOnline;
    Serial.printf("\n[WIFI] conectividade simulada: %s\n", conectividadeSimulada ? "ONLINE" : "OFFLINE");
    if (conectividadeSimulada) {
      iniciarWifi();
    } else {
      if (mqtt.connected()) {
        mqtt.publish(topicoStatus.c_str(), "{\"online\":false}", true);
        mqtt.disconnect();
      }
      WiFi.disconnect();
    }
  }
  if (!conectividadeSimulada) return;

  if (WiFi.status() != WL_CONNECTED) {
    if (millis() - ultimaTentativaWifiMs > 15000) iniciarWifi();  // tenta de novo se travar
    return;
  }
  if (!relogioConfigurado) {
    configTime(0, 0, "pool.ntp.org", "time.google.com");  // UTC; o dashboard mostra no fuso local
    relogioConfigurado = true;
  }
  if (!mqtt.connected() && millis() - ultimaTentativaMqttMs > 3000) {
    ultimaTentativaMqttMs = millis();
    conectarMqtt();
  }
}

// ===================== Sincronização com a nuvem =====================
// Envia o buffer em lotes: alertas primeiro, depois as leituras normais, sempre
// da mais antiga para a mais nova. Cada leitura só sai do buffer depois que o
// envio dá certo; se falhar, ela fica para a próxima tentativa.
void sincronizar() {
  static int enviadasNaRodada = 0;
  if (!conectividadeSimulada || !mqtt.connected()) return;
  if (filaAlerta.tamanho + filaNormal.tamanho == 0) return;
  // Espera o relógio (NTP) por até 8 s para mandar o horário real das leituras guardadas.
  if (!relogioSincronizado() && millis() - conectadoDesdeMs < 8000) return;
  if (millis() - ultimoLoteMs < INTERVALO_LOTE_MS) return;
  ultimoLoteMs = millis();

  char json[400];
  int enviadas = 0;
  while (enviadas < ENVIOS_POR_LOTE && filaAlerta.tamanho + filaNormal.tamanho > 0) {
    Fila& fila = filaAlerta.tamanho > 0 ? filaAlerta : filaNormal;
    montarJson(fila.primeira(), json, sizeof json);
    if (!mqtt.publish(topicoTelemetria.c_str(), json)) {
      Serial.println("[MQTT] falha ao publicar; a leitura continua no buffer");
      break;
    }
    Serial.print("[NUVEM] ");
    Serial.println(json);  // envio para a nuvem via Serial, como pede a Parte 1
    fila.removerPrimeira();
    enviadas++;
  }
  enviadasNaRodada += enviadas;

  if (filaAlerta.tamanho + filaNormal.tamanho == 0) {
    if (enviadasNaRodada > 1) {
      Serial.printf("[SYNC] buffer local esvaziado: %d leituras sincronizadas\n", enviadasNaRodada);
    }
    enviadasNaRodada = 0;
    publicarStatus();
  }
}

void atualizarLeds() {
  digitalWrite(PINO_LED_ONLINE, (conectividadeSimulada && mqtt.connected()) ? HIGH : LOW);
}

// ===================== setup e loop =====================
void setup() {
  Serial.begin(115200);
  pinMode(PINO_BOTAO, INPUT_PULLUP);
  pinMode(PINO_CHAVE_WIFI, INPUT_PULLUP);
  pinMode(PINO_LED_ONLINE, OUTPUT);
  pinMode(PINO_LED_ALERTA, OUTPUT);
  attachInterrupt(digitalPinToInterrupt(PINO_BOTAO), aoTocarBotao, FALLING);
  dht.setup(PINO_DHT, DHTesp::DHT22);
  randomSeed(esp_random());

  idCliente = "cardioia-g20-" + String((uint32_t)esp_random(), HEX);
  topicoTelemetria = String(TOPICO_BASE) + "/" + DISPOSITIVO + "/telemetria";
  topicoStatus = String(TOPICO_BASE) + "/" + DISPOSITIVO + "/status";

  WiFi.mode(WIFI_STA);
  mqtt.setServer(MQTT_BROKER, MQTT_PORTA);
  mqtt.setBufferSize(512);

  Serial.println("\n=== CardioIA Conectada · Grupo 20 ===");
  Serial.printf("Leitura a cada %lu s; buffer de %d leituras normais + %d de alerta (%u bytes)\n",
                INTERVALO_LEITURA_MS / 1000, CAPACIDADE_NORMAL, CAPACIDADE_ALERTA,
                (unsigned)(sizeof(memoriaNormal) + sizeof(memoriaAlerta)));
  Serial.printf("Tópico MQTT: %s\n", topicoTelemetria.c_str());
  Serial.println("Chave para a direita = online; para a esquerda = offline. Toque o botão para marcar batimentos.");
}

void loop() {
  gerenciarConexao();
  if (mqtt.connected()) mqtt.loop();

  if (millis() - ultimaLeituraMs >= INTERVALO_LEITURA_MS) {
    ultimaLeituraMs = millis();
    registrarLeitura();
  }

  sincronizar();
  atualizarLeds();
  delay(10);
}
