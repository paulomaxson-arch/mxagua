// COPIA SEM SENHAS, so para consulta. NAO grave na placa: ela ficaria sem Wi-Fi.
#error "COPIA SEM SENHAS: nao grave na placa. Use o arquivo COMPLETO, enviado na conversa. Se ja preencheu tudo, apague esta linha."
/*
  MX Água — Moedeiro + Pix na mesma ESP32 (substitui o Sonoff)
  ----------------------------------------------------------------
  - Conta os pulsos do moedeiro (fio BRANCO / COIN) — cada pulso = R$ 0,25
  - Recebe o Pix pelo QR estático do Mercado Pago (Orders API)
  - A ESP32 segura o relé pelo tempo certo, fechando a bobina da contatora 220 V

  NOVO: PÁGINA DE CONFIGURAÇÃO PELO CELULAR (sem levar a placa no computador)
  - Conecte o celular no MESMO Wi-Fi da máquina e abra:  http://mxagua.local
    (se não abrir, use o IP que aparece no Monitor Serial ou no app do roteador)
  - Usuário: admin   Senha: a de SENHA_PAGINA abaixo
  - Na página você muda: tempo do garrafão, valor do Pix, modo proporcional,
    espera depois da última moeda, e tem botão de teste para liberar água.
  - Tudo fica salvo na placa, mesmo se faltar energia.
  - Também dá para atualizar o código pela página (Atualizar firmware):
    no Arduino IDE use Sketch > Exportar binário compilado e envie o arquivo .bin.

  BOTÃO MANUAL (PINO_BOTAO = pino 8)
  - Um toque liga a água, outro toque desliga. Sem moeda, sem Pix.
  - Desliga sozinho no tempo de um garrafão cheio (o mesmo ajustado na página).
  - Cada liberação manual vai para a planilha como "manual", com o tempo real.
  - Ligação: um fio do botão no PINO_BOTAO, o outro no GND.
  - Valor quebrado (ex.: R$ 1,00): sai sozinho 30 s depois da última moeda.

  NOVO: PROTEÇÃO CONTRA TRAVAMENTO E AVISO SEM INTERNET
  - Watchdog: se o programa travar por 30 s, a placa reinicia sozinha.
  - Vigia das tarefas: se a parte do Pix, do Blynk ou dos relatórios parar de
    responder por alguns minutos, ou se o Wi-Fi ficar 10 min fora, a placa
    reinicia — mas NUNCA no meio de uma liberação de água.
  - Reinício preventivo uma vez por dia (padrão 4h da manhã, sem cliente).
  - Avisos no celular pelo Blynk: "MX Agua ficou offline" (aviso do próprio
    Blynk quando a placa some), "voltou a internet" (dizendo quanto tempo ficou
    fora) e "reiniciou" (dizendo o motivo: falta de energia, travamento etc.).

  NOVO: LÂMPADA DO POSTE
  - Segundo módulo relé no PINO_LAMPADA. Liga e desliga pelo app Blynk ou pela
    página local, e tem modo automático por horário (ex.: acende 18h, apaga 6h).
  - Se você ligar/desligar na mão, vale até o próximo horário programado.
  - SENSOR DE PRESENÇA: a partir da "hora do sensor" (ex.: 23h) até a hora de
    apagar (ex.: 6h), a lâmpada fica apagada e só acende quando o sensor vê
    alguém, ficando acesa alguns minutos (ex.: 3 min) depois do último movimento.
    Exemplo: 18h às 23h acesa direto; 23h às 6h só com presença; 6h apaga.
  - Sensor PIR HC-SR501: VCC no 12 V (ele aceita 4,5 a 20 V), GND no GND,
    OUT no PINO_SENSOR. Para uso ao tempo, use um sensor PIR próprio para área
    externa ou proteja o HC-SR501 dentro de uma caixinha com a lente para fora.

  NOVO: CAMPAINHA
  - Botão do lado de fora: o cliente aperta e chega notificação no celular
    (app Blynk) e a Alexa avisa em voz alta (pelo serviço Voice Monkey).
  - Ligação: um fio do botão no PINO_CAMPAINHA, o outro no GND. Só isso.
  - Para não virar brincadeira, só avisa de novo depois de 20 segundos.

  NOVO: PAINEL DE RELATÓRIOS (de qualquer lugar)
  - Cada venda (moeda, Pix ou liberação pelo app) é enviada para uma planilha
    Google com data, hora, tipo, valor e tempo de água.
  - O painel (arquivo painel_mxagua_apps_script.gs) mostra tudo num link que
    abre no celular: hoje, semana, mês, moeda x Pix, gráfico e lista de vendas.
  - Se a internet cair, as vendas ficam guardadas na placa e são enviadas depois.

  NOVO: ACESSO DE QUALQUER LUGAR PELO APP BLYNK (celular, 4G, viajando)
  - Botão "Liberar garrafão", botão "Parar água", ajuste do tempo, do valor
    do Pix e do modo proporcional, e um painel com o status da máquina.
  - Veja o passo a passo de configuração do Blynk no fim deste arquivo.

  Bibliotecas (Gerenciador de Bibliotecas do Arduino IDE):
  - ArduinoJson
  - Blynk  (de Volodymyr Shymanskyy)
  Placa: "ESP32 Dev Module" (ESP32 comum)  ou  "ESP32S3 Dev Module" (ESP32-S3).
  TROCAR PARA A ESP32-S3: é o MESMO código. No Arduino IDE só escolha a placa
  "ESP32S3 Dev Module", Flash Size 16MB, PSRAM "OPI PSRAM" (placa N16R8), e grave. Os pinos mudam sozinhos:
  relé no GPIO 4 e moedeiro no GPIO 5. Depois ajuste tempo e valor pela página.

  ATENÇÃO: ainda não testado na bancada. Teste com uma lâmpada no lugar
  da contatora antes de ligar na máquina.
*/

// ---- Blynk: copie estas 3 linhas do console do Blynk (Device Info) ----
#define BLYNK_TEMPLATE_ID   "TMPL2WBnk1mgh"
#define BLYNK_TEMPLATE_NAME "MX Agua"
#define BLYNK_AUTH_TOKEN    "SEU_TOKEN_BLYNK"
#define BLYNK_PRINT Serial

#include <WiFi.h>
#include <BlynkSimpleEsp32.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <Update.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include <hal/gpio_ll.h>
#include <esp_task_wdt.h>
#include <mbedtls/md5.h>

struct Foto { uint8_t* dados = nullptr; int tam = 0; void soltar() { free(dados); dados = nullptr; tam = 0; } };   // foto da câmera na memória

// ======================= CONFIGURAÇÕES FIXAS =======================

const char* WIFI_SSID  = "SEU_WIFI";
const char* WIFI_SENHA = "SUA_SENHA_WIFI";

const char* MP_ACCESS_TOKEN    = "SEU_ACCESS_TOKEN_MERCADO_PAGO";
const char* MP_EXTERNAL_POS_ID = "MXAGUA001CX02";

const char* SENHA_PAGINA = "troque_esta_senha";   // troque por uma senha sua

// Campainha na Alexa: cole aqui o link de anúncio gerado no site do Voice Monkey
// (deixe vazio "" se ainda não configurou a Alexa)
const char* URL_ALEXA = "";
const unsigned long INTERVALO_CAMPAINHA_MS = 20000;

// Painel de relatórios (Google Apps Script) — veja o passo a passo no arquivo .gs
const char* URL_RELATORIO   = "SUA_URL_DO_APPS_SCRIPT";
const char* CHAVE_RELATORIO = "SUA_CHAVE_RELATORIO";  // a mesma CHAVE_MAQUINA do arquivo .gs

// Foto da câmera a cada venda (DVR Hikvision na mesma rede)
// No DVR: Configuração > Sistema > Segurança > Autenticação web = "digest/basic".
// Crie no DVR um usuário só de visualização e coloque aqui. Deixe DVR_USUARIO vazio "" para desligar.
const char* DVR_IP      = "IP_DO_DVR";
const int   DVR_CANAL   = 2;              // câmera "Moedeiro 2"
const char* DVR_USUARIO = "usuario_do_dvr";   // usuário do DVR (só visualização)
const char* DVR_SENHA   = "senha_do_dvr";                // coloque aqui a senha do usuario do DVR

// Os pinos se ajustam sozinhos conforme a placa escolhida no Arduino IDE.
// Na ESP32-S3 os pinos 26 a 37 são da memória interna e NÃO podem ser usados.
#if CONFIG_IDF_TARGET_ESP32S3
const int  PINO_RELE  = 4;           // ESP32-S3: relé no GPIO 4
const int  PINO_MOEDA = 5;           // ESP32-S3: fio branco do moedeiro no GPIO 5
const int  PINO_CAMPAINHA = 6;       // ESP32-S3: botão da campainha no GPIO 6
const int  PINO_LAMPADA   = 7;       // ESP32-S3: relé da lâmpada do poste no GPIO 7
const int  PINO_BOTAO     = 8;       // ESP32-S3: botão LIBERAR no GPIO 8
const int  PINO_SENSOR    = 18;      // ESP32-S3: saída OUT do sensor de presença no GPIO 18 (V12: pino 9 lia BAIXO sem fio)
#else
const int  PINO_RELE  = 26;          // ESP32 comum: relé no GPIO 26
const int  PINO_MOEDA = 14;          // ESP32 comum: fio branco do moedeiro no GPIO 14
const int  PINO_CAMPAINHA = 25;      // ESP32 comum: botão da campainha no GPIO 25
const int  PINO_LAMPADA   = 33;      // ESP32 comum: relé da lâmpada do poste no GPIO 33
const int  PINO_BOTAO     = 27;      // ESP32 comum: botão LIBERAR no GPIO 27
const int  PINO_SENSOR    = 32;      // ESP32 comum: saída OUT do sensor de presença no GPIO 32
#endif
// Botão manual (pino PINO_BOTAO): um toque liga a água, outro toque desliga.
// Se ninguém apertar de novo, desliga sozinho no tempo de um garrafão cheio
// (tempoGarrafaoMs, o mesmo ajustado na página).
const bool RELE_ATIVO_EM_LOW = true;      // módulos de relé azuis (2/4/8 canais) ligam com LOW;
                                          // se o relé funcionar ao contrário no teste, troque para false

// Proteção contra travamento
const int           WDT_SEGUNDOS          = 30;     // trava por 30 s = reinicia
const unsigned long TAREFA_TRAVADA_MS     = 180000; // tarefa sem responder por 3 min = reinicia
const unsigned long WIFI_FORA_REINICIA_MS = 600000; // Wi-Fi fora por 10 min = reinicia
const int           REINICIO_DIARIO_HORA  = 4;      // reinício preventivo às 4h (-1 = desliga)

const int           PULSOS_GARRAFAO       = 6;     // R$ 1,50 = 6 pulsos de R$ 0,25
const unsigned long FILTRO_PULSO_MS       = 20;
const unsigned long INTERVALO_CONSULTA_MS = 2000;
const unsigned long RENOVAR_PEDIDO_MS     = 90000000UL;  // 25 h: so se o reinicio das 4h nao acontecer
const unsigned long PIX_TROCA_PEDIDO_MS   = 60000;   // 1 min sem conseguir consultar o pedido = abre outro
const unsigned long PIX_REINICIA_MS       = 300000;  // 5 min sem conexão com o Mercado Pago = reinicia a placa
const unsigned long PIX_REINICIA_DE_NOVO_MS = 1800000; // se já reiniciou por isso e não resolveu, espera 30 min

// ============ CONFIGURAÇÕES QUE VOCÊ MUDA PELA PÁGINA ============
// (estes são só os valores iniciais; depois vale o que estiver salvo)
unsigned long tempoGarrafaoMs    = 45000;  // 45 s
bool          lampadaAuto        = true;   // acende e apaga sozinha pelo horário
int           lampadaHoraLiga    = 1080;   // acende às 18:00 (minutos do dia)
int           lampadaHoraDesliga = 360;    // apaga às 06:00
int           lampadaHoraSensor  = 1380;   // a partir das 23:00 só acende com presença (-1 = sem sensor)
int           sensorMinutos      = 3;      // minutos acesa depois do último movimento
float         valorPix           = 2.00;
bool          modoProporcional   = true;
unsigned long esperaFimMoedasMs  = 30000;   // libera sozinho 30 s após a última moeda
// =================================================================

portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
volatile int           pulsosMoeda   = 0;
volatile unsigned long ultimoPulsoMs = 0;
volatile int           pixPagos      = 0;
volatile bool          renovarPedido = false;   // valor do Pix mudou

// Comandos que chegam do app Blynk (executados no loop, com segurança)
volatile int           liberarRemoto = 0;
volatile bool          pararRemoto   = false;
volatile bool          salvarRemoto  = false;

// Campainha
volatile bool          campainhaCelular = false;
// Aviso de venda no celular (evento "venda" do Blynk)
volatile bool          avisoVenda = false;
char                   textoAvisoVenda[64] = "";
portMUX_TYPE           muxAviso = portMUX_INITIALIZER_UNLOCKED;
volatile bool          campainhaAlexa   = false;
unsigned long          ultimaCampainha  = 0;
unsigned long          botaoApertadoDesde = 0;

int           credito          = 0;
bool          liberando        = false;
unsigned long inicioLiberacao  = 0;
unsigned long duracaoLiberacao = 0;
bool          liberandoManual  = false;   // água ligada pelo botão do pino 8
unsigned long inicioManual     = 0;
unsigned long totalMoedasPulsos = 0;  // contador desde que ligou
unsigned long totalPix          = 0;

// ---------------- Registro de vendas ----------------
struct Venda {
  char     tipo;      // 'M' = moeda, 'P' = Pix, 'A' = liberado pelo app
  uint32_t centavos;
  uint32_t segundos;  // tempo de água liberado
  uint32_t quando;    // data/hora (epoch); 0 = sem relógio, usa a hora de chegada
};
QueueHandle_t filaVendas;

// Versão do programa (aparece na página, na seção Sistema)
const char* FIRMWARE_VERSAO = "26/12/2026 - V20 com avisos no celular, historico, pagina ao vivo, reinicio confirmado, foto leve, memoria extra, motivo da recusa e QR sem bola de neve, completo";

// Histórico curto de eventos (aparece na página, na seção Últimos eventos)
const int LOG_MAX = 12;
String logEventos[LOG_MAX];
int    logPos = 0;
void logar(const String& s) {          // só é chamada pelo loop principal
  logEventos[logPos] = String(millis() / 1000) + " s: " + s;
  logPos = (logPos + 1) % LOG_MAX;
}

// ---- Vendas guardadas na memória da placa: se ela reiniciar sem internet, não perde ----
uint32_t filaTail = 0, filaHead = 0;     // posições da fila (gravadas no flash)
uint32_t diaAtualTotal = 0;              // dia do ano dos totais de hoje
uint32_t moedasHojeC = 0, pixHojeC = 0;  // totais de hoje, em centavos

void filaGravar(const Venda& v) {
  Preferences p; p.begin("fila", false);
  char k[12]; snprintf(k, sizeof k, "v%lu", (unsigned long)filaHead);
  p.putBytes(k, &v, sizeof(Venda));
  filaHead++;
  p.putUInt("h", filaHead);
  p.end();
}

void filaApagar() {                      // chamada depois que a planilha confirmou
  Preferences p; p.begin("fila", false);
  char k[12]; snprintf(k, sizeof k, "v%lu", (unsigned long)filaTail);
  p.remove(k);
  filaTail++;
  p.putUInt("t", filaTail);
  p.end();
}

void contarDia(char tipo, uint32_t centavos) {
  struct tm t;
  int dia = getLocalTime(&t, 10) ? t.tm_yday : -1;
  if (dia >= 0 && (uint32_t)dia != diaAtualTotal) { diaAtualTotal = dia; moedasHojeC = 0; pixHojeC = 0; }
  if (tipo == 'M') moedasHojeC += centavos;
  else if (tipo == 'P') pixHojeC += centavos;
  Preferences p; p.begin("dia", false);
  p.putUInt("dia", diaAtualTotal); p.putUInt("m", moedasHojeC); p.putUInt("p", pixHojeC);
  p.end();
}

Preferences memPix;
Preferences memConfig;
WebServer servidor(80);

// ---------------- Configurações salvas ----------------
void carregarConfig() {
  memConfig.begin("config", false);
  tempoGarrafaoMs   = memConfig.getULong("tempo", tempoGarrafaoMs);
  valorPix          = memConfig.getFloat("pix", valorPix);
  modoProporcional  = memConfig.getBool("prop", modoProporcional);
  esperaFimMoedasMs = memConfig.getULong("espera", esperaFimMoedasMs);
  lampadaAuto        = memConfig.getBool("lauto", lampadaAuto);
  lampadaHoraLiga    = memConfig.getInt("llm", lampadaHoraLiga);
  lampadaHoraDesliga = memConfig.getInt("dlm", lampadaHoraDesliga);
  lampadaHoraSensor  = memConfig.getInt("slm", lampadaHoraSensor);
  sensorMinutos      = memConfig.getInt("smin", sensorMinutos);
}

void salvarConfig() {
  memConfig.putULong("tempo", tempoGarrafaoMs);
  memConfig.putFloat("pix", valorPix);
  memConfig.putBool("prop", modoProporcional);
  memConfig.putULong("espera", esperaFimMoedasMs);
  memConfig.putBool("lauto", lampadaAuto);
  memConfig.putInt("llm", lampadaHoraLiga);
  memConfig.putInt("dlm", lampadaHoraDesliga);
  memConfig.putInt("slm", lampadaHoraSensor);
  memConfig.putInt("smin", sensorMinutos);
}

String valorPixTexto() {
  char b[12];
  snprintf(b, sizeof(b), "%.2f", valorPix);
  return String(b);
}

// ---------------- Vigia (watchdog) ----------------
volatile unsigned long batimentoPix = 0, batimentoBlynk = 0, batimentoRelatorio = 0;
volatile bool atualizandoFirmware = false;
volatile unsigned long gravacaoMs = 0;         // último pedaço recebido da gravação pela página
volatile unsigned long pixFalhandoDesde = 0;   // 0 = Pix funcionando; senão, desde quando está falhando
volatile int  pixCodigoFalha = 0;              // código da última falha (negativo = nem conectou)
const char* MOTIVO_PIX = "Pix sem conexao com o Mercado Pago";
String motivoReinicio = "";          // enviado ao Blynk depois que reinicia
volatile bool avisarReinicio = false;
// Quando alguém está com a página do app aberta, a placa avisa sensor, botão e campainha na hora.
// Sem ninguém olhando ela não avisa cada movimento, para não gastar as mensagens do plano do Blynk.
volatile unsigned long assistindoMs = 0;
volatile unsigned long presencaMs = 0;       // último movimento visto pelo sensor (0 = nenhum)
volatile bool mandarAgora = false;
volatile bool pedirHistorico = false, testarAviso = false, salvarHoras = false;
volatile int  horasSemVenda = 6;               // avisa depois de tantas horas sem vender (0 = não avisa); muda na página
volatile uint32_t ultimaVendaEm = 0;           // hora da venda que acabou de sair (0 = nenhuma nova)
volatile unsigned long reinicioPedidoMs = 0;   // V20: pedido de reinício feito pelo app (0 = nenhum)
volatile char reinicioResposta = 0;            // o que responder à página: k = vou reiniciar, a = água saindo, c = crédito de moeda, f = gravando programa, r = relógio diferente

void reiniciarPor(const char* motivo) {
  Serial.printf("REINICIANDO: %s\n", motivo);
  Preferences m; m.begin("vigia", false); m.putString("motivo", motivo); m.end();
  delay(200);
  ESP.restart();
}

String textoMotivoBoot() {
  Preferences m; m.begin("vigia", false);
  String salvo = m.getString("motivo", "");
  m.putString("motivo", "");
  m.end();
  if (salvo.length()) return salvo;
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON:  return "voltou a energia";
    case ESP_RST_BROWNOUT: return "queda de tensao na fonte";
    case ESP_RST_TASK_WDT:
    case ESP_RST_INT_WDT:
    case ESP_RST_WDT:      return "travou e o watchdog reiniciou";
    case ESP_RST_PANIC:    return "erro no programa (reinicio automatico)";
    case ESP_RST_SW:       return "reinicio pelo programa";
    default:               return "motivo desconhecido";
  }
}

void iniciarWatchdog() {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  esp_task_wdt_config_t cfg = { .timeout_ms = (uint32_t)WDT_SEGUNDOS * 1000, .idle_core_mask = 0, .trigger_panic = true };
  if (esp_task_wdt_init(&cfg) == ESP_ERR_INVALID_STATE) esp_task_wdt_reconfigure(&cfg);
#else
  esp_task_wdt_init(WDT_SEGUNDOS, true);
#endif
  esp_task_wdt_add(NULL);   // vigia o loop principal (moedas, relé, tempo da água)
}

// Reinício pedido pela página. O loop principal reinicia 3 s depois do pedido (dá tempo de responder);
// se ele não reiniciar em 15 s, a tarefa do Blynk reinicia no lugar dele. Nunca no meio de uma venda.
// Se a gravação pela página parar no meio, depois de 1 min sem receber nada ela deixa de impedir o reinício
bool gravandoAgora() { return atualizandoFirmware && millis() - gravacaoMs < 60000UL; }
char impedeReinicio() { return gravandoAgora() ? 'f' : liberando ? 'a' : credito > 0 ? 'c' : 0; }
void cuidarReinicio(unsigned long espera) {
  unsigned long pedido = reinicioPedidoMs;
  if (pedido == 0) return;
  unsigned long faz = millis() - pedido;
  if (faz > 0x7FFFFFFFUL || faz < espera) return;          // o outro núcleo pode ter anotado agora mesmo
  if (faz > 300000UL) { reinicioPedidoMs = 0; return; }    // esperou a venda por 5 min: desiste
  if (impedeReinicio()) return;
  reinicioPedidoMs = 0;
  reiniciarPor("reinicio pelo aplicativo");
}

void vigiar() {
  esp_task_wdt_reset();
  cuidarReinicio(3000);
  static unsigned long ultimaVez = 0, wifiCaiuEm = 0;
  if (millis() - ultimaVez < 10000) return;
  ultimaVez = millis();
  if (liberando || gravandoAgora() || credito > 0) return;   // nunca no meio de uma venda

  bool wifiOk = WiFi.status() == WL_CONNECTED;
  if (!wifiOk) {
    if (wifiCaiuEm == 0) wifiCaiuEm = millis();
    if (millis() - wifiCaiuEm > WIFI_FORA_REINICIA_MS) reiniciarPor("Wi-Fi ficou 10 min fora");
    return;                                  // sem Wi-Fi, as tarefas de internet esperam: normal
  }
  wifiCaiuEm = 0;
  unsigned long agora = millis();
  if (agora - batimentoPix > TAREFA_TRAVADA_MS)       reiniciarPor("tarefa do Pix travou");
  if (agora - batimentoBlynk > TAREFA_TRAVADA_MS)     reiniciarPor("tarefa do Blynk travou");
  if (agora - batimentoRelatorio > TAREFA_TRAVADA_MS) reiniciarPor("tarefa dos relatorios travou");

  // Só reinicia quando nem conecta (código negativo). Erro de token ou do Mercado Pago não se resolve reiniciando.
  unsigned long pixDesde = pixFalhandoDesde;
  unsigned long limitePix = motivoReinicio == MOTIVO_PIX ? PIX_REINICIA_DE_NOVO_MS : PIX_REINICIA_MS;
  if (pixDesde != 0 && pixCodigoFalha < 0 && millis() - pixDesde > limitePix) reiniciarPor(MOTIVO_PIX);

  if (REINICIO_DIARIO_HORA >= 0 && millis() > 3600000UL) {   // ligada há mais de 1 h
    struct tm t;
    if (getLocalTime(&t, 10) && t.tm_hour == REINICIO_DIARIO_HORA && t.tm_min < 5)
      reiniciarPor("reinicio preventivo diario");
  }
}

// ---------------- Relé ----------------
void releLigar()    { digitalWrite(PINO_RELE, RELE_ATIVO_EM_LOW ? LOW : HIGH); }
void releDesligar() { digitalWrite(PINO_RELE, RELE_ATIVO_EM_LOW ? HIGH : LOW); }

void adicionarTempo(unsigned long ms) {
  if (!liberando) {
    liberando = true;
    inicioLiberacao = millis();
    duracaoLiberacao = ms;
    releLigar();
  } else {
    duracaoLiberacao += ms;
  }
  Serial.printf("Liberando agua: +%lu ms (total %lu ms)\n", ms, duracaoLiberacao);
}

void registrarVenda(char tipo, uint32_t centavos, unsigned long ms) {
  Venda v;
  v.tipo = tipo;
  v.centavos = centavos;
  v.segundos = (ms + 500) / 1000;
  time_t agora = time(nullptr);
  v.quando = agora > 1700000000 ? (uint32_t)agora : 0;
  if (xQueueSend(filaVendas, &v, 0) != pdTRUE) Serial.println("Fila de vendas cheia!");
  filaGravar(v);
  if ((tipo == 'M' || tipo == 'P') && v.quando) ultimaVendaEm = v.quando;
  contarDia(tipo, centavos);
  // monta o aviso: "Agua saiu: Moedas R$ 1,50" (o Blynk já mostra a hora)
  char txt[64];
  if (tipo == 'A') snprintf(txt, sizeof(txt), "Agua liberada pelo app (%lu s)", (unsigned long)v.segundos);
  else if (tipo == 'L') snprintf(txt, sizeof(txt), "Agua manual pelo botao (%lu s)", (unsigned long)v.segundos);
  else snprintf(txt, sizeof(txt), "Agua saiu: %s R$ %lu,%02lu", tipo == 'P' ? "Pix" : "Moedas",
                (unsigned long)(centavos / 100), (unsigned long)(centavos % 100));
  portENTER_CRITICAL(&muxAviso);
  strncpy(textoAvisoVenda, txt, sizeof(textoAvisoVenda) - 1);
  avisoVenda = true;
  portEXIT_CRITICAL(&muxAviso);
  logar(String("Venda: ") + txt);
}

// Registra o fim de uma liberação manual (pelo botão), com o tempo real de água
void encerrarManual() {
  if (!liberandoManual) return;
  liberandoManual = false;
  registrarVenda('L', 0, millis() - inicioManual);
}

// ---- Foto do DVR (autenticação digest, como o Hikvision usa) ----
static String md5Hex(const String& txt) {
  unsigned char r[16];
  mbedtls_md5((const unsigned char*)txt.c_str(), txt.length(), r);
  String out; char b[3];
  for (int i = 0; i < 16; i++) { sprintf(b, "%02x", r[i]); out += b; }
  return out;
}
// Pega o valor de key="..." (ou key=valor) de um cabeçalho WWW-Authenticate
static String paramDigest(const String& h, const String& key) {
  int i = h.indexOf(key + "=");
  if (i < 0) return "";
  i += key.length() + 1;
  if (h.charAt(i) == '"') { i++; int j = h.indexOf('"', i); return j < 0 ? "" : h.substring(i, j); }
  int j = h.indexOf(',', i);
  return j < 0 ? h.substring(i) : h.substring(i, j);
}

// A foto fica na memória uma vez só, do jeito que veio do DVR. Ela vira texto (base64) aos pedaços, na hora do envio.
// Antes havia até 3 cópias ao mesmo tempo (mais de 150 KB) e faltava memória para a conexão do Pix.
const uint32_t FOTO_SOBRA = 90000;           // memória que tem de sobrar livre com a foto carregada; se não sobrar, a venda vai sem foto

class CorpoComFoto : public Stream {         // começo do JSON + foto em base64 + fim do JSON
  const String& ini; const uint8_t* f; int n; const char* fim = "\"}"; int pos = 0;
  int nB64() const { return (n + 2) / 3 * 4; }
  char letra(int i) const {
    static const char T[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    int g = i / 4 * 3, k = i % 4;
    if (g + k > n) return '=';               // enchimento do fim
    uint32_t v = (uint32_t)f[g] << 16 | (g + 1 < n ? f[g + 1] << 8 : 0) | (g + 2 < n ? f[g + 2] : 0);
    return T[v >> (18 - 6 * k) & 63];
  }
public:
  CorpoComFoto(const String& i, const uint8_t* dados, int tam) : ini(i), f(dados), n(tam) {}
  int total() const { return ini.length() + nB64() + 2; }
  int available() override { return total() - pos; }
  int peek() override {
    int i = pos, a = ini.length(), b = nB64();
    return i < a ? (uint8_t)ini[i] : i < a + b ? letra(i - a) : i < total() ? fim[i - a - b] : -1;
  }
  int read() override { int c = peek(); if (c >= 0) pos++; return c; }
  size_t readBytes(char* b, size_t q) override { size_t k = 0; while (k < q && pos < total()) b[k++] = read(); return k; }
  size_t write(uint8_t) override { return 0; }
};

// Pede uma foto ao DVR; vazia se falhar.
// Tenta a imagem pequena (canal x02) e, se falhar, a principal (canal x01).
String fotoErro = "nenhuma venda ainda";   // aparece na página mxagua.local
static Foto fotoDoCanal(const String& sufixo) {
  String uri = String("/ISAPI/Streaming/channels/") + String(DVR_CANAL) + sufixo + "/picture";
  String url = String("http://") + DVR_IP + uri;
  WiFiClient c; HTTPClient h; h.setTimeout(8000);
  const char* hdrs[] = {"WWW-Authenticate"};
  h.collectHeaders(hdrs, 1);
  if (!h.begin(c, url)) { fotoErro = "nao conectou no DVR"; return Foto(); }
  int cod = h.GET();
  if (cod == 401) {
    String wa = h.header("WWW-Authenticate");
    h.end();
    String realm = paramDigest(wa, "realm"), nonce = paramDigest(wa, "nonce");
    String qop = paramDigest(wa, "qop"), opaque = paramDigest(wa, "opaque");
    if (qop.indexOf("auth") >= 0) qop = "auth"; else qop = "";
    String cnonce = String((unsigned long)esp_random(), HEX);
    String nc = "00000001";
    String ha1 = md5Hex(String(DVR_USUARIO) + ":" + realm + ":" + DVR_SENHA);
    String ha2 = md5Hex(String("GET:") + uri);
    String resp = qop.length()
      ? md5Hex(ha1 + ":" + nonce + ":" + nc + ":" + cnonce + ":auth:" + ha2)
      : md5Hex(ha1 + ":" + nonce + ":" + ha2);
    String autz = String("Digest username=\"") + DVR_USUARIO + "\", realm=\"" + realm +
                  "\", nonce=\"" + nonce + "\", uri=\"" + uri + "\", algorithm=MD5, response=\"" + resp + "\"";
    if (opaque.length()) autz += ", opaque=\"" + opaque + "\"";
    if (qop.length()) autz += ", qop=auth, nc=" + nc + ", cnonce=\"" + cnonce + "\"";
    h.begin(c, url);
    h.addHeader("Authorization", autz);
    cod = h.GET();
  }
  if (cod != 200) {
    fotoErro = "DVR respondeu " + String(cod) + " no canal " + String(DVR_CANAL) + sufixo + (cod == 401 ? " (usuario/senha)" : (cod < 0 ? " (sem rede ate o DVR)" : ""));
    Serial.println("Foto: " + fotoErro); h.end(); return Foto();
  }
  const int MAXF = 60000;
  int len = h.getSize();                     // -1 quando o DVR nao informa o tamanho
  if (len > MAXF) { fotoErro = "foto grande demais (" + String(len) + " bytes)"; h.end(); return Foto(); }
  int cap = len > 0 ? len : MAXF;
  if (!psramFound() && ESP.getFreeHeap() < cap + FOTO_SOBRA) {   // com a memória extra ligada a foto vai para ela
    fotoErro = "pouca memoria, venda enviada sem foto"; h.end(); return Foto(); }
  uint8_t* buf = (uint8_t*)malloc(cap);
  if (!buf) { fotoErro = "sem memoria para a foto"; h.end(); return Foto(); }
  WiFiClient* st = h.getStreamPtr(); int lidos = 0; unsigned long t0 = millis();
  while (lidos < cap && millis() - t0 < 8000) {
    int n = st->read(buf + lidos, cap - lidos);
    if (n > 0) { lidos += n; t0 = millis(); }
    else if (len < 0 && !st->connected() && !st->available()) break;
    else delay(5);
  }
  h.end();
  bool ok = len > 0 ? (lidos == len) : (lidos > 1000 && lidos < cap);
  if (!ok) { free(buf); buf = nullptr; }
  else if (lidos < cap) { uint8_t* menor = (uint8_t*)realloc(buf, lidos); if (menor) buf = menor; }
  fotoErro = ok ? "ok, " + String(lidos) + " bytes (canal " + String(DVR_CANAL) + sufixo + ")" : "foto incompleta (" + String(lidos) + " bytes)";
  Serial.println("Foto: " + fotoErro);
  Foto foto; foto.dados = buf; foto.tam = ok ? lidos : 0;
  return foto;
}
Foto fotoCamera() {
  if (!strlen(DVR_USUARIO)) { fotoErro = "DVR desligado no codigo"; return Foto(); }
  Foto f = fotoDoCanal("02");
  if (!f.tam) f = fotoDoCanal("01");
  return f;
}

// Envia as vendas para a planilha; se falhar, tenta de novo sem perder nada
void tarefaRelatorio(void*) {
  Venda v;
  for (;;) {
    batimentoRelatorio = millis();
    if (campainhaAlexa && WiFi.status() == WL_CONNECTED) {
      campainhaAlexa = false;
      if (strlen(URL_ALEXA) > 0) {
        WiFiClientSecure c; c.setInsecure();
        HTTPClient h; h.setTimeout(10000);
        h.begin(c, URL_ALEXA);
        int cod = h.GET();
        h.end();
        Serial.printf("Campainha na Alexa: %d\n", cod);
      }
    }
    if (xQueuePeek(filaVendas, &v, pdMS_TO_TICKS(300)) != pdTRUE) continue;
    if (WiFi.status() != WL_CONNECTED) { vTaskDelay(pdMS_TO_TICKS(5000)); continue; }

    static bool semFoto = false;               // o envio com foto falhou: a próxima tentativa vai sem ela
    Foto foto; if (!semFoto) foto = fotoCamera();
    WiFiClientSecure cliente; cliente.setInsecure();
    HTTPClient http; http.setTimeout(20000);
    http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
    http.begin(cliente, URL_RELATORIO);
    http.addHeader("Content-Type", "application/json");

    JsonDocument d;
    d["chave"]    = CHAVE_RELATORIO;
    d["tipo"]     = v.tipo == 'M' ? "moeda" : (v.tipo == 'P' ? "pix" : (v.tipo == 'L' ? "manual" : "app"));
    d["valor"]    = v.centavos / 100.0;
    d["segundos"] = v.segundos;
    d["quando"]   = v.quando;
    String corpo; serializeJson(d, corpo);
    int codigo;
    if (foto.tam) {
      corpo.remove(corpo.length() - 1); corpo += ",\"foto\":\"";
      CorpoComFoto envio(corpo, foto.dados, foto.tam);
      codigo = http.sendRequest("POST", &envio, envio.total());
    } else codigo = http.POST(corpo);
    semFoto = foto.tam > 0 && codigo != 200 && codigo != 302;
    foto.soltar();
    http.end();
    // O Google responde 302 depois de gravar: também conta como sucesso
    if (codigo == 200 || codigo == 302) {
      xQueueReceive(filaVendas, &v, 0);
      filaApagar();
      Serial.println("Venda enviada ao painel.");
    } else {
      Serial.printf("Falha ao enviar venda (%d), tento de novo.\n", codigo);
      vTaskDelay(pdMS_TO_TICKS(15000));
    }
  }
}

// ---------------- Lâmpada do poste ----------------
bool lampadaLigada = false;
int  lampadaUltimoAuto = -1;          // último estado pedido pelo horário
volatile int  lampadaPedido = -1;     // -1 nada, 0 desligar, 1 ligar (vem do app/página)
volatile bool lampadaMudou  = false;  // avisa o Blynk para atualizar o botão

void lampadaSet(bool ligar) {
  lampadaLigada = ligar;
  digitalWrite(PINO_LAMPADA, (ligar != RELE_ATIVO_EM_LOW) ? HIGH : LOW);
  lampadaMudou = true;
  Serial.println(ligar ? "Lampada LIGADA" : "Lampada DESLIGADA");
  logar(ligar ? "Lampada ligada" : "Lampada desligada");
}

// Lê "HH:MM" do formulário; devolve minutos do dia ou -2 se inválido
int parseHM(String s) {
  int c = s.indexOf(':');
  if (c < 1) return -2;
  int h = s.substring(0, c).toInt(), m = s.substring(c + 1).toInt();
  if (h < 0 || h > 23 || m < 0 || m > 59) return -2;
  return h * 60 + m;
}

// Minutos do dia para texto "HH:MM"
String hm(int min) {
  char b[6];
  snprintf(b, sizeof b, "%02d:%02d", min / 60, min % 60);
  return String(b);
}

// h está dentro do intervalo [de, ate)? (funciona passando da meia-noite)
bool dentro(int h, int de, int ate) {
  if (de == ate) return false;
  if (de < ate) return h >= de && h < ate;
  return h >= de || h < ate;
}

// Fase da noite pelo horário: -1 sem relógio, 0 dia (apagada),
// 1 acesa direto, 2 só com sensor de presença
int faseLampada() {
  struct tm t;
  if (!getLocalTime(&t, 10)) return -1;
  int h = t.tm_hour * 60 + t.tm_min;
  if (!dentro(h, lampadaHoraLiga, lampadaHoraDesliga)) return 0;
  bool usaSensor = lampadaHoraSensor >= 0 && lampadaHoraSensor <= 1439 &&
                   dentro(lampadaHoraSensor, lampadaHoraLiga, lampadaHoraDesliga);
  if (usaSensor && dentro(h, lampadaHoraSensor, lampadaHoraDesliga)) return 2;
  return 1;
}

bool          acesaPeloSensor = false;
unsigned long ultimoMovimento = 0;

void cuidarLampada() {
  if (digitalRead(PINO_SENSOR) == LOW) presencaMs = max(1UL, millis());   // o Pix não troca o pedido com cliente na frente
  if (lampadaPedido >= 0) { lampadaSet(lampadaPedido == 1); lampadaPedido = -1; acesaPeloSensor = false; }

  int fase = lampadaAuto ? faseLampada() : -1;

  // Sensor de presença (checa sempre, é rápido)
  if (fase == 2 && digitalRead(PINO_SENSOR) == LOW) {   // sensor NPN: sinal baixo = alguém na frente
    ultimoMovimento = millis();
    if (!lampadaLigada) { lampadaSet(true); acesaPeloSensor = true; Serial.println("Presenca detectada"); }
  }
  if (acesaPeloSensor && lampadaLigada &&
      millis() - ultimoMovimento > (unsigned long)sensorMinutos * 60000UL) {
    lampadaSet(false);
    acesaPeloSensor = false;
  }

  // Mudanças de horário (só age quando a fase MUDA; comando manual vale até a próxima)
  static unsigned long ultimaChecagem = 0;
  if (millis() - ultimaChecagem < 5000) return;
  ultimaChecagem = millis();
  if (!lampadaAuto) { lampadaUltimoAuto = -1; return; }
  if (fase >= 0 && fase != lampadaUltimoAuto) {
    lampadaUltimoAuto = fase;
    acesaPeloSensor = false;
    if (fase == 1 && !lampadaLigada) lampadaSet(true);
    if ((fase == 0 || fase == 2) && lampadaLigada) lampadaSet(false);
  }
}

// ---------------- Moedeiro ----------------
void IRAM_ATTR isrMoeda() {
  unsigned long agora = millis();
  portENTER_CRITICAL_ISR(&mux);
  static unsigned long quedaMs = 0; bool baixo = gpio_ll_get_level(&GPIO, (gpio_num_t)PINO_MOEDA) == 0; unsigned long larg = (!baixo && quedaMs) ? agora - quedaMs : 0; quedaMs = baixo ? agora : 0; if (!baixo && larg >= 8 && agora > 3000 && agora - ultimoPulsoMs > FILTRO_PULSO_MS) {
    pulsosMoeda++;
    ultimoPulsoMs = agora;
  }
  portEXIT_CRITICAL_ISR(&mux);
}

// ---------------- Mercado Pago ----------------
String gerarChave() {
  char buf[40];
  snprintf(buf, sizeof(buf), "mxagua-%08lx-%08lx", (unsigned long)esp_random(), millis());
  return String(buf);
}

volatile int pixUltimoCodigo = 0;
char pixUltimaResposta[220] = "";   // começo da resposta de erro do Mercado Pago (aparece na página)
char pixPedidoAtual[48]   = "";     // V11: id do pedido Pix aberto agora
char pixStatusAtual[24]   = "";     // V11: status do pedido na última consulta
char pixUltimaRecusa[540] = "";     // V18: o que o Mercado Pago respondeu na última recusa de cancelamento
char pixPagamento[120] = "";         // V18: situação do pedido e do pagamento na última consulta
char pixMotivoRecusa[30] = "";      // V18: só o código dela (ex.: instore_order_locked_error)
char pixUltimaConsulta[260] = "";   // V11: resposta crua (começo) da última consulta ao pedido
volatile unsigned long pixUltimaConsultaMs = 0;

bool usarValidadeLonga = true;   // se o Mercado Pago recusar, desliga sozinho e segue com o padrão

String criarOrder() {
  String valor = valorPixTexto();
  WiFiClientSecure cliente; cliente.setInsecure(); cliente.setHandshakeTimeout(15);
  HTTPClient http; http.setConnectTimeout(10000); http.setTimeout(10000);
  http.begin(cliente, "https://api.mercadopago.com/v1/orders");
  http.addHeader("Content-Type", "application/json");
  http.addHeader("Authorization", String("Bearer ") + MP_ACCESS_TOKEN);
  http.addHeader("X-Idempotency-Key", gerarChave());

  JsonDocument doc;
  doc["type"] = "qr";
  doc["total_amount"] = valor;
  doc["description"] = "Agua mineral - garrafao";
  doc["external_reference"] = gerarChave();
  doc["config"]["qr"]["external_pos_id"] = MP_EXTERNAL_POS_ID;
  doc["config"]["qr"]["mode"] = "static";
  if (usarValidadeLonga) doc["expiration_time"] = "PT3000H";   // vale 125 dias. Com 15 min, cada pedido vencido esvaziava o QR e deixava outro para vencer depois
  doc["transactions"]["payments"][0]["amount"] = valor;
  JsonObject item = doc["items"].add<JsonObject>();
  item["title"] = "Agua garrafao";
  item["unit_price"] = valor;
  item["quantity"] = 1;
  item["unit_measure"] = "unit";

  String corpo; serializeJson(doc, corpo);
  int codigo = http.POST(corpo);
  String resposta = http.getString();
  http.end();

  if (codigo == 200 || codigo == 201) {
    pixUltimoCodigo = codigo;
    JsonDocument r;
    if (deserializeJson(r, resposta) == DeserializationError::Ok) {
      String id = r["id"] | "";
      Serial.println("Pedido Pix aberto: " + id + " (R$ " + valor + ")");
      return id;
    }
  }
  Serial.printf("Erro ao criar pedido (%d): %s\n", codigo, resposta.c_str());
  if (codigo == 400 && usarValidadeLonga) {
    // Mercado Pago recusou a validade longa: tenta de novo na hora, sem ela (e a máquina troca aos 10 min)
    usarValidadeLonga = false;
    Serial.println("Validade longa recusada, usando o padrao do Mercado Pago.");
    String id = criarOrder();
    if (id == "") usarValidadeLonga = true;   // o erro não era a validade: volta a pedir a longa
    return id;
  }
  pixUltimoCodigo = codigo;   // aparece na página, no cartão Sistema
  snprintf(pixUltimaResposta, sizeof pixUltimaResposta, "%s", resposta.c_str());
  return "";
}

char pixConta[24] = "", pixCaixa[260] = "";   // V19: o que está no caixa (só leitura)
volatile int pixCaixaCodigo = 0; volatile unsigned long pixCaixaMs = 0;   // V20: última conferência do caixa
int lerCaixa() {                       // 200 = tem pedido no caixa, 404 = caixa vazio (o QR dá inválido)
  if (pixConta[0] == 0) return 0;
  WiFiClientSecure cliente; cliente.setInsecure(); cliente.setHandshakeTimeout(15);
  HTTPClient http; http.setConnectTimeout(10000); http.setTimeout(10000);
  http.begin(cliente, String("https://api.mercadopago.com/instore/qr/seller/collectors/") + pixConta + "/pos/" + MP_EXTERNAL_POS_ID + "/orders");
  http.addHeader("Authorization", String("Bearer ") + MP_ACCESS_TOKEN);
  int codigo = http.GET();
  String resposta = codigo > 0 ? http.getString() : String("");
  http.end();
  struct tm t; char q[12] = "";
  if (getLocalTime(&t, 10)) strftime(q, sizeof q, "%H:%M:%S", &t);
  snprintf(pixCaixa, sizeof pixCaixa, "%s HTTP %d: %.220s", q, codigo, resposta.c_str());
  pixCaixaCodigo = codigo; pixCaixaMs = millis();
  return codigo;
}

String consultarOrder(const String& id, bool principal = true) {
  WiFiClientSecure cliente; cliente.setInsecure(); cliente.setHandshakeTimeout(15);
  HTTPClient http; http.setConnectTimeout(10000); http.setTimeout(10000);
  http.begin(cliente, "https://api.mercadopago.com/v1/orders/" + id);
  http.addHeader("Authorization", String("Bearer ") + MP_ACCESS_TOKEN);
  int codigo = http.GET();
  String resposta = http.getString();
  http.end();
  if (principal) {
    snprintf(pixUltimaConsulta, sizeof pixUltimaConsulta, "HTTP %d: %s", codigo, resposta.c_str());
    pixUltimaConsultaMs = millis();
  }
  if (codigo == 200) {
    JsonDocument r;
    if (deserializeJson(r, resposta) == DeserializationError::Ok) {
      snprintf(pixPagamento, sizeof pixPagamento, "pedido %s/%s, pagamento %s/%s", r["status"] | "?", r["status_detail"] | "?",
               r["transactions"]["payments"][0]["status"] | "?", r["transactions"]["payments"][0]["status_detail"] | "?");
      snprintf(pixConta, sizeof pixConta, "%s", (const char*)(r["user_id"] | ""));
      return String(r["status"] | "");
    }
  }
  if (codigo == 404) return "expired";
  pixCodigoFalha = codigo;
  return "";
}

bool cancelarOrder(const String& id) {
  WiFiClientSecure cliente; cliente.setInsecure(); cliente.setHandshakeTimeout(15);
  HTTPClient http; http.setConnectTimeout(10000); http.setTimeout(10000);
  http.begin(cliente, "https://api.mercadopago.com/v1/orders/" + id + "/cancel");
  http.addHeader("Content-Type", "application/json");
  http.addHeader("Authorization", String("Bearer ") + MP_ACCESS_TOKEN);
  http.addHeader("X-Idempotency-Key", gerarChave());
  int codigo = http.POST("");
  String resposta = codigo > 0 ? http.getString() : String("");
  http.end();
  if (codigo != 200 && codigo != 201) {
    pixCodigoFalha = codigo;                 // guarda o motivo da recusa
    JsonDocument r;
    const char* motivo = "";
    if (deserializeJson(r, resposta) == DeserializationError::Ok) motivo = r["errors"][0]["code"] | "";
    snprintf(pixMotivoRecusa, sizeof pixMotivoRecusa, "%s", motivo);
    snprintf(pixUltimaRecusa, sizeof pixUltimaRecusa, "HTTP %d, pedido %s, placa ligada ha %lu s: %.300s", codigo, id.c_str(), millis() / 1000, resposta.c_str());
  }
  return codigo == 200 || codigo == 201;
}

// V15: últimos problemas (Pix e reinícios), do mais novo para o mais velho. Ficam salvos sem energia.
const int HIST_MAX = 6, HIST_TAM = 76;
char historico[HIST_MAX][HIST_TAM] = {};
volatile unsigned long historicoVersao = 0;   // muda quando entra um problema novo
volatile unsigned long pixPedidoAbertoMs = 0; // quando o pedido atual foi aberto
void guardarHistorico(const char* texto) {    // só é chamada pela tarefa do Pix
  memmove(historico[1], historico[0], (HIST_MAX - 1) * HIST_TAM);
  snprintf(historico[0], HIST_TAM, "%s", texto);
  for (char* c = historico[0]; *c; c++) if (*c == '|') *c = '/';
  memPix.putBytes("hist", historico, sizeof historico);
  historicoVersao = historicoVersao + 1;
}

// Último problema do Pix: aparece na página e fica salvo mesmo depois de desligar a máquina
char pixUltimoProblema[140] = "";
void anotarProblemaPix(const char* texto, int codigo) {   // só é chamada pela tarefa do Pix
  struct tm t; char quando[20] = "sem relogio";
  if (getLocalTime(&t, 10)) strftime(quando, sizeof quando, "%d/%m %H:%M", &t);
  snprintf(pixUltimoProblema, sizeof pixUltimoProblema, "%s - %s (codigo %d, memoria %lu KB)",
           quando, texto, codigo, (unsigned long)(ESP.getFreeHeap() / 1024));
  memPix.putString("problema", pixUltimoProblema);
  char curto[HIST_TAM];
  snprintf(curto, sizeof curto, "%s - %s (codigo %d)", quando, texto, codigo);
  static String ultimoTexto = ""; static unsigned long ultimoMs = 0;
  // o mesmo problema repetido entra no histórico só uma vez por hora (poupa a memória da placa)
  if (ultimoTexto != texto || millis() - ultimoMs > 3600000UL) { ultimoTexto = texto; ultimoMs = millis(); guardarHistorico(curto); }
  Serial.println(String("Pix: ") + pixUltimoProblema);
}

bool pedidoAcabou(const String& st) {
  return st == "expired" || st == "canceled" || st == "failed" || st == "refunded" || st == "charged_back";
}

// Pedidos anteriores, trocados sem cancelar: continuam sendo olhados,
// para o cliente que pagou um deles não ficar sem água.
const int MAX_ANTIGOS = 8;
String pedidosAntigos[MAX_ANTIGOS];
unsigned long antigoDesde[MAX_ANTIGOS];

void guardarAntigo(const String& id) {
  int k = -1;                            // lugar vago; se não houver, sai o mais antigo de todos
  for (int i = 0; i < MAX_ANTIGOS && k < 0; i++) if (pedidosAntigos[i] == "") k = i;
  if (k < 0) { k = 0; for (int i = 1; i < MAX_ANTIGOS; i++) if (millis() - antigoDesde[i] > millis() - antigoDesde[k]) k = i; }
  pedidosAntigos[k] = id; antigoDesde[k] = millis();
}

// V20: quantas vezes o QR foi reposto e quando (fica guardado mesmo se a máquina desligar)
const int REPO_MAX = 8, REPO_TAM = 48;
char reposicoes[REPO_MAX][REPO_TAM] = {};
volatile uint32_t repoTotal = 0, repoDesdeLigar = 0;
void anotarReposicao(const char* motivo) {   // só é chamada pela tarefa do Pix
  struct tm t; char q[20] = "sem relogio";
  if (getLocalTime(&t, 10)) strftime(q, sizeof q, "%d/%m %H:%M:%S", &t);
  memmove(reposicoes[1], reposicoes[0], (REPO_MAX - 1) * REPO_TAM);
  snprintf(reposicoes[0], REPO_TAM, "%s - %s", q, motivo);
  repoTotal = repoTotal + 1; repoDesdeLigar = repoDesdeLigar + 1;
  memPix.putBytes("repo", reposicoes, sizeof reposicoes);
  memPix.putUInt("repoN", repoTotal);
}
void carregarReposicoes() {
  repoTotal = memPix.getUInt("repoN", 0);
  if (memPix.getBytesLength("repo") == sizeof reposicoes) memPix.getBytes("repo", reposicoes, sizeof reposicoes);
  for (int i = 0; i < REPO_MAX; i++) reposicoes[i][REPO_TAM - 1] = 0;
}

// O QR fixo é do CAIXA, e o caixa guarda um pedido só. Quando um pedido antigo vence ou é cancelado, o
// Mercado Pago ESVAZIA o caixa, mesmo que já houvesse um pedido novo nele: o novo continua "created",
// mas o QR dá inválido e o cancelamento dele volta in_store_order_delete_error (repetido em caixas de
// teste em 26/12/2026). A V20 confere o próprio caixa e, se ele estiver vazio, abre outro pedido na hora.
bool refazerPedido = false;
bool conferirJa = false;               // um pedido antigo terminou: o caixa pode ter esvaziado, confere na hora
int encerrarPedido(const String& id) {       // 0 = continua aberto, 1 = terminou, 2 = foi pago
  if (cancelarOrder(id)) return 1;
  int recusa = pixCodigoFalha;
  String st = consultarOrder(id, false);
  if (st == "processed") return 2;
  if (pedidoAcabou(st)) return 1;
  if (st != "") {
    char t[64]; snprintf(t, sizeof t, "preso %s", pixMotivoRecusa);
    anotarProblemaPix(t, recusa);
    int n = strlen(pixUltimaRecusa);
    snprintf(pixUltimaRecusa + n, sizeof pixUltimaRecusa - n, " | %s", pixPagamento);
  }
  return 0;
}
void olharAntigos() {                       // um por vez, a cada volta
  static unsigned long ultimaVez = 0; static int vez = 0;
  if (millis() - ultimaVez < 3000) return;
  for (int n = 0; n < MAX_ANTIGOS; n++) {
    int k = vez; vez = (vez + 1) % MAX_ANTIGOS;
    String& id = pedidosAntigos[k];
    if (id == "") continue;
    ultimaVez = millis();
    String st = consultarOrder(id, false);
    bool fim = pedidoAcabou(st);
    if (st == "processed") {
      Serial.println("PIX PAGO (pedido anterior)!");
      portENTER_CRITICAL(&mux); pixPagos++; portEXIT_CRITICAL(&mux);
      fim = true;
    }
    if (fim) conferirJa = true;          // não mexe no pedido atual: só repõe se o caixa estiver mesmo vazio
    else if (millis() - antigoDesde[k] > 1800000UL) fim = true;   // 30 min: ninguém mais está pagando esse
    if (fim) id = "";
    return;
  }
}

// Núcleo 0: internet lenta nunca atrasa o desligamento da água
bool caixaVazio = false;
// Confere o caixa a cada volta (uns 5 s). Se vier vazio, confere de novo em meio segundo e já libera a troca.
void vigiarCaixa(unsigned long pedidoAbertoEm) {
  static unsigned long ultima = 0; static bool jaViu = false;
  if (millis() - pedidoAbertoEm < 3000) return;                   // pedido recém-aberto
  if (!conferirJa && ultima && millis() - ultima < 2000) return;
  ultima = millis(); conferirJa = false;
  int codigo = lerCaixa();
  batimentoPix = millis();
  if (codigo == 404 && jaViu) {
    vTaskDelay(pdMS_TO_TICKS(500));
    if (lerCaixa() == 404) caixaVazio = true;
    batimentoPix = millis();
  }
  if (codigo == 200) jaViu = true;     // sem resposta: não dá para afirmar nada
}

void tarefaPix(void*) {
  memPix.begin("mxagua", false);
  // A cada ligada, encerra o pedido que ficou aberto antes de reiniciar e abre um novo.
  String orderId = "";
  String pedidoDeAntes = memPix.getString("order", "");
  snprintf(pixUltimoProblema, sizeof pixUltimoProblema, "%s", memPix.getString("problema", "").c_str());
  if (memPix.getBytesLength("hist") == sizeof historico) memPix.getBytes("hist", historico, sizeof historico);
  for (int i = 0; i < HIST_MAX; i++) historico[i][HIST_TAM - 1] = 0;
  carregarReposicoes();
  bool anotarBoot = motivoReinicio != "reinicio preventivo diario";   // o das 4h é normal, não é problema

  unsigned long pedidoAbertoEm = 0;
  unsigned long consultaFalhaDesde = 0;    // 0 = a última consulta deu certo
  int falhasCriar = 0;

  for (;;) {
    batimentoPix = millis();
    if (WiFi.status() != WL_CONNECTED) {
      pixFalhandoDesde = 0;                // sem Wi-Fi quem cuida é o vigia do Wi-Fi
      consultaFalhaDesde = 0;
      WiFi.reconnect();
      vTaskDelay(pdMS_TO_TICKS(5000));
      continue;
    }

    if (anotarBoot) {
      anotarBoot = false;
      struct tm t; char q[20] = "sem relogio", linha[HIST_TAM];
      if (getLocalTime(&t, 5000)) strftime(q, sizeof q, "%d/%m %H:%M", &t);
      snprintf(linha, sizeof linha, "%s - ligou: %s", q, motivoReinicio.c_str());
      guardarHistorico(linha);
    }

    if (pedidoDeAntes != "") {
      int fim = encerrarPedido(pedidoDeAntes);
      if (fim == 0) guardarAntigo(pedidoDeAntes);
      if (fim == 2) anotarProblemaPix("Pix pago durante o reinicio", 0);   // não solta água sozinha: pode não ter ninguém lá
      pedidoDeAntes = ""; memPix.putString("order", "");
      batimentoPix = millis();
    }

    // Troca o pedido atual: sempre encerra primeiro e só depois abre outro
    bool preso = orderId != "" && consultaFalhaDesde && millis() - consultaFalhaDesde > PIX_TROCA_PEDIDO_MS;
    bool obrigatoria = preso || renovarPedido || refazerPedido;
    bool velho = orderId != "" && millis() - pedidoAbertoEm > (usarValidadeLonga ? RENOVAR_PEDIDO_MS : 600000UL);
    if (orderId != "" && caixaVazio) {   // o pedido saiu do QR: guarda para conferir pagamento e abre outro
      anotarProblemaPix("caixa vazio, QR reposto", 404);
      anotarReposicao("caixa estava vazio");
      guardarAntigo(orderId);
      orderId = ""; memPix.putString("order", "");
    }
    if (orderId != "" && (obrigatoria || velho)) {
      if (refazerPedido) anotarReposicao("pedido antigo terminou");
      int fim = encerrarPedido(orderId);
      batimentoPix = millis();
      if (fim == 2) { portENTER_CRITICAL(&mux); pixPagos++; portEXIT_CRITICAL(&mux); }
      if (preso) anotarProblemaPix("consulta falhando, pedido trocado", pixCodigoFalha);
      if (fim == 0) guardarAntigo(orderId);
      orderId = ""; memPix.putString("order", "");
    }
    if (orderId == "") {
      renovarPedido = false; refazerPedido = false; caixaVazio = false;
      String novo = criarOrder();
      if (novo == "") {
        pixCodigoFalha = pixUltimoCodigo;
        if (pixFalhandoDesde == 0) pixFalhandoDesde = max(1UL, millis());
        if (++falhasCriar == 3) anotarProblemaPix("nao abriu pedido novo", pixUltimoCodigo);
        olharAntigos();
        // as primeiras tentativas são rápidas, para o QR não ficar sem pedido
        vTaskDelay(pdMS_TO_TICKS(falhasCriar <= 3 ? 2000 : 10000));
        continue;
      }
      orderId = novo;
      pedidoAbertoEm = millis();
      pixPedidoAbertoMs = pedidoAbertoEm;
      consultaFalhaDesde = 0; falhasCriar = 0;
      memPix.putString("order", orderId);
      snprintf(pixPedidoAtual, sizeof pixPedidoAtual, "%s", orderId.c_str());
      batimentoPix = millis();
    }

    String status = consultarOrder(orderId);
    snprintf(pixStatusAtual, sizeof pixStatusAtual, "%s", status == "" ? "consulta falhou" : status.c_str());
    if (status == "") {
      if (consultaFalhaDesde == 0) consultaFalhaDesde = max(1UL, millis());
      if (pixFalhandoDesde == 0) pixFalhandoDesde = max(1UL, millis());
    } else {
      consultaFalhaDesde = 0;
      pixFalhandoDesde = 0;
      if (status == "processed") {
        Serial.println("PIX PAGO!");
        portENTER_CRITICAL(&mux); pixPagos++; portEXIT_CRITICAL(&mux);
        orderId = ""; memPix.putString("order", "");
      } else if (pedidoAcabou(status)) {
        Serial.println("Pedido Pix terminou (" + status + "), abrindo outro.");
        orderId = ""; memPix.putString("order", "");
      }
      if (orderId == "") continue;   // abre o próximo na hora, sem esperar
    }
    olharAntigos();
    vigiarCaixa(pedidoAbertoEm);
    if (caixaVazio) continue;            // repõe na hora, sem esperar a próxima volta
    vTaskDelay(pdMS_TO_TICKS(INTERVALO_CONSULTA_MS));
  }
}

// V20: tudo sobre o QR do Pix, em português simples, na aba Sistema
String referenciaDe(const char* resposta) {
  const char* a = strstr(resposta, "\"external_reference\":\"");
  if (!a) return "";
  a += 22;
  String ref = "";
  while (*a && *a != '"' && ref.length() < 48) ref += *a++;
  return ref;
}
String cartaoQr() {
  unsigned long agora = millis(), conferido = pixCaixaMs, aberto = pixPedidoAbertoMs;
  int codigo = pixCaixaCodigo;
  String h = "<div class='card'><b>QR do Pix (caixa do Mercado Pago)</b><br>";
  h += "QR agora: <b>";
  if (conferido == 0) h += "ainda não conferido (espere uns 15 s)";
  else if (codigo == 200) h += "VALENDO";
  else if (codigo == 404) h += "VAZIO, a máquina está repondo";
  else h += "sem resposta do Mercado Pago (código " + String(codigo) + ")";
  h += "</b><br>";
  if (conferido) h += "Caixa conferido há: " + String((agora - conferido) / 1000) + " s<br>";
  String noCaixa = referenciaDe(pixCaixa), daMaquina = referenciaDe(pixUltimaConsulta);
  if (codigo == 200 && noCaixa != "" && daMaquina != "")
    h += "O pedido do caixa é o da máquina: " + String(noCaixa == daMaquina ? "sim" : "não (se continuar assim por 30 s, tire uma foto)") + "<br>";
  if (aberto) h += "Pedido atual aberto há: " + String((agora - aberto) / 1000) + " s (" + String(usarValidadeLonga ? "vale 125 dias; a máquina troca às 4h, no reinício" : "vale 15 min; a máquina troca aos 10") + ")<br>Situação: " + String(pixPagamento) + "<br>";
  h += "QR reposto sozinho: " + String((unsigned long)repoDesdeLigar) + " vez(es) desde que ligou, " + String((unsigned long)repoTotal) + " no total<br>";
  h += "<b>Últimas reposições</b><br>";
  if (!reposicoes[0][0]) h += "nenhuma ainda<br>";
  for (int i = 0; i < REPO_MAX && reposicoes[i][0]; i++) h += String(reposicoes[i]) + "<br>";
  h += "<b>Últimos problemas e reinícios</b><br>";
  if (!historico[0][0]) h += "nenhum<br>";
  for (int i = 0; i < HIST_MAX && historico[i][0]; i++) { String c = historico[i]; c.replace("<", "&lt;"); h += c + "<br>"; }
  h += F("<details><summary><b>Por que o QR ficava inválido</b></summary>"
         "O QR colado na máquina é fixo e aponta para um caixa do Mercado Pago, que guarda um pedido por vez.<br>"
         "Quando um pedido antigo vence ou é cancelado, o Mercado Pago esvazia o caixa, mesmo que já exista um pedido novo nele. "
         "O pedido novo continua como \"created\", mas o banco diz que o QR é inválido.<br>"
         "Religar resolvia porque a máquina abria outro pedido.<br><br>"
         "<b>Teste de 26/12/2026, em caixas de teste do Mercado Pago</b><br>"
         "- Pedido antigo venceu: o caixa ficou vazio.<br>"
         "- Pedido antigo foi cancelado: o caixa ficou vazio.<br>"
         "- Nenhum venceu nem foi cancelado: o caixa continuou normal.<br>"
         "- Pedido novo colocado no caixa vazio: o caixa voltou ao normal.<br><br>"
         "<b>O que a máquina faz</b><br>"
         "Confere o caixa a cada poucos segundos. Se estiver vazio, abre outro pedido. "
         "Os pedidos anteriores continuam sendo conferidos, para não perder pagamento.</details>"
         "<details><summary><b>O que significa cada aviso</b></summary>"
         "- caixa estava vazio / caixa vazio, QR reposto: a máquina viu o QR parado e consertou. Não é defeito.<br>"
         "- pedido antigo terminou: a máquina abriu outro pedido para o QR não parar.<br>"
         "- preso in_store_order_delete_error: o Mercado Pago não cancelou um pedido que já tinha saído do caixa. É esperado.<br>"
         "- consulta falhando ou nao abriu pedido novo: internet ou Mercado Pago fora do ar.<br>"
         "- ligou: motivo de a máquina ter reiniciado.</details>"
         "<details><summary><b>Se o QR der inválido</b></summary>"
         "1. Espere 30 segundos e escaneie de novo.<br>"
         "2. Se continuar, tire uma foto desta página antes de religar.<br>"
         "3. Depois religue a máquina.</details></div>");
  return h;
}

// ---------------- Blynk (acesso de qualquer lugar) ----------------
// Pinos virtuais:
//  V0 = botão Liberar garrafão     V4 = botão Parar água
//  V1 = tempo do garrafão (s)      V2 = valor do Pix (R$)
//  V3 = chave modo proporcional    V5 = texto de status
//  V6 = total em moedas (R$)       V7 = total de Pix
//  V8 = lâmpada liga/desliga       V9 = lâmpada automática
//  V10 = hora de acender (0-23)    V11 = hora de apagar (0-23)
//  V12 = hora do sensor (-1 a 23)  V13 = minutos acesa pelo sensor

BLYNK_CONNECTED() {
  Blynk.virtualWrite(V1, tempoGarrafaoMs / 1000.0);
  Blynk.virtualWrite(V2, valorPix);
  Blynk.virtualWrite(V3, modoProporcional ? 1 : 0);
  Blynk.virtualWrite(V8, lampadaLigada ? 1 : 0);
  Blynk.virtualWrite(V9, lampadaAuto ? 1 : 0);
  Blynk.virtualWrite(V10, lampadaHoraLiga);
  Blynk.virtualWrite(V11, lampadaHoraDesliga);
  Blynk.virtualWrite(V12, lampadaHoraSensor);
  Blynk.virtualWrite(V13, sensorMinutos);
}

BLYNK_WRITE(V0) {                 // Liberar garrafão
  if (param.asInt() == 1) {
    portENTER_CRITICAL(&mux); liberarRemoto++; portEXIT_CRITICAL(&mux);
  }
}

BLYNK_WRITE(V5) {                 // V20: o app escreve "REINICIAR:<hora>" no pino do status
  String p = param.asStr();
  if (p.startsWith("ASSISTINDO:")) { assistindoMs = max(1UL, millis()); mandarAgora = true; return; }   // a página está aberta
  if (p.startsWith("HISTORICO:")) { pedirHistorico = true; return; }
  bool testar = p.startsWith("TESTEAVISO:"), horas = p.startsWith("SEMVENDA:");   // SEMVENDA:<horas>:<hora do pedido>
  if (!testar && !horas && !p.startsWith("REINICIAR:")) return;
  long pedido = atol(p.c_str() + p.lastIndexOf(':') + 1);
  time_t agora = time(nullptr);
  bool reiniciar = !testar && !horas, semRelogio = agora < 1700000000;
  if (semRelogio ? !reiniciar : labs((long)agora - pedido) > 120) {     // pedido velho: não obedece, mas avisa a página
    if (reiniciar) reinicioResposta = 'r';
    return;
  }
  if (testar) { testarAviso = true; pedirHistorico = true; return; }
  if (horas) { int h = atoi(p.c_str() + 9); if (h >= 0 && h <= 72) { horasSemVenda = h; salvarHoras = true; } pedirHistorico = true; return; }
  char impede = impedeReinicio();
  reinicioResposta = impede ? impede : 'k';
  if (impede != 'c' && reinicioPedidoMs == 0) reinicioPedidoMs = max(1UL, millis());   // com água saindo, espera terminar
}
BLYNK_WRITE(V4) {                 // Parar água
  if (param.asInt() == 1) pararRemoto = true;
}

BLYNK_WRITE(V1) {
  float t = param.asFloat();
  if (t >= 1 && t <= 600) { tempoGarrafaoMs = (unsigned long)(t * 1000); salvarRemoto = true; }
}

BLYNK_WRITE(V2) {
  float p = param.asFloat();
  if (p >= 0.01 && p <= 100 && fabs(p - valorPix) > 0.001) {
    valorPix = p; renovarPedido = true; salvarRemoto = true;
  }
}

BLYNK_WRITE(V3) {
  modoProporcional = param.asInt() == 1;
  salvarRemoto = true;
}

BLYNK_WRITE(V8)  { lampadaPedido = param.asInt() == 1 ? 1 : 0; }
BLYNK_WRITE(V9)  { lampadaAuto = param.asInt() == 1; lampadaUltimoAuto = -1; salvarRemoto = true; }
BLYNK_WRITE(V10) { int h = param.asInt(); if (h >= 0 && h <= 1439) { lampadaHoraLiga = h; lampadaUltimoAuto = -1; salvarRemoto = true; } }
BLYNK_WRITE(V11) { int h = param.asInt(); if (h >= 0 && h <= 1439) { lampadaHoraDesliga = h; lampadaUltimoAuto = -1; salvarRemoto = true; } }

BLYNK_WRITE(V12) { int h = param.asInt(); if (h >= -1 && h <= 1439) { lampadaHoraSensor = h; lampadaUltimoAuto = -1; salvarRemoto = true; } }
BLYNK_WRITE(V13) { int m = param.asInt(); if (m >= 1 && m <= 60) { sensorMinutos = m; salvarRemoto = true; } } extern int modoBip; volatile int pedidoBip = -1; BLYNK_WRITE(V14) { int b = param.asInt(); if (b >= 0 && b <= 4 && b != modoBip) pedidoBip = b; }

// V16: o diagnóstico vai junto com o status, no pino V5 que já existe no Blynk:
//   status #V16;ligada;motivo;falha;codigo;criacao;pedido;idade;memoria;minimo;wifi;temp;fila;sensor#problemas
// Cada envio leva no máximo 250 letras. Quem monta a tela é a página do app.
const int DIAG_TAM = 251;
void juntarHistorico(char* b, int tam) {      // frases viram códigos (@1..@6) para caber mais
  static const char* de[] = {"nao abriu pedido novo", "consulta falhando, pedido trocado", "pedido nao cancelava, pedido trocado", " (codigo ",
                             "caixa vazio, QR reposto", "preso in_store_order_delete_error"};
  int n = strlen(b);
  for (int i = 0; i < HIST_MAX && historico[i][0]; i++) {
    char linha[HIST_TAM + 1]; snprintf(linha, sizeof linha, "%s", historico[i]);
    for (int k = 0; k < 6; k++) {
      char* p = strstr(linha, de[k]);
      if (p) { p[0] = '@'; p[1] = '1' + k; memmove(p + 2, p + strlen(de[k]), strlen(p + strlen(de[k])) + 1); }
    }
    for (char* c = linha; *c; c++) if (*c == '#') *c = ' ';
    int m = strlen(linha);
    if (n + m + 1 >= tam) break;              // os mais velhos que não couberem ficam só na placa
    if (i) b[n++] = '|';
    memcpy(b + n, linha, m + 1); n += m;
  }
}
void enviarStatus(const String& status, bool comDiagnostico) {
  char b[DIAG_TAM];
  snprintf(b, sizeof b, "%.60s", status.c_str());
  if (comDiagnostico) {
    unsigned long desde = pixFalhandoDesde, falha = desde ? (millis() - desde) / 1000 : 0;
    char motivo[27]; snprintf(motivo, sizeof motivo, "%s", motivoReinicio.c_str());
    for (char* c = motivo; *c; c++) if (*c == ';' || *c == '#') *c = ',';
    int n = strlen(b);
    snprintf(b + n, sizeof b - n, " #V20;%lu;%s;%lu;%d;%d;%s;%lu;%lu;%lu;%d;%.0f;%u;%d",
      millis() / 1000, motivo, falha > 30 ? falha : 0UL, (int)pixCodigoFalha, (int)pixUltimoCodigo, pixStatusAtual,
      pixPedidoAbertoMs ? (millis() - pixPedidoAbertoMs) / 1000 : 0UL,
      (unsigned long)(ESP.getFreeHeap() / 1024), (unsigned long)(ESP.getMinFreeHeap() / 1024),
      (int)WiFi.RSSI(), temperatureRead(), (unsigned)uxQueueMessagesWaiting(filaVendas),
      digitalRead(PINO_SENSOR) == LOW ? 1 : 0);
    // V20: quadro do QR: caixa, idade da conferência, mesmo pedido, reposições (desde que ligou e total), hora e as 3 últimas
    String noCaixa = referenciaDe(pixCaixa), daMaquina = referenciaDe(pixUltimaConsulta);
    struct tm t; char hora[12] = "";
    if (getLocalTime(&t, 10)) strftime(hora, sizeof hora, "%d%m%H%M", &t);
    n = strlen(b);
    snprintf(b + n, sizeof b - n, ";%d;%lu;%d;%lu;%lu;%s;", (int)pixCaixaCodigo, pixCaixaMs ? (millis() - pixCaixaMs) / 1000 : 0UL,
      noCaixa != "" && noCaixa == daMaquina ? 1 : 0, (unsigned long)repoDesdeLigar, (unsigned long)repoTotal, hora);
    for (int i = 0; i < 3 && reposicoes[i][0]; i++) {   // "26/12 11:33:10 - caixa..." vira "2612113310c"
      char curto[13]; int m = 0;
      for (const char* c = reposicoes[i]; *c && c < reposicoes[i] + 14 && m < 10; c++) if (*c >= '0' && *c <= '9') curto[m++] = *c;
      if (m < 10) continue;             // sem relógio na hora
      curto[m++] = strstr(reposicoes[i], "caixa") ? 'c' : 'a'; curto[m] = 0;
      n = strlen(b); snprintf(b + n, sizeof b - n, "%s,", curto);
    }
    // moedeiro: pulsos, segundos desde o último (-1 = nenhum) e pinos em BAIXO (1 moeda, 2 botão, 4 campainha)
    unsigned long ultimo = ultimoPulsoMs;
    n = strlen(b); snprintf(b + n, sizeof b - n, ";%lu;%ld;%d;3#", totalMoedasPulsos, ultimo ? (long)((millis() - ultimo) / 1000) : -1L,
      (digitalRead(PINO_MOEDA) == LOW ? 1 : 0) + (digitalRead(PINO_BOTAO) == LOW ? 2 : 0) + (digitalRead(PINO_CAMPAINHA) == LOW ? 4 : 0));
    juntarHistorico(b, sizeof b);
  }
  Blynk.virtualWriteBinary(V5, b, strlen(b));   // textos longos não cabem no virtualWrite comum
}

// ---- V20: avisos no celular, histórico de reinícios e de eventos ----
// Tudo daqui roda só na tarefa do Blynk. Os avisos usam o evento "reiniciou", que já existe no Blynk com notificação.
struct Evento { uint32_t quando; char tipo; uint8_t livre; uint16_t n; };
const int EV_REI = 8, EV_OUT = 11;
Evento evReinicios[EV_REI] = {}, evOutros[EV_OUT] = {};
const unsigned long QR_RUIM_AVISA_MS = 300000;      // QR parado por 5 min: avisa
const unsigned long QR_RUIM_REPETE_MS = 10800000;   // continua parado: avisa de novo a cada 3 h
const int LOJA_ABRE = 7, LOJA_FECHA = 20;           // só conta "sem venda" entre 7h e 20h
uint32_t ultimaVendaSalva = 0, semVendaAvisado = 0;

char codigoMotivo(const String& m) {
  static const char* t[] = {"voltou a energia", "queda de tensao na fonte", "travou e o watchdog reiniciou", "erro no programa (reinicio automatico)",
    "reinicio pelo programa", "motivo desconhecido", "Pix sem conexao com o Mercado Pago", "Wi-Fi ficou 10 min fora", "tarefa do Pix travou",
    "tarefa do Blynk travou", "tarefa dos relatorios travou", "reinicio preventivo diario", "reinicio pelo aplicativo", "reinicio pelo botao da pagina"};
  for (int i = 0; i < 14; i++) if (m == t[i]) return 'a' + i;
  return 'z';
}

void guardarEvento(char tipo, unsigned n, bool reinicio) {
  Evento* l = reinicio ? evReinicios : evOutros; int tam = reinicio ? EV_REI : EV_OUT;
  memmove(l + 1, l, (tam - 1) * sizeof(Evento));
  time_t agora = time(nullptr);
  l[0] = Evento{agora > 1700000000 ? (uint32_t)agora : 0, tipo, 0, (uint16_t)(n > 9999 ? 9999 : n)};
  Preferences p; p.begin("eventos", false); p.putBytes(reinicio ? "r" : "e", l, tam * sizeof(Evento)); p.end();
}

void carregarEventos() {
  Preferences p; p.begin("eventos", false);
  if (p.getBytesLength("r") == sizeof evReinicios) p.getBytes("r", evReinicios, sizeof evReinicios);
  if (p.getBytesLength("e") == sizeof evOutros) p.getBytes("e", evOutros, sizeof evOutros);
  horasSemVenda = p.getInt("h", 6); ultimaVendaSalva = p.getUInt("uv", 0); semVendaAvisado = p.getUInt("av", 0);
  p.end();
}

void horaCurta(uint32_t quando, char* s, int tam) {   // DDMMHHMM; sem relógio = 00000000
  time_t q = quando; struct tm t;
  if (!quando || !localtime_r(&q, &t)) { snprintf(s, tam, "00000000"); return; }
  strftime(s, tam, "%d%m%H%M", &t);
}

// Resposta ao pedido da página: HIST;horas;última venda;reinícios;eventos (no máximo 250 letras)
void enviarHistorico() {
  char b[251], q[12]; horaCurta(ultimaVendaSalva, q, sizeof q);
  snprintf(b, sizeof b, "HIST;%d;%s;", (int)horasSemVenda, q);
  for (int i = 0; i < EV_REI && evReinicios[i].tipo; i++) {
    horaCurta(evReinicios[i].quando, q, sizeof q); int n = strlen(b); snprintf(b + n, sizeof b - n, "%s%c,", q, evReinicios[i].tipo);
  }
  strcat(b, ";");
  for (int i = 0; i < EV_OUT && evOutros[i].tipo; i++) {
    char um[20]; horaCurta(evOutros[i].quando, q, sizeof q); snprintf(um, sizeof um, "%s%c%u,", q, evOutros[i].tipo, (unsigned)evOutros[i].n);
    if (strlen(b) + strlen(um) >= sizeof b) break;
    strcat(b, um);
  }
  Blynk.virtualWriteBinary(V5, b, strlen(b));
}

int minutosAbertos(uint32_t de, uint32_t ate) {       // minutos entre as duas horas, só dentro do horário de venda
  if (ate - de > 604800UL) de = ate - 604800UL;
  int m = 0; struct tm t;
  for (uint32_t x = de; x + 600 <= ate; x += 600) { time_t q = x; localtime_r(&q, &t); if (t.tm_hour >= LOJA_ABRE && t.tm_hour < LOJA_FECHA) m += 10; }
  return m;
}

void cuidarAvisos() {                                  // chamada com o Blynk conectado
  static unsigned long ultima = 0, ruimDesde = 0, avisadoEm = 0, bomDesde = 0, ultimoMinuto = 0;
  static bool bootGuardado = false;
  if (millis() - ultima < 1000) return;
  if (millis() - ultima > 30000 && avisadoEm == 0) ruimDesde = 0;   // ficou sem internet no meio: recomeça a contar
  ultima = millis();
  time_t agora = time(nullptr); bool temHora = agora > 1700000000;
  if (!bootGuardado && (temHora || millis() > 90000)) { bootGuardado = true; guardarEvento(codigoMotivo(motivoReinicio), 0, true); }
  if (testarAviso) { testarAviso = false; Blynk.logEvent("reiniciou", "Teste: os avisos da MX Agua estao chegando no celular."); }
  if (salvarHoras) { salvarHoras = false; Preferences p; p.begin("eventos", false); p.putInt("h", horasSemVenda); p.end(); }

  // QR do Pix parado
  bool ruim = pixCaixaCodigo == 404 || pixFalhandoDesde != 0;
  if (!liberando) {
    if (ruim) {
      bomDesde = 0;
      if (ruimDesde == 0) ruimDesde = max(1UL, millis());
      if (millis() - ruimDesde > QR_RUIM_AVISA_MS && (avisadoEm == 0 || millis() - avisadoEm > QR_RUIM_REPETE_MS)) {
        unsigned min = (millis() - ruimDesde) / 60000;
        if (avisadoEm == 0) guardarEvento('x', min, false);
        avisadoEm = max(1UL, millis());
        Blynk.logEvent("reiniciou", String("ATENCAO: QR do Pix da MX Agua parado ha " + String(min) + " min").c_str());
      }
    } else if (ruimDesde != 0) {
      if (bomDesde == 0) bomDesde = max(1UL, millis());
      if (millis() - bomDesde > 60000) {               // 1 min bom seguido: voltou mesmo
        if (avisadoEm != 0) {
          unsigned min = (bomDesde - ruimDesde) / 60000;
          guardarEvento('y', min, false);
          Blynk.logEvent("reiniciou", String("QR do Pix da MX Agua voltou a funcionar (ficou " + String(min) + " min parado)").c_str());
        }
        ruimDesde = 0; avisadoEm = 0; bomDesde = 0;
      }
    }
  }

  // Muito tempo sem nenhuma venda (moeda ou Pix)
  if (!temHora) return;
  if (ultimaVendaEm != 0 || ultimaVendaSalva == 0) {
    ultimaVendaSalva = ultimaVendaEm != 0 ? (uint32_t)ultimaVendaEm : (uint32_t)agora; ultimaVendaEm = 0;
    Preferences p; p.begin("eventos", false); p.putUInt("uv", ultimaVendaSalva); p.end();
  }
  if (millis() - ultimoMinuto < 60000) return;
  ultimoMinuto = millis();
  struct tm t; localtime_r(&agora, &t);
  if (horasSemVenda <= 0 || t.tm_hour < LOJA_ABRE || t.tm_hour >= LOJA_FECHA || (uint32_t)agora < ultimaVendaSalva) return;
  bool jaAvisou = semVendaAvisado > ultimaVendaSalva && (uint32_t)agora - semVendaAvisado < 86400UL;   // no máximo 1 por dia
  int m = minutosAbertos(ultimaVendaSalva, agora);
  if (jaAvisou || m < horasSemVenda * 60) return;
  semVendaAvisado = agora;
  { Preferences p; p.begin("eventos", false); p.putUInt("av", semVendaAvisado); p.end(); }
  guardarEvento('s', m / 60, false);
  Blynk.logEvent("reiniciou", String("MX Agua: " + String(m / 60) + " h de funcionamento sem nenhuma venda").c_str());
}

void tarefaBlynk(void*) {
  Blynk.config(BLYNK_AUTH_TOKEN);
  carregarEventos();
  unsigned long historicoMs = 0;            // resposta do histórico no ar: segura o status por 4 s para a página ler
  unsigned long ultimoStatus = 0;
  unsigned long semInternetDesde = 0;
  bool jaConectou = false;
  for (;;) {
    batimentoBlynk = millis();
    if (!Blynk.connected() && semInternetDesde == 0) semInternetDesde = millis();
    if (WiFi.status() == WL_CONNECTED) {
      if (!Blynk.connected()) Blynk.connect(3000);
      Blynk.run();
      if (Blynk.connected()) {
        if (avisarReinicio) {
          avisarReinicio = false;
          Blynk.logEvent("reiniciou", String("MX Agua reiniciou: " + motivoReinicio).c_str());
        } else if (jaConectou && semInternetDesde && millis() - semInternetDesde > 60000) {
          unsigned long min = (millis() - semInternetDesde) / 60000;
          Blynk.logEvent("internet_voltou", String("MX Agua voltou a internet depois de " + String(min) + " min fora").c_str());
          guardarEvento('v', min, false);
        }
        semInternetDesde = 0;
        jaConectou = true;
      }
      if (campainhaCelular && Blynk.connected()) {
        campainhaCelular = false;
        Blynk.logEvent("campainha", "Cliente chamando na maquina de agua!");
      }
      if (avisoVenda && Blynk.connected()) {
        char txt[64];
        portENTER_CRITICAL(&muxAviso);
        strncpy(txt, textoAvisoVenda, sizeof(txt)); txt[sizeof(txt) - 1] = 0;
        avisoVenda = false;
        portEXIT_CRITICAL(&muxAviso);
        Blynk.logEvent("venda", txt);
      }
      if (Blynk.connected()) cuidarAvisos();
      if (reinicioResposta != 0 && Blynk.connected()) {      // responde ao pedido de reinício: REI;<código>;<hora da máquina>
        char r[24]; snprintf(r, sizeof r, "REI;%c;%ld", (char)reinicioResposta, (long)time(nullptr));
        reinicioResposta = 0; Blynk.virtualWrite(V5, r); historicoMs = max(1UL, millis());
      }
      cuidarReinicio(15000);
      if (pedirHistorico && Blynk.connected() && !liberando) { pedirHistorico = false; enviarHistorico(); historicoMs = max(1UL, millis()); }
      if (historicoMs != 0 && (liberando || millis() - historicoMs > 4000)) { historicoMs = 0; mandarAgora = true; }
      // Economia de mensagens do Blynk (limite 100.000/mes): so envia o que mudou.
      // Agua saindo: status a cada 5 s (a tela conta os segundos sozinha). Parada: so quando muda.
      static bool ultLiberando = false;
      static String ultS = "";
      static float ultMoedas = -1; static long ultPix = -1; static int ultBip = -1;
      static bool estavaConectado = false; static unsigned long ultCheck = 0;
      if (Blynk.connected() && !estavaConectado) { ultS = ""; ultMoedas = -1; ultPix = -1; ultBip = -1; } // reconectou: manda tudo de novo
      estavaConectado = Blynk.connected();
      static int pinosEnviados = -1;
      int pinosAgora = (digitalRead(PINO_SENSOR) == LOW ? 1 : 0) + (digitalRead(PINO_BOTAO) == LOW ? 2 : 0) + (digitalRead(PINO_CAMPAINHA) == LOW ? 4 : 0);
      bool vendo = assistindoMs != 0 && millis() - assistindoMs < 90000UL;
      bool aoVivo = mandarAgora || (vendo && !liberando && pinosAgora != pinosEnviados && millis() - ultimoStatus >= 1000);
      if (Blynk.connected() && historicoMs == 0 && (liberando != ultLiberando || aoVivo || millis() - ultCheck > 1000)) {
        ultCheck = millis();
        String s;
        if (liberando) {
          long resta = (long)duracaoLiberacao - (long)(millis() - inicioLiberacao);
          s = "Liberando agua - faltam " + String(resta > 0 ? resta / 1000 : 0) + " s";
        } else {
          s = "Parada";
        }
        if (credito > 0) s += " | credito R$ " + String(credito * 0.25, 2);
        if (!liberando) s += (pixFalhandoDesde != 0 && millis() - pixFalhandoDesde > 30000) ? String(" | Pix: FALHANDO")
                           : pixUltimoCodigo == 0 ? String(" | Pix: aguardando")
                           : (pixUltimoCodigo == 200 || pixUltimoCodigo == 201) ? String(" | Pix: OK")
                           : String(" | Pix: ERRO ") + String(pixUltimoCodigo);
        bool mudouEstado = (liberando != ultLiberando) || (!liberando && s != ultS);
        // Parada: manda o diagnóstico de novo a cada 10 min, ou (no máximo 1 vez por 30 s) quando troca o pedido ou surge um problema
        static unsigned long histEnviado = 0, pedidoEnviado = 0;
        static int caixaEnviado = -1; int caixaAgora = pixCaixaCodigo == 200 ? 1 : 0;   // V20: avisa o app quando o QR para ou volta
        bool novidade = histEnviado != historicoVersao || pedidoEnviado != pixPedidoAbertoMs || caixaEnviado != caixaAgora;
        bool diagVelho = !liberando && (millis() - ultimoStatus > 300000UL || (novidade && millis() - ultimoStatus > 30000UL));
        if (mudouEstado || diagVelho || aoVivo || (liberando && millis() - ultimoStatus > 5000)) {
          if (!liberando) { caixaEnviado = caixaAgora; histEnviado = historicoVersao; pedidoEnviado = pixPedidoAbertoMs; }
          ultimoStatus = millis(); ultLiberando = liberando; ultS = s;
          mandarAgora = false; pinosEnviados = pinosAgora;
          enviarStatus(s, !liberando);
        }
        float m = totalMoedasPulsos * 0.25;
        if (m != ultMoedas) { ultMoedas = m; Blynk.virtualWrite(V6, m); }
        if ((long)totalPix != ultPix) { ultPix = totalPix; Blynk.virtualWrite(V7, totalPix); }
        if (modoBip != ultBip) { ultBip = modoBip; Blynk.virtualWrite(V14, modoBip); }
      }
      // Aviso de Wi-Fi fraco: abaixo de -85 dBm por 2 min, no máximo 1 aviso por hora
      static unsigned long wifiFracoDesde = 0, ultimoAvisoWifi = 0;
      if (WiFi.RSSI() < -85) {
        if (wifiFracoDesde == 0) wifiFracoDesde = millis();
        if (millis() - wifiFracoDesde > 120000 && Blynk.connected() &&
            (ultimoAvisoWifi == 0 || millis() - ultimoAvisoWifi > 3600000UL)) {
          ultimoAvisoWifi = millis();
          Blynk.logEvent("wifi_fraco", String("Sinal Wi-Fi da MX Agua fraco: " + String(WiFi.RSSI()) + " dBm").c_str());
          guardarEvento('w', abs((int)WiFi.RSSI()), false);
        }
      } else {
        wifiFracoDesde = 0;
      }
      if (lampadaMudou && Blynk.connected()) {
        lampadaMudou = false;
        Blynk.virtualWrite(V8, lampadaLigada ? 1 : 0);
      }
    }
    vTaskDelay(pdMS_TO_TICKS(20));
  }
}

// ---------------- Página de configuração ----------------
bool autenticar() {
  if (!servidor.authenticate("admin", SENHA_PAGINA)) {
    servidor.requestAuthentication();
    return false;
  }
  return true;
}

void paginaInicial() {
  if (!autenticar()) return;
  String h = F("<!doctype html><html><head><meta charset='utf-8'>"
    "<meta name='viewport' content='width=device-width,initial-scale=1'>"
    "<title>MX Agua</title><style>"
    "body{font-family:sans-serif;max-width:420px;margin:auto;padding:16px;background:#f2f6fa}"
    "h1{color:#0a5d9c}label{display:block;margin-top:14px;font-weight:bold}"
    "input{width:100%;padding:10px;font-size:18px;box-sizing:border-box}"
    "button{width:100%;padding:14px;font-size:18px;margin-top:16px;border:0;border-radius:8px;background:#0a5d9c;color:#fff}"
    ".teste{background:#1e8a3a}.card{background:#fff;padding:12px;border-radius:8px;margin-top:12px}"
    "</style></head><body><h1>MX Água</h1>");

  h += "<div class='card'>Status: <b>" + String(liberando ? "Liberando água" : "Parada") + "</b><br>";
  h += "Crédito de moedas agora: R$ " + String(credito * 0.25, 2) + "<br>";
  h += "Desde que ligou: R$ " + String(totalMoedasPulsos * 0.25, 2) + " em moedas, " + String(totalPix) + " Pix<br>";
  h += "Wi-Fi: " + String(WiFi.RSSI()) + " dBm</div>";

  // Diagnóstico: o que a placa realmente enxerga nos pinos (ALTO ou BAIXO, não volts)
  unsigned long ultimoPulso = ultimoPulsoMs;
  h += "<div class='card'><b>Diagnóstico</b><br>";
  h += "Pulsos de moeda (total): " + String(totalMoedasPulsos) + "<br>";
  h += "Último pulso de moeda: " + String(ultimoPulso ? String((millis() - ultimoPulso) / 1000) + " s atrás" : String("nenhum")) + "<br>";
  h += "Moeda (pino " + String(PINO_MOEDA) + "): " + String(digitalRead(PINO_MOEDA) ? "ALTO (3,3 V)" : "BAIXO (0 V)") + "<br>";
  h += "Botão manual (pino " + String(PINO_BOTAO) + "): " + String(digitalRead(PINO_BOTAO) ? "solto (ALTO)" : "apertado (BAIXO)") + "<br>";
  h += "Sensor de presença (pino " + String(PINO_SENSOR) + "): " + String(digitalRead(PINO_SENSOR) ? "ALTO (sem movimento)" : "BAIXO (movimento)") + "<br>";
  h += "Campainha (pino " + String(PINO_CAMPAINHA) + "): " + String(digitalRead(PINO_CAMPAINHA) ? "solta (ALTO)" : "apertada (BAIXO)") + "</div>";

  h += "<div class='card'>Hoje: moedas R$ " + String(moedasHojeC / 100.0, 2) + " | Pix R$ " + String(pixHojeC / 100.0, 2) + "</div>";

  // Sistema: tempo ligada, memória, temperatura, tarefas, fila de vendas e último aviso
  unsigned long seg = millis() / 1000;
  char tempoLigada[40];
  snprintf(tempoLigada, sizeof tempoLigada, "%lud %02luh %02lum %02lus", seg / 86400, (seg % 86400) / 3600, (seg % 3600) / 60, seg % 60);
  unsigned long agora = millis();
  h += cartaoQr();
  h += "<div class='card'><b>Sistema</b><br>";
  h += "Ligada há: " + String(tempoLigada) + "<br>";
  h += "Pix: último pedido criado no Mercado Pago = " + String(pixUltimoCodigo == 0 ? String("nenhuma tentativa ainda") : (pixUltimoCodigo == 200 || pixUltimoCodigo == 201 ? String("OK") : String("ERRO HTTP ") + String(pixUltimoCodigo))) + "<br>";
  if (pixUltimoCodigo != 200 && pixUltimoCodigo != 201 && pixUltimaResposta[0]) { String m = pixUltimaResposta; m.replace("<", "&lt;"); h += "Resposta do Mercado Pago: <small>" + m + "</small><br>"; }
  h += "Pedido aberto agora: " + String(pixPedidoAtual[0] ? pixPedidoAtual : "nenhum") + "<br>";
  h += "Status desse pedido no Mercado Pago: " + String(pixStatusAtual[0] ? pixStatusAtual : "sem consulta ainda") + "<br>";
  h += "Ultima consulta ao pedido: " + String(pixUltimaConsultaMs ? String((agora - pixUltimaConsultaMs) / 1000) + " s atras" : String("nenhuma")) + "<br>";
  if (pixUltimaConsulta[0]) { String c = pixUltimaConsulta; c.replace("<", "&lt;"); h += "Resposta da ultima consulta: <small>" + c + "</small><br>"; }
  { unsigned long d = pixFalhandoDesde; h += "Pix agora: " + (d == 0 ? String("funcionando") : "FALHANDO há " + String((millis() - d) / 1000) + " s (código " + String(pixCodigoFalha) + ")") + "<br>"; }
  if (pixCaixa[0]) { String c = pixCaixa; c.replace("<", "&lt;"); h += "O que esta no caixa: <small style='word-break:break-all'>" + c + "</small><br>"; }
  if (pixUltimaRecusa[0]) { String c = pixUltimaRecusa; c.replace("<", "&lt;"); h += "Última recusa de cancelamento: <small style='word-break:break-all'>" + c + "</small><br>"; }
  h += "Último problema do Pix: " + String(pixUltimoProblema[0] ? pixUltimoProblema : "nenhum") + "<br>";
  h += "Motivo do último reinício: " + motivoReinicio + "<br>";
  h += "Memória livre: " + String(ESP.getFreeHeap() / 1024) + " KB de " + String(ESP.getHeapSize() / 1024) + " KB (mínimo já usado: " + String(ESP.getMinFreeHeap() / 1024) + " KB)<br>";
  h += "Chip: " + String(ESP.getChipModel()) + ", " + String(ESP.getCpuFreqMHz()) + " MHz<br>";
  h += "Temperatura do chip: " + String(temperatureRead(), 1) + " °C<br>";
  h += "Versão do programa: " + String(FIRMWARE_VERSAO) + "<br>";
  h += "Memória extra (PSRAM): " + (psramFound() ? "ligada, " + String(ESP.getFreePsram() / 1024) + " KB livres" : String("desligada")) + "<br>";
  h += "Tensão de 5 V e 3,3 V da fonte: só com multímetro<br>";
  h += "IP: " + WiFi.localIP().toString() + "<br>";
  h += "Blynk (app): " + String(Blynk.connected() ? "conectado" : "desconectado") + "<br>";
  h += "Tarefa do Pix: última atividade há " + String((agora - batimentoPix) / 1000) + " s<br>";
  h += "Tarefa do Blynk: última atividade há " + String((agora - batimentoBlynk) / 1000) + " s<br>";
  h += "Tarefa da planilha: última atividade há " + String((agora - batimentoRelatorio) / 1000) + " s<br>";
  h += "Vendas esperando envio à planilha: " + String(uxQueueMessagesWaiting(filaVendas)) + "<br>";
  h += "Último aviso de venda: " + String(textoAvisoVenda[0] ? textoAvisoVenda : "nenhum ainda") + "<br>";
  h += "Modo do bip: " + String(modoBip) + "<br>";
  h += "Liberando água: " + String(liberando ? "sim" : "não") + (liberandoManual ? " (pelo botão)" : "") + "</div>";

  h += "<div class='card'><b>Últimos eventos</b><br>";
  for (int i = 1; i <= LOG_MAX; i++) {
    int k = (logPos - i + LOG_MAX) % LOG_MAX;
    if (logEventos[k].length()) h += logEventos[k] + "<br>";
  }
  h += "</div>";

  h += "<form method='POST' action='/salvar'>";
  h += "<label>Tempo do garrafão cheio (segundos)</label><input name='tempo' type='number' step='0.5' min='1' value='" + String(tempoGarrafaoMs / 1000.0, 1) + "'>";
  h += "<label>Valor do Pix (R$)</label><input name='pix' type='number' step='0.01' min='0.01' value='" + valorPixTexto() + "'>";
  h += "<label>Espera depois da última moeda (segundos)</label><input name='espera' type='number' step='0.5' min='1' value='" + String(esperaFimMoedasMs / 1000.0, 1) + "'>";
  h += "<label><input type='checkbox' name='prop' style='width:auto' " + String(modoProporcional ? "checked" : "") + "> Vender proporcional (menos dinheiro, menos água)</label>";
  h += "<button type='submit'>Salvar</button></form>";

  h += "<div class='card'><b>Lâmpada do poste:</b> " + String(lampadaLigada ? "ACESA" : "apagada");
  if (lampadaAuto) {
    h += " (automática: acende " + hm(lampadaHoraLiga);
    if (lampadaHoraSensor >= 0) h += ", só com presença a partir das " + hm(lampadaHoraSensor);
    h += ", apaga " + hm(lampadaHoraDesliga) + ")";
  } else h += " (manual)";
  h += "<form method='POST' action='/lampada'><input type='hidden' name='l' value='" + String(lampadaLigada ? 0 : 1) + "'>";
  h += "<button>" + String(lampadaLigada ? "Apagar lâmpada" : "Acender lâmpada") + "</button></form>";
  h += "<form method='POST' action='/lampadacfg'>";
  h += "<label><input type='checkbox' name='auto' style='width:auto' " + String(lampadaAuto ? "checked" : "") + "> Automática pelo horário</label>";
  h += "<label>Acende às</label><input name='liga' type='time' value='" + hm(lampadaHoraLiga) + "'>";
  h += "<label>Apaga às</label><input name='desl' type='time' value='" + hm(lampadaHoraDesliga) + "'>";
  h += "<label>Só com sensor de presença a partir de (vazio = sem sensor)</label><input name='sens' type='time' value='" + (lampadaHoraSensor >= 0 ? hm(lampadaHoraSensor) : String("")) + "'>";
  h += "<label>Minutos acesa depois do movimento</label><input name='smin' type='number' min='1' max='60' value='" + String(sensorMinutos) + "'>";
  h += "<button>Salvar horário</button></form></div>";
  h += "<form method='POST' action='/motivos'><button>Ver motivo das recusas do Pix</button></form>";
  h += "<form method='POST' action='/teste'><button class='teste'>Testar: liberar 1 garrafão</button></form>";
  h += "<p>Ultima foto do DVR: " + fotoErro + "</p>";
  h += "<form method='POST' action='/reiniciar' onsubmit=\"return confirm('Reiniciar a placa agora?')\"><button>Reiniciar a placa</button></form>";
  h += "<p><a href='/update'>Atualizar firmware</a></p></body></html>";
  servidor.send(200, "text/html", h);
}

void salvar() {
  if (!autenticar()) return;
  float t = servidor.arg("tempo").toFloat();
  float p = servidor.arg("pix").toFloat();
  float e = servidor.arg("espera").toFloat();
  if (t >= 1 && t <= 600) tempoGarrafaoMs = (unsigned long)(t * 1000);
  if (e >= 1 && e <= 60)  esperaFimMoedasMs = (unsigned long)(e * 1000);
  if (p >= 0.01 && p <= 100 && fabs(p - valorPix) > 0.001) { valorPix = p; renovarPedido = true; }
  modoProporcional = servidor.hasArg("prop");
  salvarConfig();
  servidor.sendHeader("Location", "/");
  servidor.send(303);
}

void lampadaWeb() {
  if (!autenticar()) return;
  lampadaPedido = servidor.arg("l") == "1" ? 1 : 0;
  servidor.sendHeader("Location", "/");
  servidor.send(303);
}

void lampadaCfgWeb() {
  if (!autenticar()) return;
  lampadaAuto = servidor.hasArg("auto");
  int l = parseHM(servidor.arg("liga")), d = parseHM(servidor.arg("desl"));
  if (l >= 0) lampadaHoraLiga = l;
  if (d >= 0) lampadaHoraDesliga = d;
  int sm = servidor.arg("smin").toInt();
  String sArg = servidor.arg("sens");
  if (sArg.length() == 0) lampadaHoraSensor = -1;
  else { int se = parseHM(sArg); if (se >= 0) lampadaHoraSensor = se; }
  if (sm >= 1 && sm <= 60) sensorMinutos = sm;
  lampadaUltimoAuto = -1;
  salvarConfig();
  lampadaMudou = true;
  servidor.sendHeader("Location", "/");
  servidor.send(303);
}

void teste() {
  if (!autenticar()) return;
  adicionarTempo(tempoGarrafaoMs);
  servidor.sendHeader("Location", "/");
  servidor.send(303);
}

void paginaUpdate() {
  if (!autenticar()) return;
  servidor.send(200, "text/html",
    "<!doctype html><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'>"
    "<body style='font-family:sans-serif;padding:16px'><h2>Atualizar firmware</h2>"
    "<form method='POST' action='/update' enctype='multipart/form-data'>"
    "<input type='file' name='bin' accept='.bin'><br><br><button>Enviar</button></form></body>");
}

void reiniciarWeb() {
  if (!autenticar()) return;
  if (liberando || credito > 0) {        // nunca reinicia no meio de uma venda
    servidor.send(200, "text/html", "<meta charset='utf-8'><p>Nao reinicio agora: a agua esta saindo ou ha credito. <a href='/'>voltar</a></p>");
    return;
  }
  servidor.send(200, "text/html", "<meta charset='utf-8'><p>Reiniciando a placa. Espere 1 minuto e <a href='/'>abra de novo</a>.</p>");
  delay(800);
  reiniciarPor("reinicio pelo botao da pagina");
}

// ===== Motivo das recusas do Pix =====
// So LE no Mercado Pago os pagamentos das ultimas 6 horas. Nao cria, cancela nem altera nada.
// Roda numa tarefa a parte, para nao parar a agua nem o Pix. Nao mostra dados de quem pagou.
volatile int motivosEstado = 0;        // 0 = nunca pedido, 1 = buscando, 2 = pronto
String motivosTexto;                   // so a tarefa escreve (estado 1) e so a pagina le (estado 2)
// Junta na lista os pagamentos de uma resposta. Devolve quantos achou.
int lerMotivos(const String& resposta, String& t, String& erro) {
  JsonDocument filtro;
  const char* campos[] = {"date_created", "status", "status_detail", "transaction_amount", "payment_method_id"};
  for (const char* c : campos) filtro["results"][0][c] = true;
  JsonDocument d;
  DeserializationError e = deserializeJson(d, resposta, DeserializationOption::Filter(filtro));
  if (e) erro = String(e.c_str()) + ", " + String(resposta.length()) + " letras";
  int n = 0;                           // mesmo cortada, mostra o que deu para ler
  for (JsonObject p : d["results"].as<JsonArray>()) {
    n++;
    char valor[16]; snprintf(valor, sizeof valor, "%.2f", (double)(p["transaction_amount"] | 0.0f));
    t += String(p["date_created"] | "?") + " | R$ " + valor + " | " + String(p["payment_method_id"] | "?") +
         " | <b>" + String(p["status"] | "?") + "</b> | " + String(p["status_detail"] | "?") + "<br>";
  }
  return n;
}
void tarefaMotivos(void*) {
  {
    String t, avisos;
    int total = 0;
    for (int pagina = 0; pagina < 5; pagina++) {        // 3 por vez: respostas pequenas chegam inteiras
      int achou = -1; String erro;
      for (int tentativa = 0; tentativa < 3 && achou < 0; tentativa++) {
        if (tentativa) vTaskDelay(pdMS_TO_TICKS(1500));
        erro = "";
        WiFiClientSecure cliente; cliente.setInsecure(); cliente.setHandshakeTimeout(15);
        HTTPClient http; http.setConnectTimeout(10000); http.setTimeout(10000);
        http.begin(cliente, String("https://api.mercadopago.com/v1/payments/search?sort=date_created&criteria=desc&range=date_created&begin_date=NOW-6HOURS&end_date=NOW&limit=3&offset=") + String(pagina * 3));
        http.addHeader("Authorization", String("Bearer ") + MP_ACCESS_TOKEN);
        int codigo = http.GET();
        String resposta = codigo > 0 ? http.getString() : String("");
        http.end();
        if (codigo != 200) { erro = "codigo " + String(codigo); continue; }
        String parte;
        int n = lerMotivos(resposta, parte, erro);
        if (erro == "" || tentativa == 2) { t += parte; achou = n; }
      }
      if (erro != "") avisos += "Pagina " + String(pagina + 1) + ": " + erro + "<br>";
      if (achou < 0) break;
      total += achou;
      if (achou < 3 && erro == "") break;               // acabou a lista
    }
    if (total == 0 && avisos == "") t = "O Mercado Pago nao mostrou nenhum pagamento nas ultimas 6 horas.";
    motivosTexto = t + (avisos != "" ? "<p>Avisos:<br>" + avisos + "</p>" : String(""));
  }
  motivosEstado = 2;
  vTaskDelete(NULL);
}
void motivosWeb() {
  if (!autenticar()) return;
  if (servidor.method() == HTTP_POST) {
    if (motivosEstado != 1) {
      motivosEstado = 1;
      if (xTaskCreatePinnedToCore(tarefaMotivos, "motivos", 16384, NULL, 1, NULL, 0) != pdPASS) { motivosTexto = "Sem memoria agora. Tente de novo."; motivosEstado = 2; }
    }
    servidor.sendHeader("Location", "/motivos"); servidor.send(303);
    return;
  }
  String h = "<!DOCTYPE html><meta charset='utf-8'><meta name='viewport' content='width=device-width'>";
  if (motivosEstado == 1) h += "<meta http-equiv='refresh' content='2'>";
  h += "<body style='font-family:sans-serif;margin:16px'><h3>Pagamentos no Mercado Pago (6 horas)</h3>";
  h += motivosEstado == 1 ? String("Buscando...") : motivosEstado == 2 ? motivosTexto : String("Toque no botao para buscar.");
  h += "<form method='POST' action='/motivos'><button>Buscar de novo</button></form><a href='/'>voltar</a></body>";
  servidor.send(200, "text/html", h);
}

void configurarServidor() {
  servidor.on("/", HTTP_GET, paginaInicial);
  servidor.on("/reiniciar", HTTP_POST, reiniciarWeb);
  servidor.on("/salvar", HTTP_POST, salvar);
  servidor.on("/motivos", HTTP_GET, motivosWeb);
  servidor.on("/motivos", HTTP_POST, motivosWeb);
  servidor.on("/teste", HTTP_POST, teste);
  servidor.on("/lampada", HTTP_POST, lampadaWeb);
  servidor.on("/lampadacfg", HTTP_POST, lampadaCfgWeb);
  servidor.on("/update", HTTP_GET, paginaUpdate);
  servidor.on("/update", HTTP_POST,
    []() {
      if (!autenticar()) return;
      servidor.send(200, "text/plain", Update.hasError() ? "Falhou. Tente de novo." : "Atualizado! Reiniciando...");
      delay(1000);
      ESP.restart();
    },
    []() {
      if (!servidor.authenticate("admin", SENHA_PAGINA)) return;
      HTTPUpload& up = servidor.upload();
      gravacaoMs = millis();
      esp_task_wdt_reset();
      if (up.status == UPLOAD_FILE_START) { atualizandoFirmware = true; releDesligar(); Update.begin(UPDATE_SIZE_UNKNOWN); }
      else if (up.status == UPLOAD_FILE_WRITE) Update.write(up.buf, up.currentSize);
      else if (up.status == UPLOAD_FILE_END) Update.end(true);
      else if (up.status == UPLOAD_FILE_ABORTED) { Update.abort(); atualizandoFirmware = false; }
    });
  servidor.begin();
  MDNS.begin("mxagua");
}

// ---------------- Bip (buzzer) enquanto a água sai ----------------
// Positivo do buzzer no PINO_BUZZER, negativo no GND.
// Para testar: no Monitor Serial digite 0, 1, 2, 3 ou 4 e Enter (fica salvo).
//   0 = sem bip   1 = bip curto a cada segundo   2 = bip duplo a cada segundo
//   3 = apito contínuo   4 = bip rápido (3 por segundo)
#if CONFIG_IDF_TARGET_ESP32S3
const int PINO_BUZZER = 17;          // ESP32-S3: buzzer no GPIO 17
#else
const int PINO_BUZZER = 13;          // ESP32 comum: buzzer no GPIO 13
#endif
const int FREQ_BIP = 2500;           // tom do bip em Hz
int modoBip = 1;
unsigned long demoBipAte = 0;        // toca a demonstração até este momento
bool bipTocando = false;

void carregarBuzzer() {
  pinMode(PINO_BUZZER, OUTPUT);
  digitalWrite(PINO_BUZZER, LOW);
  Preferences m; m.begin("bip", true); modoBip = m.getInt("modo", 1); m.end();
  Serial.printf("Bip: modo %d (digite 0 a 4 no Monitor Serial para trocar)\n", modoBip);
}

bool bipDeveTocar(unsigned long t) {
  unsigned long f = t % 1000;
  switch (modoBip) {
    case 1: return f < 120;
    case 2: return f < 100 || (f >= 200 && f < 300);
    case 3: return true;
    case 4: return (t % 333) < 80;
    default: return false;
  }
}

void atualizarBuzzer() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c >= '0' && c <= '4') {
      modoBip = c - '0';
      Preferences m; m.begin("bip", false); m.putInt("modo", modoBip); m.end();
      demoBipAte = millis() + 3000;
      Serial.printf("Bip: modo %d salvo, tocando 3 s de teste\n", modoBip);
    }
  }
  unsigned long agora = millis();
  if (pedidoBip >= 0) { modoBip = pedidoBip; pedidoBip = -1; Preferences m; m.begin("bip", false); m.putInt("modo", modoBip); m.end(); demoBipAte = agora + 3000; Serial.printf("Bip: modo %d pelo painel\n", modoBip); } bool ativo = liberando || agora < demoBipAte;
  bool tocar = ativo && bipDeveTocar(agora);
  if (tocar && !bipTocando) { tone(PINO_BUZZER, FREQ_BIP); bipTocando = true; }
  if (!tocar && bipTocando) { noTone(PINO_BUZZER); digitalWrite(PINO_BUZZER, LOW); bipTocando = false; }
}

// ---------------- Setup / Loop ----------------
void setup() {
  Serial.begin(115200);
  motivoReinicio = textoMotivoBoot();
  avisarReinicio = true;
  Serial.println("Ultimo reinicio: " + motivoReinicio);
  logar("Ligou: " + motivoReinicio);
  pinMode(PINO_RELE, OUTPUT);
  pinMode(PINO_LAMPADA, OUTPUT);
  pinMode(PINO_SENSOR, INPUT_PULLUP);
  digitalWrite(PINO_LAMPADA, RELE_ATIVO_EM_LOW ? HIGH : LOW);   // começa apagada
  releDesligar();

  carregarConfig();
  carregarBuzzer();
  filaVendas = xQueueCreate(200, sizeof(Venda));

  // Recarrega as vendas que ficaram guardadas (sem internet na hora) e os totais de hoje
  {
    Preferences p; p.begin("fila", true);
    filaTail = p.getUInt("t", 0);
    filaHead = p.getUInt("h", 0);
    if (filaHead - filaTail > 200) filaTail = filaHead - 200;   // no máximo as 200 últimas
    for (uint32_t i = filaTail; i < filaHead; i++) {
      char k[12]; snprintf(k, sizeof k, "v%lu", (unsigned long)i);
      Venda v;
      if (p.getBytes(k, &v, sizeof(Venda)) == sizeof(Venda)) xQueueSend(filaVendas, &v, 0);
    }
    p.end();
    Preferences d; d.begin("dia", true);
    diaAtualTotal = d.getUInt("dia", 0);
    moedasHojeC = d.getUInt("m", 0);
    pixHojeC = d.getUInt("p", 0);
    d.end();
    if (filaHead > filaTail) Serial.printf("Vendas guardadas de antes: %lu\n", (unsigned long)(filaHead - filaTail));
  }

  pinMode(PINO_MOEDA, INPUT_PULLUP);
  pinMode(PINO_CAMPAINHA, INPUT_PULLUP);
  pinMode(PINO_BOTAO, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(PINO_MOEDA), isrMoeda, CHANGE);

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_SENHA);
  for (int i = 0; i < 40 && WiFi.status() != WL_CONNECTED; i++) delay(250);
  Serial.print("IP da maquina: "); Serial.println(WiFi.localIP());
  configTzTime("<-03>3", "a.st1.ntp.br", "pool.ntp.org");  // horário de Fortaleza

  configurarServidor();
  xTaskCreatePinnedToCore(tarefaPix, "pix", 20480, NULL, 1, NULL, 0);   // TLS (HTTPS do Mercado Pago) precisa de pilha maior
  xTaskCreatePinnedToCore(tarefaBlynk, "blynk", 8192, NULL, 1, NULL, 0);
  xTaskCreatePinnedToCore(tarefaRelatorio, "relatorio", 8192, NULL, 1, NULL, 0);
  batimentoPix = batimentoBlynk = batimentoRelatorio = millis();
  iniciarWatchdog();
  Serial.println("MX Agua iniciada. Pagina: http://mxagua.local");
}

void loop() {
  vigiar();
  servidor.handleClient();

  cuidarLampada();

  // Campainha: precisa ficar apertada 80 ms (filtra ruído do fio longo)
  if (digitalRead(PINO_CAMPAINHA) == LOW) {
    if (botaoApertadoDesde == 0) botaoApertadoDesde = millis();
    if (millis() - botaoApertadoDesde > 80 &&
        (ultimaCampainha == 0 || millis() - ultimaCampainha > INTERVALO_CAMPAINHA_MS)) {
      ultimaCampainha = millis();
      campainhaCelular = true;
      campainhaAlexa = true;
      Serial.println("Campainha!");
      logar("Campainha apertada");
    }
  } else {
    botaoApertadoDesde = 0;
  }

  portENTER_CRITICAL(&mux);
  int pix = pixPagos; pixPagos = 0;
  int novos = pulsosMoeda; pulsosMoeda = 0;
  unsigned long ultimo = ultimoPulsoMs;
  int remoto = liberarRemoto; liberarRemoto = 0;
  portEXIT_CRITICAL(&mux);

  if (pix > 0) {
    totalPix += pix;
    adicionarTempo(tempoGarrafaoMs * pix);
    for (int i = 0; i < pix; i++) registrarVenda('P', (uint32_t)(valorPix * 100 + 0.5), tempoGarrafaoMs);
  }

  // Comandos do app Blynk
  if (remoto > 0) {
    Serial.println("Liberado pelo app");
    adicionarTempo(tempoGarrafaoMs * remoto);
    for (int i = 0; i < remoto; i++) registrarVenda('A', 0, tempoGarrafaoMs);
  }
  if (pararRemoto) {
    pararRemoto = false;
    if (liberando) { encerrarManual(); releDesligar(); liberando = false; Serial.println("Parado pelo app"); }
  }
  if (salvarRemoto) { salvarRemoto = false; salvarConfig(); }

  if (novos > 0) {
    credito += novos;
    totalMoedasPulsos += novos;
    Serial.printf("Moeda: credito = %d pulsos (R$ %.2f)\n", credito, credito * 0.25);
  }

  if (credito >= PULSOS_GARRAFAO) {
    int garrafoes = credito / PULSOS_GARRAFAO;
    adicionarTempo(tempoGarrafaoMs * garrafoes);
    registrarVenda('M', garrafoes * PULSOS_GARRAFAO * 25, tempoGarrafaoMs * garrafoes);
    credito -= garrafoes * PULSOS_GARRAFAO;
  }

  // Botão do pino 8 (PINO_BOTAO): liga/desliga a água manualmente.
  // Precisa ficar apertado 50 ms (filtra ruído). Um toque liga, outro toque desliga.
  static unsigned long botaoDesde = 0;
  static bool botaoAntes = false;
  bool botaoPressionado = false;
  if (digitalRead(PINO_BOTAO) == LOW) {
    if (botaoDesde == 0) botaoDesde = millis();
    if (millis() - botaoDesde > 50) botaoPressionado = true;
  } else {
    botaoDesde = 0;
  }
  if (botaoPressionado && !botaoAntes) {          // acabou de apertar
    if (liberando) {
      encerrarManual();
      releDesligar();
      liberando = false;
      Serial.println("Agua desligada pelo botao.");
      logar("Botao: agua desligada");
    } else {
      liberandoManual = true;
      inicioManual = millis();
      liberando = true;
      inicioLiberacao = millis();
      duracaoLiberacao = tempoGarrafaoMs;
      releLigar();
      Serial.println("Agua ligada pelo botao (tempo de um garrafao).");
      logar("Botao: agua ligada");
    }
  }
  botaoAntes = botaoPressionado;

  if (modoProporcional && credito > 0 &&
      ((liberando && millis() - ultimo >= 500) || millis() - ultimo >= esperaFimMoedasMs)) {
    unsigned long ms = (tempoGarrafaoMs / PULSOS_GARRAFAO) * credito;
    adicionarTempo(ms);
    registrarVenda('M', credito * 25, ms);
    credito = 0;
  }

  if (liberando && millis() - inicioLiberacao >= duracaoLiberacao) {
    encerrarManual();
    releDesligar();
    liberando = false;
    Serial.println("Agua desligada.");
  }

  atualizarBuzzer();
  delay(2);
}

/*
  ===================== COMO CONFIGURAR O BLYNK =====================
  (serve para LIBERAR ou PARAR a água de longe, olhando pela câmera)
  1. Baixe o app "Blynk IoT" no celular e crie uma conta (plano grátis serve).
  2. No site blynk.cloud vá em Developer Zone > Templates > New Template.
     Nome: MX Agua | Hardware: ESP32 | Conexão: WiFi.
  3. Aba Datastreams > New Datastream > Virtual Pin:
       V0  Liberar      Integer  0 a 1
       V1  Tempo        Double   1 a 300   (segundos)
       V2  Valor Pix    Double   0.5 a 20
       V3  Proporcional Integer  0 a 1
       V4  Parar        Integer  0 a 1
       V5  Status       String   (V16: leva tambem o diagnostico para a pagina do app)
       V6  Moedas R$    Double   0 a 100000
       V7  Total Pix    Integer  0 a 100000
       V8  Lampada      Integer  0 a 1
       V9  Lampada auto Integer  0 a 1
       V10 Hora acende  Integer  0 a 23
       V11 Hora apaga   Integer  0 a 23
       V12 Hora sensor  Integer  -1 a 23
       V13 Min sensor   Integer  1 a 60
  4. Salve. Vá em Devices > New Device > From template > MX Agua.
     Copie as 3 linhas BLYNK_TEMPLATE_ID, BLYNK_TEMPLATE_NAME e
     BLYNK_AUTH_TOKEN para o topo deste código.
  5. No app Blynk, abra o dispositivo, entre no modo de edição e adicione:
       Botão no V0, modo PUSH  -> "Liberar garrafão"
       Botão no V4, modo PUSH  -> "Parar água"
       Slider/Step no V1       -> tempo
       Step no V2, passo 0.25  -> valor do Pix
       Switch no V3            -> proporcional
       Label no V5, V6 e V7    -> status e totais
       Switch no V8            -> "Lâmpada do poste"
       Switch no V9            -> "Lâmpada automática"
       Step no V10 e no V11    -> horas de acender e apagar
       Step no V12             -> a partir de que hora só acende com presença
       Step no V13             -> minutos acesa depois do movimento
  6. Grave o código na ESP32. Quando ela conectar, fica online no app.

  AVISOS DE TRAVAMENTO E INTERNET (Blynk):
  a. No template MX Agua, aba Events & Notifications, crie mais dois eventos,
     com notificação Push ligada:
       Nome: Reiniciou         | Event Code: reiniciou
       Nome: Internet voltou   | Event Code: internet_voltou
  b. Ainda nessa aba, abra o evento de sistema "Offline" (já vem pronto),
     ligue as notificações e marque Push. Em "Offline Ignore Period" coloque
     5 minutos: assim só avisa se ficar fora mais que isso (evita alarme falso).
     Esse aviso vem do servidor do Blynk, então chega mesmo com a máquina sem
     energia ou sem internet.

  CAMPAINHA NO CELULAR (Blynk):
  7. No template MX Agua, aba Events & Notifications > Add New Event:
       Nome: Campainha   |  Event Code: campainha  (exatamente assim)
       Tipo: Warning. Na aba Notifications, ligue "Enable notifications"
       e marque Push para você. Salve o template.
  8. No celular, deixe as notificações do app Blynk liberadas.
     Dica: em Notifications dá para escolher um som "crítico" (toca alto).

  CAMPAINHA NA ALEXA (Voice Monkey):
  9. No app Alexa, ative a skill "Voice Monkey" e vincule a conta.
  10. No site voicemonkey.io (painel), crie um Device (ex.: "campainha agua").
  11. No app Alexa: Rotinas > + > Quando isto acontecer: Casa inteligente >
      "campainha agua" > Adicionar ação: Alexa diz > Personalizado:
      "Atenção, tem cliente na máquina de água" > escolha o Echo > Salvar.
  12. No painel do Voice Monkey, em API / Playground, escolha o device e
      gere o link de "trigger". Copie o link completo e cole em URL_ALEXA.
  ====================================================================
*/
