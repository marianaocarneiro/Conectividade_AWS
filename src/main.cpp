/**
 * @file 261127_Conectividade
 * @brief
 * @author Mariana de Oliveira Carneiro
 * @date 2026-11-27
 * @version 1.0.0
 */

#include <Arduino.h>
#include <ConectividadeESP32.h>
#include <ArduinoJson.h>
#include <time.h>

//------prototipos-----//
void aoSalvarPortal(const String &ssid);
void aoConectarWiFi();
void aoDesconectarWiFi();
void iniciarConexao();
void verificarBotao();
void aoConectarMQTT();
void aoDesconectarMQTT();
void enviarTelemetria();
void aoReceberMensagemMQTT(const char *topico, const String &mensagem);
void confirmarRecebimentoMensagem(const char *id, bool ok, const String &texto);
time_t tempoAgora_posix();

//------portal-----//
#define NOME_PORTAL "Portal_Mariana"       // nome da rede
#define SENHA_PORTAL nullptr               // ponteiro vazio = sem senha
const uint8_t QNT_FALHAS_ABRIR_PORTAL = 3; // quantia de tentativas de conexao para abrir automaticamente o portal
const uint32_t TEMPO_PORTAL_SEG = 120;     // fehca em dois minutos

// ------aws iot core ------ //
#define BROKER "afp9p6s0558q6-ats.iot.us-east-1.amazonaws.com"
#define PORTA_BROKER 8883
#define CLIENT_ID "esp32-mariana"
#define BASE_TOPICO "senai134/mariana"
#define CERT_CA "/certs/AmazonRootCA1.pem"
#define CERT_DISPOSITIVO "/certs/certificate.pem.crt"
#define CERT_CHAVE "/certs/private.pem.key"
const uint32_t INTERVALO_ENVIO_MS = 5000LU;

// relogio
#define FUSO_HORARIO "<-03>3"
#define SERVIDOR_NTP_1 "pool.ntp.org"
#define SERVIDOR_NTP_2 "time.google.com"
const time_t TS_MINIMO = 1767225600LL; // 1.767.225.600 -> 01/01/2026 00:00

// ------topicos globais------ //
const char *TOPICO_PUB[] = {
    BASE_TOPICO "/telemetria", //? envia os dados
    BASE_TOPICO "/resposta"    //? confirma o comando
};

const char *TOPICO_SUB[] = {
    BASE_TOPICO "/comando" //? recebe o comando
};

//? informa a biblioteca sobre onde estao os topicos e susas quantidades
ConfigTopicos topicos = {TOPICO_PUB, 2, TOPICO_SUB, 1};

// ------HARDWARE ------ //
const int PINO_BOOT = 0;
const uint32_t TEMPO_BOTAO_ABRIR_PORTAL_MS = 3000; // quando o botao for apertado por 3 seg abre o portal

void setup()
{
  Serial.begin(115200);
  pinMode(PINO_BOOT, INPUT_PULLUP);
  iniciarConexao();
}

void loop()
{
  conectividade.update();
  verificarBotao();

  static uint32_t ultimoEnvio_ms = 0;
  if (millis() - ultimoEnvio_ms > INTERVALO_ENVIO_MS)
  {
    ultimoEnvio_ms = millis();
    enviarTelemetria();
  }
}

void iniciarConexao()
{ // conectividade.definirPortalAutomatico(ativo, nome, senha, falhas);
  //  ativo = liga ou desliga
  //  nome = nome da rede
  //  senha = senha do poral. nullptr para sem senha
  //  falhas = quantas tentativas antes de abrir
  conectividade.definirPortalAutomatico(true, NOME_PORTAL, SENHA_PORTAL, QNT_FALHAS_ABRIR_PORTAL); // faz  a biblioteca abrir sozinha

  // registra a funcao que a biblioteca chama quando alguem clica em "salvar e conectar" na pg inicial
  conectividade.registrarCallbackPortalSalvo(aoSalvarPortal);

  // registra a funcao chamada toda vez que o wifi conecta
  conectividade.registrarCallbackWiFiConectado(aoConectarWiFi);

  // registra a funcao chamada quando a conexao que existia cai
  conectividade.registrarCallbackWiFiDesconectado(aoDesconectarWiFi);

  // registra a funcao chamada quando o mqtt e conectado
  conectividade.registrarCallbackMQTTConectado(aoConectarMQTT);

  // registra a funcao chamada quando o mqtt e desconectado
  conectividade.registrarCallbackMQTTDesconectado(aoDesconectarMQTT);

  ConfigAWS configuracaoAWS = {BROKER, PORTA_BROKER, CLIENT_ID, CERT_CA, CERT_DISPOSITIVO, CERT_CHAVE};
  conectividade.beginAWS(WIFI_SALVO, configuracaoAWS, topicos);
}

void aoSalvarPortal(const String &ssid)
{
  Serial.printf("Rede selecionada: %s\n\r", ssid.c_str());
  Serial.println("WiFi desconectado - tentando reconectar..");
}

void aoConectarWiFi()
{
  Serial.printf("Conectado a %s - IP %s \n\r", conectividade.ssidAtual().c_str(), WiFi.localIP().toString().c_str());

  configTzTime(FUSO_HORARIO, SERVIDOR_NTP_1, SERVIDOR_NTP_2);
}

void aoDesconectarWiFi()
{
  Serial.println("WiFi desconectado - tentando reconectar..");
}

void aoConectarMQTT()
{
  Serial.printf("Conectado ao broker %s:%d como %s\n\r", BROKER, PORTA_BROKER, CLIENT_ID);
}

void aoDesconectarMQTT()
{
  Serial.println("Broker desconectado - as mensagens vao ser salvas em fila.");
}

void enviarTelemetria()
{
  static uint16_t sequencia = 0;

  JsonDocument doc;
  doc["dispositivo"] = CLIENT_ID;
  doc["seq"] = sequencia++;
  doc["temp"] = 35.4;
  doc["rssi"] = WiFi.RSSI(); // sinal de rede wifi do esp32
  doc["timestamp"] = (uint32_t)tempoAgora_posix();

  String json;
  serializeJson(doc, json);

  bool enviou = conectividade.publicar(0, json); // pub no topico indice 0
  Serial.printf("Telemetria %s: %s\n\r", enviou ? "enviada" : "na fila", json.c_str());
}

void aoReceberMensagemMQTT(const char *topico, const String &mensagem)
{
  Serial.printf("Recebido e, %s: %s\n\r", topico, mensagem.c_str());
}

time_t tempoAgora_posix()
{
  time_t agora = time(nullptr);

  //?nao retorna hora que for menor que o minimo
  if (agora < TS_MINIMO)
    return 0;

  return agora;
}

void confirmarRecebimentoMensagem(const char *id, bool ok, const String &texto)
{
}

void verificarBotao()
{
  static uint32_t tempoInicioAperto_ms = 0;
  bool estadoBotaoBoot = digitalRead(PINO_BOOT);

  //? Botao solto zera a contagem
  if (estadoBotaoBoot == HIGH)
  {
    tempoInicioAperto_ms = 0;
    return;
  }

  if (tempoInicioAperto_ms == 0)
  {
    tempoInicioAperto_ms = millis();
  }

  //? Ainda nao deu o tempo necessario para executar a acao
  uint32_t duracaoAperto = millis() - tempoInicioAperto_ms;

  if (duracaoAperto < TEMPO_BOTAO_ABRIR_PORTAL_MS)
  {
    return;
  }

  //? Portal ja esta aberto
  if (conectividade.portalAtivo())
  {
    return;
  }

  conectividade.iniciarPortalConfiguracao(NOME_PORTAL, SENHA_PORTAL, TEMPO_PORTAL_SEG);
}
