 #include <WiFi.h>      
#include <LittleFS.h>  
#include <WebServer.h>
#include <ServoEasing.hpp>  
#include "RobDucRFID.h"   // leitores RFID (inclui SPI e MFRC522)
#include "DisplayLcd.h"
#include "FitaLed.h"
#include "BuzzerPassivo.h"


// ===================================================================
// CONFIGURAÇÃO WI-FI
// ===================================================================
const char* ssid_ap     = "RobotEduc";   
const char* password_ap = "Esdeath_";         

WebServer server(80);

// ===================================================================
// FITA LED ENDEREÇÁVEL (WS2811) - indica o estado do braço
// Para mudar cor, efeito ou tempos, altere SÓ as constantes abaixo.
//
// Cores  : COR_ROXO, COR_VERMELHO, COR_VERDE, COR_AMARELO, COR_AZUL, COR_ROSA
// Efeitos: ACAO_PISCAR (todos piscam juntos), ACAO_COBRINHA, ACAO_ALTERNADO, ACAO_FIXO
// ===================================================================
const uint8_t PINO_FITA     = 12;   // pino de dados da fita
const uint8_t NUM_LEDS_FITA = 56;   // quantidade de LEDs
const uint8_t BRILHO_FITA   = 80;   // 0 a 255

// Braço se movimentando / executando um processo
const CorFita  COR_BRACO_MOVENDO    = COR_VERMELHO;
const AcaoFita EFEITO_BRACO_MOVENDO = ACAO_COBRINHA;

// Braço parado
const CorFita  COR_BRACO_PARADO    = COR_VERDE;
const AcaoFita EFEITO_BRACO_PARADO = ACAO_COBRINHA;

// Movimento manual (sliders da página): a fita fica vermelha enquanto chegam
// comandos e por mais este tempo depois do último comando
const unsigned long TEMPO_SLIDER_MS = 700UL;

FitaLed fita(NUM_LEDS_FITA, PINO_FITA);
unsigned long ultimo_comando_manual_ms = 0;   // último /set-servo recebido
bool comando_manual_recebido = false;
int  fita_estado_anterior = -1;               // só para o aviso no Monitor Serial

// ===================================================================
// BUZZER (passivo, ligado por transistor NPN BC548 + resistor de 1k na base)
//   - ao ligar o sistema: 3 bipes e silêncio
//   - enquanto um processo de guardar ou retirar peças roda: toca o ritmo do tema do Mario
//     (repetindo se o processo durar mais que a música); silêncio quando o processo termina
//   - volta a tocar só quando um novo processo começar
// ===================================================================
const uint8_t PINO_BUZZER = 2;
const bool BUZZER_ATIVO_EM_HIGH = true;   // true com transistor NPN (HIGH na base liga o buzzer)
BuzzerPassivo buzzer(PINO_BUZZER, BUZZER_ATIVO_EM_HIGH);
bool buzzer_partida_concluida = false;    // true depois dos 3 bipes da partida
// Controlados pela página Configuração (botões Ligar / Desligar). volatile: são lidos pela
// tarefaBuzzer() e alterados pelas rotas do servidor.
volatile bool buzzer_habilitado = true;   // false = buzzer mudo (nenhum som, nem o Mario)
volatile bool buzzer_confirmando = false; // true = tocando os 3 bipes de confirmação do "Ligar"

// ===================================================================
// LEITORES RFID: 11 x RC522 + multiplexador CD74HC4067
// Toda a leitura é feita pela biblioteca RobDucRFID (RobDucRFID.h / .cpp).
// Os pinos padrão da biblioteca são os mesmos da sua montagem:
//   CD4067: S0=32  S1=33  S2=27  S3=21  SIG=5 (chip select)  EN/INH = GND
//   SPI:    SCK=16  MISO=34  MOSI=17
//   Canais C0..C8  = posições 1 a 9 (gavetas do armário)
//   Canal  C9      = posição 10 (E - Entrega)
//   Canal  C10     = posição 11 (C - Coleta)
//   Cada SDA com pull-up de 10k para 3,3 V.
// ===================================================================
LeitorRFID rfid;

// ===================================================================
// MEMÓRIA NA RAM (SRAM) - 11 POSIÇÕES X 7 EIXOS
// Colunas: 0=Base, 1=Ombro, 2=Cotovelo, 3=Pulso_X, 4=Pulso_Y, 5=Garra, 6=Rotação
//
// Linhas 1 a 9  : gavetas do armário.
// Linha 10 (E)  : ENTREGA - onde o braço deixa a peça ao RETIRAR do armário.
// Linha 11 (C)  : COLETA  - de onde o braço pega a peça para GUARDAR no armário.
// As 11 posições têm leitor RFID (canal C0..C10 = posição 1..11).
//
// Cada linha é a pose de APROXIMAÇÃO: o ponto MAIS PRÓXIMO possível do armário,
// SEM entrar no espaço onde a peça fica. É ajustada e salva pela página
// ajuste_garra.html. O ponto exato da peça fica em POSE_PECA (mais abaixo, no código).
// A sequência de guardar/retirar (etapa futura) decide O QUE a garra faz
// (abrir/fechar), usando garra_aberta e garra_fechada.
// A coluna 5 (Garra) fica aqui apenas como valor de referência.
// ===================================================================
const int NUM_POSICOES_ARMARIO = 9;    // gavetas do armário (posições 1 a 9)
const int NUM_POSICOES_AJUSTE  = 11;   // gavetas + Entrega + Coleta
const int NUM_LEITORES_RFID    = 11;   // um leitor por posição (canais C0..C10)

const int IDX_ENTREGA = 9;             // posição 10 (E) = índice 9
const int IDX_COLETA  = 10;            // posição 11 (C) = índice 10

int memoria_ram_armario[11][7] = {
  {58, 101, 96, 131, 30, 90, 150},   // Posicao 1 ok ajustada: ok mais cai as vezes
  {79, 97, 107, 132, 90, 90, 84},    // Posicao 2 ok excelente perfeito
  {109, 104, 108, 147, 115, 90,57},  // Posicao 3 ok excelente pefeito
  {57, 112, 121, 163, 63, 90, 117},   // Posicao 4 ok
  {78, 111, 117, 151, 84, 90, 90},    // Posicao 5 ok ok
  {110, 110, 121, 154, 108, 90, 62},  // Posicao 6 ok ok
  {57, 126, 123, 175, 73, 90, 112},   // Posicao 7 ok ok
  {79, 125, 129, 165, 86, 90, 84},    // Posicao 8 ok perfeita
  {109, 125, 122, 170, 98, 90, 65},  // Posicao 9 ok ok
  {19, 135, 109, 168, 102, 90, 52},            // Posicao 10 (E - Entrega): ok ajustar a altura da  pose final e da aproximação
  {160, 126, 141, 175, 79, 90, 116}             // Posicao 11 (C - Coleta): ok ok
};

// O estado de cada posição (ocupada/livre) vem da biblioteca:
//   rfid.peca_presente[i], rfid.uid_texto[i], rfid.leitor_ok[i]  (i = 0..10)

// ===================================================================
// DEBUG DO RFID: true = a biblioteca escreve cada passo no Monitor Serial
// (útil para testar; depois de validar, coloque false)
// ===================================================================
const bool DEBUG_RFID = true;

// Filtro de presença: a peça só passa a "livre" depois de a tag ficar este tempo SEGUIDO
// sem ser detectada. Se o sensor perder e achar a tag de novo antes disso, nada muda.
const unsigned long TEMPO_CONFIRMAR_LIVRE_MS = 2500;

// ===================================================================
// DISPLAYS LCD 16x2 (I2C): um no ponto de COLETA e outro no ponto de ENTREGA
// Cada LCD mostra o NOME do produto da peça que o sensor RFID daquele ponto está
// vendo, mais as mensagens do processo (guardar na coleta / retirar na entrega).
// Cada linha tem no máximo 16 caracteres e fica centralizada.
// Sem acentos nos textos: o LCD não mostra acentos.
// Não bloqueante: o loop() chama atualizarDisplays() e o LCD só é redesenhado quando o texto muda.
// ===================================================================
const int PINO_I2C_SDA = 22;
const int PINO_I2C_SCL = 15;

// Endereços dos LCDs. Os dois precisam ter endereços diferentes: no módulo I2C de UM dos LCDs,
// ligue com um pingo de solda os dois pontos marcados A0 (o endereço dele fica 1 número menor).
//   LCD_ENDERECO_AUTOMATICO = true : o código procura os dois LCDs sozinho na partida
//        (não precisa saber o endereço). O LCD com o A0 soldado é o que tem o MENOR endereço.
//   LCD_ENDERECO_AUTOMATICO = false: usa os endereços ENDERECO_LCD_COLETA / ENDERECO_LCD_ENTREGA.
const bool LCD_ENDERECO_AUTOMATICO   = true;
const bool LCD_A0_SOLDADO_NA_ENTREGA = false;   // true: o A0 foi soldado no LCD da ENTREGA; false: no da COLETA
const uint8_t ENDERECO_LCD_COLETA  = 0x27;     // só usados se LCD_ENDERECO_AUTOMATICO = false
const uint8_t ENDERECO_LCD_ENTREGA = 0x26;

// ----- CADASTRO DOS PRODUTOS (edite AQUI para cadastrar ou trocar um produto) -----
// uid : ID da tag, no mesmo formato do Monitor Serial (ex.: "04:A3:5B:6E")
// nome: texto mostrado no LCD (até 16 caracteres, sem acentos)
// Tag que não estiver na lista: o LCD mostra "Sem cadastro" na primeira linha e o ID da
// tag na segunda. Copie esse ID para cá (com ou sem os dois-pontos, tanto faz).
struct Produto {
  const char* uid;
  const char* nome;
};

const Produto PRODUTOS[] = {
  { "11:9A:C1:89", "Esdeath"   },   // EXEMPLO: troque pelo ID real da tag
  { "01:A6:B2:89", "Akame"   },   
  { "31:CF:BB:89", "Teclado" }, 
  { "C3:B7:A9:1B", "Shinobu" }, 
  { "91:8C:E4:89", "Maomao" }, 
  { "11:A8:F4:89", "Chisato" }, 
  { "81:19:71:27", "Caixa" }, 
  { "81:CC:C0:89", "Fone" }, 
  { "F1:0F:BF:89", "Mouse" },   
};
const int NUM_PRODUTOS = sizeof(PRODUTOS) / sizeof(PRODUTOS[0]);

// ----- TEXTOS (cada um com até 16 caracteres) -----
const char* const TXT_PRODUTO         = "Produto:";
const char* const TXT_SEM_CADASTRO    = "Sem cadastro";
const char* const TXT_COLETA          = "Coleta";
const char* const TXT_ENTREGA         = "Entrega";
const char* const TXT_SEM_PECA        = "Sem peca";
const char* const TXT_LEITOR_ERRO     = "Leitor com erro";
const char* const TXT_ARMAZ_L1        = "Armazenamento";    // processo de armazenamento iniciado
const char* const TXT_ARMAZ_L2        = "iniciado";
const char* const TXT_RETIRADA_L1     = "Retirada";         // processo de retirada iniciado
const char* const TXT_RETIRADA_L2     = "iniciada";
const char* const TXT_FINAL_L1        = "Processo";         // processo finalizado
const char* const TXT_FINAL_L2        = "finalizado";

// ----- TEMPOS -----
const unsigned long TEMPO_MSG_GUARDADO_MS        = 4000;   // "nome / Guardado: pos. N"
const unsigned long TEMPO_MSG_INICIO_RETIRADA_MS = 3000;   // "Retirada iniciada" ao clicar em Trazer
const unsigned long TEMPO_MSG_FINAL_MS           = 5000;   // "Processo finalizado" e avisos de fim
// Ao GUARDAR, "Processo finalizado" só aparece se o usuário pediu pelo menos esta quantidade de peças
const int MIN_PECAS_MSG_FINALIZADO_GUARDAR = 2;
const unsigned long INTERVALO_DISPLAY_MS = 100;            // de quanto em quanto tempo os LCDs são conferidos

// MODO TESTE DA IDENTIFICAÇÃO:
//   true : cada LCD mostra SÓ o que o sensor dele está vendo ("Produto:" + nome da peça, ou "Sem peca"),
//          ignorando qualquer processo e qualquer mensagem de processo. Use para testar só os sensores.
//   false: modo normal, com as mensagens dos processos de guardar e retirar (elas têm prioridade
//          sobre o nome enquanto estão na tela).
const bool LCD_SO_IDENTIFICACAO = false;

DisplayLcd lcdColeta;
DisplayLcd lcdEntrega;

enum { TELA_COLETA, TELA_ENTREGA, NUM_TELAS };

// Mensagem temporária de cada tela (tem prioridade sobre todo o resto até acabar o tempo)
char lcd_msg_linha1[NUM_TELAS][17];
char lcd_msg_linha2[NUM_TELAS][17];
unsigned long lcd_msg_ate_ms[NUM_TELAS] = {0, 0};
bool lcd_msg_ativa[NUM_TELAS] = {false, false};

bool lcd_armazenando = false;          // true entre pegar a peça na coleta e guardá-la na gaveta
bool lcd_retirando   = false;          // true enquanto o processo de retirada roda
char nome_peca_atual[17] = "Peca";     // nome da peça que está sendo guardada (lido na coleta)
char ultimo_uid_sem_cadastro[32] = ""; // só para avisar uma vez no Serial
unsigned long ultima_atualizacao_lcd_ms = 0;
unsigned long lcd_aviso_ate_ms = 0;    // enquanto millis() < isto, o aviso de partida fica na tela

// Procura os LCDs na linha I2C: módulos PCF8574 (0x20 a 0x27) e PCF8574A (0x38 a 0x3F).
// Preenche "enderecos" em ordem crescente e devolve quantos achou.
int procurarLcds(uint8_t* enderecos, int maximo) {
  int n = 0;
  for (uint8_t a = 0x20; a <= 0x3F && n < maximo; a++) {
    if (a > 0x27 && a < 0x38) continue;
    Wire.beginTransmission(a);
    if (Wire.endTransmission() == 0) enderecos[n++] = a;
  }
  return n;
}

// Compara dois IDs ignorando maiúsculas/minúsculas e os dois-pontos: "04:A3:5B:6E" = "04a35b6e"
bool uidIgual(const char* a, const char* b) {
  while (true) {
    while (*a == ':') a++;
    while (*b == ':') b++;
    if (*a == '\0' || *b == '\0') return *a == *b;
    if (toupper((unsigned char)*a) != toupper((unsigned char)*b)) return false;
    a++;
    b++;
  }
}

// Nome cadastrado para o ID da tag, ou nullptr se não estiver na lista
const char* nomeDoProduto(const char* uid) {
  for (int i = 0; i < NUM_PRODUTOS; i++) {
    if (uidIgual(PRODUTOS[i].uid, uid)) return PRODUTOS[i].nome;
  }
  return nullptr;
}

// Avisa no Monitor Serial (uma vez por tag) que a tag não está na lista
void avisarSemCadastro(const char* uid) {
  if (strcmp(uid, ultimo_uid_sem_cadastro) != 0) {
    strncpy(ultimo_uid_sem_cadastro, uid, sizeof(ultimo_uid_sem_cadastro) - 1);
    Serial.printf("• Tag sem cadastro: %s (copie este ID para a tabela PRODUTOS)\n", uid);
  }
}

// Nome para usar nas mensagens ("Sem cadastro" se a tag não está na lista)
const char* nomeParaExibir(const char* uid) {
  const char* nome = nomeDoProduto(uid);
  if (nome != nullptr) return nome;
  avisarSemCadastro(uid);
  return TXT_SEM_CADASTRO;
}

// ID da tag em até 16 caracteres para o LCD: com ":" se couber ("04:A3:5B:6E"), senão sem ":"
void idParaLcd(const char* uid, char* saida) {
  if (strlen(uid) <= 16) {
    strcpy(saida, uid);
    return;
  }
  int n = 0;
  for (const char* p = uid; *p != '\0' && n < 16; p++) {
    if (*p != ':') saida[n++] = *p;
  }
  saida[n] = '\0';
}

// Mostra a peça que o sensor está vendo:
//   cadastrada     -> "Produto:" e o nome
//   sem cadastro   -> "Sem cadastro" e o ID da tag (copie para a tabela PRODUTOS)
void mostrarProdutoNoLcd(DisplayLcd& lcd, const char* uid) {
  const char* nome = nomeDoProduto(uid);
  if (nome != nullptr) {
    lcd.mostrar(TXT_PRODUTO, nome);
    return;
  }
  avisarSemCadastro(uid);
  char id[17];
  idParaLcd(uid, id);
  lcd.mostrar(TXT_SEM_CADASTRO, id);
}

void lcdMensagem(int tela, const char* l1, const char* l2, unsigned long duracao_ms) {
  strncpy(lcd_msg_linha1[tela], l1, 16);  lcd_msg_linha1[tela][16] = '\0';
  strncpy(lcd_msg_linha2[tela], l2, 16);  lcd_msg_linha2[tela][16] = '\0';
  lcd_msg_ate_ms[tela] = millis() + duracao_ms;
  lcd_msg_ativa[tela] = true;
}

// ---- Eventos chamados pelos processos ----

// GUARDAR: o braço vai pegar uma peça na coleta. Guarda o nome dela (o sensor da coleta
// deixa de ver a tag assim que o braço a pega).
void lcdArmazenamentoIniciado() {
  if (rfid.leitor_ok[IDX_COLETA] && rfid.peca_presente[IDX_COLETA]) {
    strncpy(nome_peca_atual, nomeParaExibir(rfid.uid_texto[IDX_COLETA]), 16);
    nome_peca_atual[16] = '\0';
  } else {
    strcpy(nome_peca_atual, "Peca");
  }
  lcd_armazenando = true;
  lcd_msg_ativa[TELA_COLETA] = false;   // cancela a mensagem "guardado" da peça anterior
}

// GUARDAR: a peça foi solta na gaveta "posicao" (1 a 9)
void lcdPecaGuardada(int posicao) {
  lcd_armazenando = false;
  char l2[24];
  snprintf(l2, sizeof(l2), "Guardado: pos. %d", posicao);
  lcdMensagem(TELA_COLETA, nome_peca_atual, l2, TEMPO_MSG_GUARDADO_MS);
}

// RETIRAR: o usuário clicou em Trazer
void lcdRetiradaIniciada() {
  lcd_retirando = true;
  lcdMensagem(TELA_ENTREGA, TXT_RETIRADA_L1, TXT_RETIRADA_L2, TEMPO_MSG_INICIO_RETIRADA_MS);
}

// Fim de qualquer processo (o braço já voltou para a HOME)
void lcdProcessoFinalizado(bool retirada, const char* motivo, int pecasPedidas) {
  int tela = retirada ? TELA_ENTREGA : TELA_COLETA;
  lcd_armazenando = false;
  lcd_retirando = false;

  if (strcmp(motivo, "concluido") == 0) {
    if (retirada || pecasPedidas >= MIN_PECAS_MSG_FINALIZADO_GUARDAR) {
      lcdMensagem(tela, TXT_FINAL_L1, TXT_FINAL_L2, TEMPO_MSG_FINAL_MS);
    }
  } else if (strcmp(motivo, "parado_pelo_usuario") == 0) {
    lcdMensagem(tela, "Processo", "parado", TEMPO_MSG_FINAL_MS);
  } else if (strcmp(motivo, "armario_cheio") == 0) {
    lcdMensagem(tela, "Armario", "cheio", TEMPO_MSG_FINAL_MS);
  } else if (strcmp(motivo, "sem_peca_coleta") == 0) {
    lcdMensagem(tela, "Sem peca", "na coleta", TEMPO_MSG_FINAL_MS);
  } else if (strcmp(motivo, "pose_peca_indefinida") == 0) {
    lcdMensagem(tela, "Erro:", "pose indefinida", TEMPO_MSG_FINAL_MS);
  }
}

// ---- Desenho de cada tela (prioridade: mensagem temporária > processo > sensor) ----
void desenharColeta() {
  if (!LCD_SO_IDENTIFICACAO && lcd_msg_ativa[TELA_COLETA]) {
    if ((long)(millis() - lcd_msg_ate_ms[TELA_COLETA]) < 0) {
      lcdColeta.mostrar(lcd_msg_linha1[TELA_COLETA], lcd_msg_linha2[TELA_COLETA]);
      return;
    }
    lcd_msg_ativa[TELA_COLETA] = false;
  }

  if (!LCD_SO_IDENTIFICACAO && lcd_armazenando) {         // peça em processo de armazenamento
    lcdColeta.mostrar(TXT_ARMAZ_L1, TXT_ARMAZ_L2);
    return;
  }
  if (!rfid.leitor_ok[IDX_COLETA]) {
    lcdColeta.mostrar(TXT_COLETA, TXT_LEITOR_ERRO);
  } else if (rfid.peca_presente[IDX_COLETA]) {            // sensor identificou a peça
    mostrarProdutoNoLcd(lcdColeta, rfid.uid_texto[IDX_COLETA]);
  } else {
    lcdColeta.mostrar(TXT_COLETA, TXT_SEM_PECA);
  }
}

void desenharEntrega() {
  if (!LCD_SO_IDENTIFICACAO && lcd_msg_ativa[TELA_ENTREGA]) {
    if ((long)(millis() - lcd_msg_ate_ms[TELA_ENTREGA]) < 0) {
      lcdEntrega.mostrar(lcd_msg_linha1[TELA_ENTREGA], lcd_msg_linha2[TELA_ENTREGA]);
      return;
    }
    lcd_msg_ativa[TELA_ENTREGA] = false;
  }

  if (!rfid.leitor_ok[IDX_ENTREGA]) {
    lcdEntrega.mostrar(TXT_ENTREGA, TXT_LEITOR_ERRO);
  } else if (rfid.peca_presente[IDX_ENTREGA]) {           // sensor identificou a peça entregue
    mostrarProdutoNoLcd(lcdEntrega, rfid.uid_texto[IDX_ENTREGA]);
  } else if (!LCD_SO_IDENTIFICACAO && lcd_retirando) {    // retirada rodando, peça ainda não chegou
    lcdEntrega.mostrar(TXT_RETIRADA_L1, TXT_RETIRADA_L2);
  } else {
    lcdEntrega.mostrar(TXT_ENTREGA, TXT_SEM_PECA);
  }
}

// Chamada a cada volta do loop(); confere os LCDs a cada INTERVALO_DISPLAY_MS
void atualizarDisplays() {
  if (millis() < lcd_aviso_ate_ms) return;                 // aviso de partida na tela
  if (millis() - ultima_atualizacao_lcd_ms < INTERVALO_DISPLAY_MS) return;
  ultima_atualizacao_lcd_ms = millis();
  desenharColeta();
  desenharEntrega();
}

// ===================================================================
// PINOS E VARIÁVEIS DOS SERVOS (7 EIXOS) 90, 89, 130, 131, 90, 90, 90
// ===================================================================
const int base = 4; 
int posicao_atual_servo_1 = 90; 

const int Ombro_1 = 13; 
int posicao_atual_servo_2 = 89; 

const int Ombro_2 = 14; 
int posicao_atual_servo_3 = 89; 

const int cotovelo = 18; 
int posicao_atual_servo_4 = 130; 

const int pulso_vertical = 19; 
int posicao_atual_servo_5 = 131; 

const int pulso_horizontal = 23; 
int posicao_atual_servo_6 = 90; 

const int garra = 25; 
int posicao_atual_servo_7 = 15; 

const int pino_rotacao = 26; 
int posicao_atual_servo_8 = 90; 

ServoEasing servo_1, servo_2, servo_3, servo_4, servo_5, servo_6, servo_7, servo_8;

// Intervalo entre a ligação de um servo e o próximo na partida (ms).
// Evita que todos os servos puxem corrente no mesmo instante.
// Aumente se a fonte dos servos oscilar; diminua para o último servo receber sinal mais cedo.
const unsigned int INTERVALO_ATTACH_MS = 50;

// ===================================================================
// SEQUÊNCIA AUTOMÁTICA (GUARDAR / RETIRAR)
// GUARDAR já está implementada (página processo.html). RETIRAR ainda não.
// ===================================================================

// Ângulos da garra usados pela sequência automática.
// Valem para TODAS as posições (as peças têm tamanho fixo).
// São ajustados na página de ajuste ("Calibração da garra") e ficam na RAM:
// ao reiniciar o ESP32 voltam aos valores abaixo. Depois de calibrar, copie
// os números que aparecem no Monitor Serial para cá.
int garra_aberta  = 5;   // CALIBRAR pela página
int garra_fechada = 100;    // CALIBRAR pela página

// Trava do modo automático.
//   false (padrão): sliders e Salvar funcionam normalmente, como hoje.
//   true: o ESP32 recusa /set-servo, /salvar-posicao e /salvar-garra (resposta 409),
//         para a página não disputar os servos com a sequência.
// O movimento até uma posição e o processo de guardar ligam esta trava
// e a desligam no fim (inclusive se o processo terminar por erro).
bool modo_automatico_ativo = false;

// -------------------------------------------------------------------
// RETIRAR (página armario.html): JÁ IMPLEMENTADA mais abaixo (PROCESSO DE RETIRAR PEÇAS).
//  - Vai até a aproximação da gaveta, avança até POSE_PECA, fecha (garra_fechada),
//    recua, vai à ENTREGA (linha 10) e abre (garra_aberta).
// -------------------------------------------------------------------


// ===================================================================
// POSE DA PEÇA (definida AQUI no código; NÃO é ajustada pelo site)
//
// Para cada posição, a pose do braço quando a PEÇA está assentada ali.
//   GUARDAR : o braço chega pela pose de aproximação (a salva no site), avança
//             até esta pose e solta a peça.
//   RETIRAR : idem, mas fecha a garra e pega a peça.
// Mesma ordem das colunas de memoria_ram_armario:
//   {Base, Ombro, Cotovelo, Pulso_X, Pulso_Y, (Garra: não usada), Rotação}
// Valores de 5 a 175. Linha com Base = 0  ->  pose NÃO definida
// (a sequência não avança além da pose de aproximação).
// Para descobrir os números, leve o braço até a peça pelos sliders e abra /pose-atual.
// ===================================================================
const int POSE_PECA[11][7] = {
  {58, 114, 83, 131, 30, 90, 150},   // Posicao 1 ok ajustada: ok???
  {79, 113, 93, 122, 90, 90, 84},    // Posicao 2 ok perfeito 
  {107, 116, 93, 138, 116, 90, 57},  // Posicao 3 ok ok
  {56, 125, 99, 151, 63, 90, 117},   // Posicao 4 ok ok
  {78, 122, 104, 150, 84, 90, 90},    // Posicao 5 okok 
  {110, 127, 102, 159, 108, 90, 62},  // Posicao 6 ok ok
  {57, 138, 98, 162, 67, 90, 120},   // Posicao 7 ok ok
  {79, 132, 108, 159, 86, 90, 84},    // Posicao 8 ok perfeita
  {109, 137, 104, 161, 97, 90, 66},  // Posicao 9 ok ok
   {19, 135, 109, 168, 102, 90, 52},           // Posicao 10 (E - Entrega): ok
  {160, 133, 117, 166, 76, 90, 122}             // Posicao 11 (C - Coleta): ok
};

/*int memoria_ram_armario[11][7] = {
  {59, 106, 92, 127, 14, 90, 159},   // Posicao 1 ok 
  {78, 99, 107, 128, 90, 90, 84},    // Posicao 2 ok ok ajustar somente pose (deixar um pouco mais alta)
  {109, 104, 110, 140, 116, 90,57},  // Posicao 3 ok ok só esbarra um pouco mais deixa a peça e retira sem deixar cair
  {57, 111, 110, 142, 56, 90, 128},   // Posicao 4 ok ajustar a aproximação ela está perto alto demais
  {78, 109, 121, 154, 86, 90, 90},    // Posicao 5 ok ajustar a aproximação ela está perto alto demais
  {111, 113, 121, 163, 112, 90, 57},  // Posicao 6 ok ok não precisa ajustar nada aproxmição e pose ok
  {54, 124, 116, 159, 65, 90, 124},   // Posicao 7 ok peça caindo ajustar todas 
  {78, 125, 129, 165, 86, 90, 82},    // Posicao 8 ok posiçoes boas porem peça caindo
  {109, 125, 122, 170, 98, 90, 65},  // Posicao 9 ok ok ok
  {17, 135, 117, 171, 102, 90, 52},            // Posicao 10 (E - Entrega): ok ajustar a altura da  pose final e da aproximação
  {160, 126, 141, 175, 79, 90, 116}             // Posicao 11 (C - Coleta): ok ok
};
*/


// true se a posição idx (0..10) tem pose da peça definida em POSE_PECA
bool posePecaDefinida(int idx) {
  return idx >= 0 && idx < 11 && POSE_PECA[idx][0] >= 5;
}

// ===================================================================
// MOVIMENTO ATÉ UMA POSIÇÃO SALVA (clique na página de ajuste)
//
// ROTA:  posição atual  ->  HOME  ->  posição clicada
//   O braço SEMPRE passa pela HOME antes de ir até a posição
//   (se já estiver na HOME, esse primeiro trecho termina na hora).
//
// ORDEM DOS EIXOS em cada trecho (3 fases):
//   IDA   (HOME -> posição): 1º a BASE, sozinha;
//                            2º a garra se orienta (pulso_y + rotação), braço recolhido;
//                            3º ombro + cotovelo + pulso_x juntos (estende até a pose).
//   VOLTA (posição -> HOME): 1º ombro + cotovelo + pulso_x juntos (a garra sai da gaveta);
//                            2º pulso_y + rotação voltam;
//                            3º a BASE.
//         (ordem inversa de propósito: girar a base com a garra ainda dentro
//          da gaveta bateria na estrutura do armário)
// "Juntos" = os eixos saem e chegam ao mesmo tempo.
//
// Existe também o trecho DIRETO (usado só pela sequência de guardar): todos os
// eixos juntos, de uma pose para outra próxima (aproximação <-> POSE_PECA).
//
// Tudo não bloqueante (a ServoEasing move os servos sozinha; o código só espera terminarem).
// A garra NÃO se move nesses trechos (ela é movida pela sequência de guardar/retirar,
// com garra_aberta / garra_fechada).
// ===================================================================
// VELOCIDADE DOS MOVIMENTOS AUTOMÁTICOS (cliques na página, guardar e retirar, incluindo a garra).
// Os servos vão DIRETO ao destino pela biblioteca ServoEasing (startEaseToD), que interpola o
// movimento sozinha: não existe mais o laço de 1° em 1°.
// A ServoEasing trabalha em graus por segundo, então "porcentagem" é calculada assim:
//   velocidade = VELOCIDADE_MAXIMA_GRAUS_S * PERCENTUAL_VELOCIDADE / 100
// Dentro de um grupo (eixos que se movem juntos), o eixo que mais anda usa essa velocidade
// e os outros reduzem para todos chegarem ao mesmo tempo.
const int VELOCIDADE_MAXIMA_GRAUS_S = 100;   // 100% da velocidade (graus/segundo): AJUSTE conforme seus servos
const int PERCENTUAL_VELOCIDADE     = 60;    // 70% da máxima
const int VELOCIDADE_GRAUS_S = (VELOCIDADE_MAXIMA_GRAUS_S * PERCENTUAL_VELOCIDADE) / 100;

// POSE HOME: ponto fixo de segurança, por onde o braço passa antes de qualquer ação.
// NÃO é ajustada pelo site. Para mudar, edite os números aqui e grave o .ino de novo.
// Mesma ordem das colunas de memoria_ram_armario:
//   {Base, Ombro, Cotovelo, Pulso_X, Pulso_Y, (Garra: não usada aqui), Rotação}
// Valores dentro dos limites LIM_MIN / LIM_MAX (mais abaixo).
const int POSE_HOME[7] = {90, 89, 130, 131, 90, 90, 90};   // AJUSTAR para a sua HOME

// Eixos como aparecem na página (ombro = Ombro_1 + Ombro_2 espelhado)
//   Pulso_X da página = servo do pino pulso_vertical
//   Pulso_Y da página = servo do pino pulso_horizontal
enum { EIXO_BASE, EIXO_OMBRO, EIXO_COTOVELO, EIXO_PULSO_X, EIXO_PULSO_Y, EIXO_ROTACAO, NUM_EIXOS };

// Coluna de cada eixo em memoria_ram_armario / POSE_HOME (a coluna 5 é a garra, não usada aqui)
const int COLUNA_DO_EIXO[NUM_EIXOS] = {0, 1, 2, 3, 4, 6};

// LIMITES de cada servo (mínimo e máximo em graus), na mesma ordem das colunas de
// memoria_ram_armario:  {Base, Ombro, Cotovelo, Pulso_X, Pulso_Y, Garra, Rotação}
// Valem para os sliders, as posições salvas, os movimentos automáticos e a calibração da garra.
// O Ombro_2 é espelhado (180 - ombro): ele segue os limites do Ombro.
// Se mudar aqui, mude os mesmos números (min/max) dos sliders no HTML/JS da página de ajuste.
const int LIM_MIN[7] = {  5,  75,    5,    5,     5,    5,     5 };
const int LIM_MAX[7] = {175, 142,  175,  175,   175,  100,   175 };

#define MASC(e) (1 << (e))

// Todos os eixos, exceto a base (movem-se juntos)
#define TODOS_MENOS_BASE (MASC(EIXO_OMBRO) | MASC(EIXO_COTOVELO) | MASC(EIXO_PULSO_X) | MASC(EIXO_PULSO_Y) | MASC(EIXO_ROTACAO))

// Todos os eixos, incluindo a base (trecho direto)
#define TODOS_OS_EIXOS (MASC(EIXO_BASE) | TODOS_MENOS_BASE)

// Grupos de eixos que se movem JUNTOS (saem e chegam ao mesmo tempo)
//   ORIENTACAO_GARRA: gira o pulso_y e a rotação (a garra se "ajeita")
//   ESTENDER_BRACO  : ombro + cotovelo + pulso_x (estende ou recolhe o braço)
#define ORIENTACAO_GARRA (MASC(EIXO_PULSO_Y) | MASC(EIXO_ROTACAO))
#define ESTENDER_BRACO   (MASC(EIXO_OMBRO) | MASC(EIXO_COTOVELO) | MASC(EIXO_PULSO_X))

// IDA (HOME -> posição), em 3 fases:
//   1) base (sozinha)
//   2) garra se orienta (pulso_y + rotação) com o braço AINDA RECOLHIDO
//   3) ombro + cotovelo + pulso_x juntos: estende o braço até a pose
const uint8_t ETAPAS_IDA[] = {
  MASC(EIXO_BASE),
  ORIENTACAO_GARRA,
  ESTENDER_BRACO
};
const int NUM_ETAPAS_IDA = sizeof(ETAPAS_IDA) / sizeof(ETAPAS_IDA[0]);

// VOLTA (posição -> HOME), a ordem inversa:
//   1) recolhe o braço (a garra sai da gaveta)
//   2) garra volta à orientação da HOME
//   3) base (sozinha)
const uint8_t ETAPAS_VOLTA[] = {
  ESTENDER_BRACO,
  ORIENTACAO_GARRA,
  MASC(EIXO_BASE)
};
const int NUM_ETAPAS_VOLTA = sizeof(ETAPAS_VOLTA) / sizeof(ETAPAS_VOLTA[0]);

// DIRETO (aproximação <-> POSE_PECA): todos os eixos juntos, numa etapa só
const uint8_t ETAPAS_DIRETO[] = {
  TODOS_OS_EIXOS
};
const int NUM_ETAPAS_DIRETO = sizeof(ETAPAS_DIRETO) / sizeof(ETAPAS_DIRETO[0]);

// Tipos de trecho do movimento
enum { TRECHO_HOME, TRECHO_POSICAO, TRECHO_DIRETO };

// ---------- Estado do movimento ----------
bool indo_para_posicao = false;     // true enquanto o braço está andando
bool ir_so_para_home   = false;     // true quando o pedido foi só "ir para a HOME"
int  trecho_atual = TRECHO_HOME;    // trecho em andamento
const int* pose_direta = nullptr;   // alvo do trecho DIRETO
int  destino_idx = 0;               // posição de destino (0..10)
const uint8_t* etapas_atuais = ETAPAS_IDA;
int  num_etapas_atuais = 0;
int  etapa_atual = 0;
int  origem_eixo[NUM_EIXOS];
int  destino_eixo[NUM_EIXOS];       // alvo de cada eixo no trecho atual
unsigned long ultimo_passo_ms = 0;

// true enquanto o PROCESSO de guardar peças está rodando (definido mais abaixo,
// declarado aqui porque finalizarMovimento() precisa saber)
bool processo_ativo = false;

int lerAtualDoEixo(int eixo) {
  switch (eixo) {
    case EIXO_BASE:     return posicao_atual_servo_1;
    case EIXO_OMBRO:    return posicao_atual_servo_2;
    case EIXO_COTOVELO: return posicao_atual_servo_4;
    case EIXO_PULSO_X:  return posicao_atual_servo_5;
    case EIXO_PULSO_Y:  return posicao_atual_servo_6;
    default:            return posicao_atual_servo_8;
  }
}

void escreverNoEixo(int eixo, int ang) {
  ang = constrain(ang, LIM_MIN[COLUNA_DO_EIXO[eixo]], LIM_MAX[COLUNA_DO_EIXO[eixo]]);
  switch (eixo) {
    case EIXO_BASE:
      posicao_atual_servo_1 = ang;  servo_1.write(ang); break;
    case EIXO_OMBRO:
      posicao_atual_servo_2 = ang;
      posicao_atual_servo_3 = 180 - ang;   // espelhado
      servo_2.write(posicao_atual_servo_2);
      servo_3.write(posicao_atual_servo_3);
      break;
    case EIXO_COTOVELO:
      posicao_atual_servo_4 = ang;  servo_4.write(ang); break;
    case EIXO_PULSO_X:
      posicao_atual_servo_5 = ang;  servo_5.write(ang); break;
    case EIXO_PULSO_Y:
      posicao_atual_servo_6 = ang;  servo_6.write(ang); break;
    default:
      posicao_atual_servo_8 = ang;  servo_8.write(ang); break;
  }
}

// Servo de cada eixo (o Ombro usa servo_2 e o espelhado servo_3, tratados à parte)
ServoEasing* servoDoEixo(int eixo) {
  switch (eixo) {
    case EIXO_BASE:     return &servo_1;
    case EIXO_OMBRO:    return &servo_2;
    case EIXO_COTOVELO: return &servo_4;
    case EIXO_PULSO_X:  return &servo_5;
    case EIXO_PULSO_Y:  return &servo_6;
    default:            return &servo_8;
  }
}

// Manda o eixo DIRETO para o ângulo, levando duracao_ms (a ServoEasing interpola).
// A posição "atual" guardada já passa a ser o destino.
void moverEixoComEasing(int eixo, int ang, uint16_t duracao_ms) {
  ang = constrain(ang, LIM_MIN[COLUNA_DO_EIXO[eixo]], LIM_MAX[COLUNA_DO_EIXO[eixo]]);
  switch (eixo) {
    case EIXO_BASE:     posicao_atual_servo_1 = ang; break;
    case EIXO_OMBRO:    posicao_atual_servo_2 = ang; posicao_atual_servo_3 = 180 - ang; break;   // espelhado
    case EIXO_COTOVELO: posicao_atual_servo_4 = ang; break;
    case EIXO_PULSO_X:  posicao_atual_servo_5 = ang; break;
    case EIXO_PULSO_Y:  posicao_atual_servo_6 = ang; break;
    default:            posicao_atual_servo_8 = ang; break;
  }
  servoDoEixo(eixo)->startEaseToD(ang, duracao_ms);
  if (eixo == EIXO_OMBRO) servo_3.startEaseToD(180 - ang, duracao_ms);
}

// true enquanto o eixo ainda está se movendo
bool eixoMovendo(int eixo) {
  if (eixo == EIXO_OMBRO) return servo_2.isMoving() || servo_3.isMoving();
  return servoDoEixo(eixo)->isMoving();
}

// true se o braço já está exatamente na pose indicada (mesma ordem de colunas)
bool poseAtualIgualA(const int* pose) {
  for (int e = 0; e < NUM_EIXOS; e++) {
    if (lerAtualDoEixo(e) != constrain(pose[COLUNA_DO_EIXO[e]], LIM_MIN[COLUNA_DO_EIXO[e]], LIM_MAX[COLUNA_DO_EIXO[e]])) return false;
  }
  return true;
}

void finalizarMovimento() {
  indo_para_posicao = false;
  // Durante o processo de guardar, a trava continua ligada entre um movimento e outro
  if (!processo_ativo) modo_automatico_ativo = false;   // libera sliders/Salvar de novo
  if (trecho_atual == TRECHO_DIRETO) Serial.println("✓ Braço chegou na pose (movimento direto)");
  else if (ir_so_para_home) Serial.println("✓ Braço chegou na HOME");
  else Serial.printf("✓ Braço chegou na posição [%d]\n", destino_idx + 1);
  ir_so_para_home = false;
}

void prepararEtapa();   // declaração antecipada (usada por iniciarTrecho)

// Começa um trecho: TRECHO_HOME, TRECHO_POSICAO (destino_idx) ou TRECHO_DIRETO (pose_direta)
void iniciarTrecho(int tipo) {
  trecho_atual = tipo;

  const int* pose;
  if (tipo == TRECHO_HOME) {
    etapas_atuais = ETAPAS_VOLTA;  num_etapas_atuais = NUM_ETAPAS_VOLTA;
    pose = POSE_HOME;
  } else if (tipo == TRECHO_POSICAO) {
    etapas_atuais = ETAPAS_IDA;    num_etapas_atuais = NUM_ETAPAS_IDA;
    pose = memoria_ram_armario[destino_idx];
  } else {
    etapas_atuais = ETAPAS_DIRETO; num_etapas_atuais = NUM_ETAPAS_DIRETO;
    pose = pose_direta;
  }

  for (int e = 0; e < NUM_EIXOS; e++) {
    destino_eixo[e] = constrain(pose[COLUNA_DO_EIXO[e]], LIM_MIN[COLUNA_DO_EIXO[e]], LIM_MAX[COLUNA_DO_EIXO[e]]);
  }

  etapa_atual = 0;
  prepararEtapa();
}

// Chamada quando todas as etapas de um trecho terminaram
void trechoConcluido() {
  if (trecho_atual == TRECHO_HOME && !ir_so_para_home) {
    iniciarTrecho(TRECHO_POSICAO);   // chegou na HOME -> agora vai até a posição de destino
  } else {
    finalizarMovimento();            // chegou na posição, na HOME ou na pose direta
  }
}

// Prepara a etapa_atual; pula etapas em que nenhum eixo precisa andar.
void prepararEtapa() {
  while (etapa_atual < num_etapas_atuais) {
    int maior = 0;
    for (int e = 0; e < NUM_EIXOS; e++) {
      if (etapas_atuais[etapa_atual] & MASC(e)) {
        origem_eixo[e] = lerAtualDoEixo(e);
        int d = abs(destino_eixo[e] - origem_eixo[e]);
        if (d > maior) maior = d;
      }
    }
    if (maior > 0) {
      // Tempo para o eixo que mais anda cumprir a velocidade; os demais chegam junto com ele
      long duracao = (long)maior * 1000L / VELOCIDADE_GRAUS_S;
      if (duracao < 20) duracao = 20;
      for (int e = 0; e < NUM_EIXOS; e++) {
        if (etapas_atuais[etapa_atual] & MASC(e)) {
          moverEixoComEasing(e, destino_eixo[e], (uint16_t)duracao);
        }
      }
      return;
    }
    etapa_atual++;
  }
  trechoConcluido();
}

// Chamada a cada volta do loop(): quando todos os eixos da etapa atual chegam, parte para a próxima.
void atualizarMovimento() {
  if (!indo_para_posicao) return;

  for (int e = 0; e < NUM_EIXOS; e++) {
    if ((etapas_atuais[etapa_atual] & MASC(e)) && eixoMovendo(e)) return;   // ainda movendo
  }

  etapa_atual++;
  prepararEtapa();
}

// ---------- Pedidos de movimento (usados pelas rotas e pelo processo) ----------

// HOME e depois a pose de aproximação salva da posição idx (0..10)
void moverParaPosicao(int idx) {
  if (poseAtualIgualA(memoria_ram_armario[idx])) {
    Serial.printf("✓ Braço já está na posição [%d]\n", idx + 1);
    return;
  }
  destino_idx = idx;
  ir_so_para_home = false;
  modo_automatico_ativo = true;    // trava sliders/Salvar enquanto o braço anda
  indo_para_posicao = true;
  ultimo_passo_ms = millis();
  Serial.printf("→ Indo para a posição [%d] (passando pela HOME)\n", idx + 1);
  iniciarTrecho(TRECHO_HOME);      // 1º trecho: HOME (termina na hora se já estiver lá)
}

// Só até a HOME
void moverParaHome() {
  if (poseAtualIgualA(POSE_HOME)) {
    Serial.println("✓ Braço já está na HOME");
    return;
  }
  ir_so_para_home = true;
  modo_automatico_ativo = true;
  indo_para_posicao = true;
  ultimo_passo_ms = millis();
  Serial.println("→ Indo para a HOME");
  iniciarTrecho(TRECHO_HOME);
}

// Direto para uma pose próxima (todos os eixos juntos, sem passar pela HOME)
void moverDiretoPara(const int* pose) {
  if (poseAtualIgualA(pose)) return;
  pose_direta = pose;
  ir_so_para_home = false;
  modo_automatico_ativo = true;
  indo_para_posicao = true;
  ultimo_passo_ms = millis();
  Serial.println("→ Movimento direto (aproximação <-> peça)");
  iniciarTrecho(TRECHO_DIRETO);
}

// /ir-posicao?id=posicao_3  -> HOME e depois a pose salva (base primeiro, depois os outros juntos)
void handleIrPosicao() {
  if (!server.hasArg("id")) {
    server.send(400, "text/plain", "Parametros ausentes");
    return;
  }
  String idStr = server.arg("id");
  int idx = idStr.substring(idStr.indexOf('_') + 1).toInt() - 1;
  if (idx < 0 || idx >= NUM_POSICOES_AJUSTE) {
    server.send(400, "text/plain", "Posicao invalida");
    return;
  }
  if (modo_automatico_ativo || indo_para_posicao) {
    server.send(409, "text/plain", "Braco ocupado");
    return;
  }

  moverParaPosicao(idx);           // se já estiver na pose, não faz nada
  server.send(200, "text/plain", "OK");
}

// /ir-home -> leva o braço só até a HOME (útil para testar/ajustar POSE_HOME)
void handleIrHome() {
  if (modo_automatico_ativo || indo_para_posicao) {
    server.send(409, "text/plain", "Braco ocupado");
    return;
  }

  moverParaHome();
  server.send(200, "text/plain", "OK");
}

// /pose-atual -> mostra a pose atual do braço no formato da tabela
// (para copiar para POSE_HOME ou POSE_PECA). Só lê, não move nada.
void handlePoseAtual() {
  char linha[80];
  snprintf(linha, sizeof(linha), "{%d, %d, %d, %d, %d, 90, %d}",
           posicao_atual_servo_1, posicao_atual_servo_2, posicao_atual_servo_4,
           posicao_atual_servo_5, posicao_atual_servo_6, posicao_atual_servo_8);
  Serial.printf("Pose atual (copie para a tabela): %s\n", linha);
  server.send(200, "text/plain", linha);
}

// /status-movimento -> {"movendo":true|false}
void handleStatusMovimento() {
  server.send(200, "application/json",
              String("{\"movendo\":") + (indo_para_posicao ? "true" : "false") + "}");
}

// ===================================================================
// MOVIMENTO DA GARRA (não bloqueante)
// Vai DIRETO até garra_aberta / garra_fechada pela ServoEasing (mesma velocidade dos
// outros movimentos automáticos) e, ao chegar, espera PAUSA_GARRA_MS para a garra
// assentar antes do próximo movimento.
// Usado só pela sequência de guardar (os sliders usam /set-servo direto).
// ===================================================================
const unsigned long PAUSA_GARRA_MS = 500;            // pausa depois de abrir/fechar

bool garra_movendo = false;
int  garra_alvo = 90;
unsigned long espera_ate_ms = 0;     // enquanto millis() < isto, o processo espera

void iniciarMovimentoGarra(int alvo) {
  alvo = constrain(alvo, LIM_MIN[5], LIM_MAX[5]);
  if (posicao_atual_servo_7 == alvo) return;   // já está lá

  long duracao = (long)abs(alvo - posicao_atual_servo_7) * 1000L / VELOCIDADE_GRAUS_S;
  if (duracao < 20) duracao = 20;

  garra_alvo = alvo;
  garra_movendo = true;
  posicao_atual_servo_7 = alvo;
  servo_7.startEaseToD(alvo, (uint16_t)duracao);
}

void atualizarGarra() {
  if (!garra_movendo) return;
  if (servo_7.isMoving()) return;               // ainda indo

  garra_movendo = false;
  espera_ate_ms = millis() + PAUSA_GARRA_MS;
}

// ===================================================================
// PROCESSO DE GUARDAR PEÇAS (página processo.html)
//
// O usuário define de 1 a 9 peças e clica em Iniciar. Para CADA peça:
//   1. escolhe a primeira gaveta livre (posição 1, 2, ... 9, pelo RFID)
//   2. abre a garra e vai à COLETA (pela HOME)
//   3. avança até POSE_PECA da coleta (se estiver definida; senão fica na aproximação)
//   4. fecha a garra (pega a peça) e recua até a aproximação da coleta
//   5. vai até a aproximação da gaveta (pela HOME)
//   6. avança até POSE_PECA da gaveta, abre a garra (solta) e recua até a aproximação
//   7. volta para a HOME, conta a peça como guardada e passa para a próxima
//
// PARAR: o braço termina a peça que já está em andamento, volta para a HOME
// e não guarda mais nada até o usuário definir as peças de novo.
// Também termina (voltando para a HOME) se: o armário encher, faltar peça na
// coleta ou a gaveta não tiver POSE_PECA.
// O RFID é usado só para ESCOLHER a gaveta livre e para conferir a coleta antes de
// pegar a peça: NÃO há conferência depois de guardar (uma falha momentânea de leitura
// não interrompe o processo).
//
// Tudo não bloqueante: atualizarProcesso() avança um passo por volta do loop().
// ===================================================================
enum {
  PR_PARADO, PR_PROXIMA_PECA, PR_ABRIR_GARRA_INICIO, PR_IR_COLETA, PR_AVANCAR_COLETA,
  PR_FECHAR_GARRA, PR_RECUAR_COLETA, PR_IR_GAVETA, PR_AVANCAR_GAVETA,
  PR_ABRIR_GARRA_SOLTAR, PR_RECUAR_GAVETA, PR_VOLTAR_HOME,
  PR_FINALIZAR
};

// processo_ativo já foi declarado mais acima
bool parar_solicitado = false;      // usuário clicou em Parar
int  estado_processo = PR_PARADO;
bool passo_iniciado = false;        // true depois que a ação do estado atual foi disparada
int  pecas_pedidas = 0;
int  pecas_restantes = 0;
int  pecas_guardadas = 0;
int  gaveta_idx = -1;               // gaveta escolhida para a peça atual (0..8)
String motivo_fim = "";             // por que o último processo terminou

// ---- Processo de RETIRAR (página armario.html) ----
// Tipo do último processo (guardar ou retirar): a página usa para saber de quem é o status.
enum { TIPO_NENHUM, TIPO_GUARDAR, TIPO_RETIRAR };
int tipo_processo = TIPO_NENHUM;

// Estados da retirada (números a partir de 100 para não se misturar com os do guardar)
enum {
  RT_PROXIMA_PECA = 100, RT_AGUARDAR_ENTREGA, RT_ABRIR_GARRA_INICIO, RT_IR_GAVETA,
  RT_AVANCAR_GAVETA, RT_FECHAR_GARRA, RT_RECUAR_GAVETA, RT_IR_ENTREGA,
  RT_AVANCAR_ENTREGA, RT_ABRIR_GARRA_SOLTAR, RT_RECUAR_ENTREGA, RT_VOLTAR_HOME
};

int  pecas_retiradas = 0;           // peças já entregues no ponto de entrega
int  gavetas_puladas = 0;           // gavetas selecionadas que estavam sem peça
bool retirada_pendente[NUM_POSICOES_ARMARIO];   // gavetas escolhidas pelo usuário ainda não tratadas
int  gaveta_candidata = -1;         // gaveta que está sendo conferida agora
unsigned long candidata_desde_ms = 0;

// Exigir peça detectada no ponto de coleta para guardar?
//   true : só pega a peça se o RFID da coleta (posição 11) detectar uma peça
//          (se não detectar, o processo não inicia / termina com "sem_peca_coleta").
//   false: ignora o RFID da coleta (use enquanto o leitor da coleta não está ligado).
// Quando ligar o leitor da coleta, troque para true.
const bool EXIGIR_PECA_NA_COLETA = false;

// Exigir a ENTREGA livre antes de buscar cada peça (retirada)?
//   true : antes de cada peça espera o RFID da entrega (posição 10) ficar livre
//          (útil quando o usuário/esteira precisa tirar a peça de lá). Parar cancela a espera.
//   false: ignora o RFID da entrega (as peças são deixadas uma depois da outra).
const bool EXIGIR_ENTREGA_LIVRE = false;

// Na retirada, uma gaveta escolhida que aparece SEM peça só é ignorada depois de
// ficar este tempo sem peça (o sensor pode perder a leitura por um instante e voltar).
const unsigned long ESPERA_CONFIRMAR_PECA_MS = 1500;

// true se a gaveta i (0..8) tem peça detectada pelo RFID
bool gavetaTemPeca(int i) {
  return rfid.leitor_ok[i] && rfid.peca_presente[i];
}

// true se o ponto de entrega está livre (só usado se EXIGIR_ENTREGA_LIVRE = true)
bool entregaLivre() {
  return rfid.leitor_ok[IDX_ENTREGA] && !rfid.peca_presente[IDX_ENTREGA];
}

// Primeira gaveta livre (0..8), ou -1 se não houver.
// Gaveta com leitor RFID com falha NÃO conta como livre (não dá para ter certeza).
int proximaGavetaLivre() {
  for (int i = 0; i < NUM_POSICOES_ARMARIO; i++) {
    if (rfid.leitor_ok[i] && !rfid.peca_presente[i]) return i;
  }
  return -1;
}

bool temPecaNaColeta() {
  return rfid.leitor_ok[IDX_COLETA] && rfid.peca_presente[IDX_COLETA];
}

// true enquanto o braço ou a garra estão se movendo (ou na pausa da garra)
bool acaoEmAndamento() {
  return indo_para_posicao || garra_movendo || (millis() < espera_ate_ms);
}

void irParaEstado(int novo) {
  estado_processo = novo;
  passo_iniciado = false;
}

// Encerra o processo: volta para a HOME e depois libera tudo
void finalizarProcesso(const char* motivo) {
  motivo_fim = motivo;
  Serial.printf("■ Processo terminando (%s) - voltando para a HOME\n", motivo);
  irParaEstado(PR_FINALIZAR);
}

// Termina qualquer processo: espera o braço chegar na HOME e libera tudo
void tratarFinalizacao() {
  if (!passo_iniciado) {
    passo_iniciado = true;
    moverParaHome();
    return;
  }
  processo_ativo = false;
  parar_solicitado = false;
  modo_automatico_ativo = false;
  estado_processo = PR_PARADO;
  gaveta_idx = -1;
  gaveta_candidata = -1;
  lcdProcessoFinalizado(tipo_processo == TIPO_RETIRAR, motivo_fim.c_str(), pecas_pedidas);   // LCDs
  if (tipo_processo == TIPO_RETIRAR) {
    Serial.printf("■ Retirada finalizada: %d peça(s) entregue(s), %d gaveta(s) sem peça ignorada(s) (%s)\n",
                  pecas_retiradas, gavetas_puladas, motivo_fim.c_str());
  } else {
    Serial.printf("■ Processo finalizado: %d de %d peças guardadas (%s)\n",
                  pecas_guardadas, pecas_pedidas, motivo_fim.c_str());
  }
}

// ===================================================================
// PROCESSO DE RETIRAR PEÇAS (página armario.html)
//
// O usuário clica nas gavetas que quer retirar e em "Trazer". As gavetas são
// atendidas na ordem 1, 2, ... 9 (só as escolhidas). Para CADA gaveta:
//   1. confere se tem peça (RFID); se não tiver, ignora e vai para a próxima
//   2. (opcional) espera a ENTREGA ficar livre (EXIGIR_ENTREGA_LIVRE)
//   3. abre a garra e vai até a aproximação da gaveta (pela HOME)
//   4. avança até POSE_PECA da gaveta, fecha a garra (pega) e recua até a aproximação
//   5. vai à ENTREGA (pela HOME), avança até POSE_PECA da entrega (se definida),
//      abre a garra (solta) e recua até a aproximação
//   6. volta para a HOME, conta a peça como entregue e passa para a próxima
//
// PARAR: termina a peça que já está em andamento, volta para a HOME e não busca mais nada.
// ===================================================================
void passoRetirada() {
  switch (estado_processo) {

    // ---- escolhe a próxima gaveta pendente que tenha peça ----
    case RT_PROXIMA_PECA: {
      if (parar_solicitado) { finalizarProcesso("parado_pelo_usuario"); break; }

      if (gaveta_candidata < 0) {
        for (int i = 0; i < NUM_POSICOES_ARMARIO; i++) {
          if (retirada_pendente[i]) { gaveta_candidata = i; break; }
        }
        if (gaveta_candidata < 0) { finalizarProcesso("concluido"); break; }
        candidata_desde_ms = millis();
      }

      int c = gaveta_candidata;
      if (gavetaTemPeca(c)) {
        retirada_pendente[c] = false;
        gaveta_candidata = -1;
        if (!posePecaDefinida(c)) { finalizarProcesso("pose_peca_indefinida"); break; }
        gaveta_idx = c;
        Serial.printf("▶ Retirando da gaveta [%d] (entregues: %d)\n", c + 1, pecas_retiradas);
        irParaEstado(RT_AGUARDAR_ENTREGA);
      } else if (millis() - candidata_desde_ms > ESPERA_CONFIRMAR_PECA_MS) {
        // continua sem peça: ignora esta gaveta (o próximo ciclo pega a seguinte)
        Serial.printf("• Gaveta [%d] sem peça: ignorada\n", c + 1);
        retirada_pendente[c] = false;
        gavetas_puladas++;
        gaveta_candidata = -1;
      }
      break;
    }

    case RT_AGUARDAR_ENTREGA:
      if (parar_solicitado) finalizarProcesso("parado_pelo_usuario");
      else if (!EXIGIR_ENTREGA_LIVRE || entregaLivre()) irParaEstado(RT_ABRIR_GARRA_INICIO);
      break;

    case RT_ABRIR_GARRA_INICIO:
      if (!passo_iniciado) { passo_iniciado = true; iniciarMovimentoGarra(garra_aberta); }
      else irParaEstado(RT_IR_GAVETA);
      break;

    case RT_IR_GAVETA:
      if (!passo_iniciado) { passo_iniciado = true; moverParaPosicao(gaveta_idx); }
      else irParaEstado(RT_AVANCAR_GAVETA);
      break;

    case RT_AVANCAR_GAVETA:
      if (!passo_iniciado) { passo_iniciado = true; moverDiretoPara(POSE_PECA[gaveta_idx]); }
      else irParaEstado(RT_FECHAR_GARRA);
      break;

    case RT_FECHAR_GARRA:
      if (!passo_iniciado) { passo_iniciado = true; iniciarMovimentoGarra(garra_fechada); }
      else irParaEstado(RT_RECUAR_GAVETA);
      break;

    case RT_RECUAR_GAVETA:
      if (!passo_iniciado) { passo_iniciado = true; moverDiretoPara(memoria_ram_armario[gaveta_idx]); }
      else irParaEstado(RT_IR_ENTREGA);
      break;

    case RT_IR_ENTREGA:
      if (!passo_iniciado) { passo_iniciado = true; moverParaPosicao(IDX_ENTREGA); }
      else irParaEstado(RT_AVANCAR_ENTREGA);
      break;

    case RT_AVANCAR_ENTREGA:
      if (!passo_iniciado) {
        passo_iniciado = true;
        if (posePecaDefinida(IDX_ENTREGA)) moverDiretoPara(POSE_PECA[IDX_ENTREGA]);
      } else irParaEstado(RT_ABRIR_GARRA_SOLTAR);
      break;

    case RT_ABRIR_GARRA_SOLTAR:
      if (!passo_iniciado) { passo_iniciado = true; iniciarMovimentoGarra(garra_aberta); }
      else irParaEstado(RT_RECUAR_ENTREGA);
      break;

    case RT_RECUAR_ENTREGA:
      if (!passo_iniciado) {
        passo_iniciado = true;
        if (posePecaDefinida(IDX_ENTREGA)) moverDiretoPara(memoria_ram_armario[IDX_ENTREGA]);
      } else irParaEstado(RT_VOLTAR_HOME);
      break;

    case RT_VOLTAR_HOME:
      if (!passo_iniciado) { passo_iniciado = true; moverParaHome(); }
      else {
        pecas_retiradas++;
        Serial.printf("✓ Peça entregue (%d entregue(s))\n", pecas_retiradas);
        irParaEstado(RT_PROXIMA_PECA);
      }
      break;
  }
}

// Chamada a cada volta do loop()
void atualizarProcesso() {
  if (!processo_ativo) return;
  if (acaoEmAndamento()) return;   // espera a ação atual terminar

  if (estado_processo == PR_FINALIZAR) { tratarFinalizacao(); return; }   // vale para guardar e retirar
  if (tipo_processo == TIPO_RETIRAR) { passoRetirada(); return; }

  switch (estado_processo) {

    // ---- decide se há mais uma peça a guardar ----
    case PR_PROXIMA_PECA: {
      if (parar_solicitado)     { finalizarProcesso("parado_pelo_usuario"); break; }
      if (pecas_restantes <= 0) { finalizarProcesso("concluido"); break; }

      int g = proximaGavetaLivre();
      if (g < 0)                { finalizarProcesso("armario_cheio"); break; }
      if (!posePecaDefinida(g)) { finalizarProcesso("pose_peca_indefinida"); break; }
      if (EXIGIR_PECA_NA_COLETA && !temPecaNaColeta()) { finalizarProcesso("sem_peca_coleta"); break; }

      gaveta_idx = g;
      Serial.printf("▶ Peça %d de %d -> gaveta [%d]\n", pecas_guardadas + 1, pecas_pedidas, g + 1);
      lcdArmazenamentoIniciado();                       // LCD da coleta
      irParaEstado(PR_ABRIR_GARRA_INICIO);
      break;
    }

    case PR_ABRIR_GARRA_INICIO:
      if (!passo_iniciado) { passo_iniciado = true; iniciarMovimentoGarra(garra_aberta); }
      else irParaEstado(PR_IR_COLETA);
      break;

    case PR_IR_COLETA:
      if (!passo_iniciado) { passo_iniciado = true; moverParaPosicao(IDX_COLETA); }
      else irParaEstado(PR_AVANCAR_COLETA);
      break;

    case PR_AVANCAR_COLETA:
      if (!passo_iniciado) {
        passo_iniciado = true;
        if (posePecaDefinida(IDX_COLETA)) moverDiretoPara(POSE_PECA[IDX_COLETA]);
      } else irParaEstado(PR_FECHAR_GARRA);
      break;

    case PR_FECHAR_GARRA:
      if (!passo_iniciado) { passo_iniciado = true; iniciarMovimentoGarra(garra_fechada); }
      else irParaEstado(PR_RECUAR_COLETA);
      break;

    case PR_RECUAR_COLETA:
      if (!passo_iniciado) {
        passo_iniciado = true;
        if (posePecaDefinida(IDX_COLETA)) moverDiretoPara(memoria_ram_armario[IDX_COLETA]);
      } else irParaEstado(PR_IR_GAVETA);
      break;

    case PR_IR_GAVETA:
      if (!passo_iniciado) { passo_iniciado = true; moverParaPosicao(gaveta_idx); }
      else irParaEstado(PR_AVANCAR_GAVETA);
      break;

    case PR_AVANCAR_GAVETA:
      if (!passo_iniciado) { passo_iniciado = true; moverDiretoPara(POSE_PECA[gaveta_idx]); }
      else irParaEstado(PR_ABRIR_GARRA_SOLTAR);
      break;

    case PR_ABRIR_GARRA_SOLTAR:
      if (!passo_iniciado) { passo_iniciado = true; iniciarMovimentoGarra(garra_aberta); }
      else { lcdPecaGuardada(gaveta_idx + 1); irParaEstado(PR_RECUAR_GAVETA); }   // LCD da coleta
      break;

    case PR_RECUAR_GAVETA:
      if (!passo_iniciado) { passo_iniciado = true; moverDiretoPara(memoria_ram_armario[gaveta_idx]); }
      else irParaEstado(PR_VOLTAR_HOME);
      break;

    case PR_VOLTAR_HOME:
      if (!passo_iniciado) { passo_iniciado = true; moverParaHome(); }
      else {
        // peça guardada: conta e segue para a próxima (a gaveta é escolhida de novo pelo RFID)
        pecas_guardadas++;
        pecas_restantes--;
        Serial.printf("✓ Peça guardada na gaveta [%d] (%d de %d)\n", gaveta_idx + 1, pecas_guardadas, pecas_pedidas);
        irParaEstado(PR_PROXIMA_PECA);
      }
      break;

  }
}

const char* descricaoEtapa() {
  switch (estado_processo) {
    case PR_PROXIMA_PECA:         return "Procurando posição livre";
    case PR_ABRIR_GARRA_INICIO:   return "Abrindo a garra";
    case PR_IR_COLETA:            return "Indo até a coleta";
    case PR_AVANCAR_COLETA:       return "Aproximando da peça na coleta";
    case PR_FECHAR_GARRA:         return "Pegando a peça";
    case PR_RECUAR_COLETA:        return "Recuando da coleta";
    case PR_IR_GAVETA:            return "Indo até a gaveta";
    case PR_AVANCAR_GAVETA:       return "Entrando na gaveta";
    case PR_ABRIR_GARRA_SOLTAR:   return "Soltando a peça";
    case PR_RECUAR_GAVETA:        return "Recuando da gaveta";
    case PR_VOLTAR_HOME:          return "Voltando para a HOME";
    case PR_FINALIZAR:            return "Finalizando (voltando para a HOME)";
    case RT_PROXIMA_PECA:         return "Conferindo a próxima gaveta";
    case RT_AGUARDAR_ENTREGA:     return "Aguardando a entrega ficar livre";
    case RT_ABRIR_GARRA_INICIO:   return "Abrindo a garra";
    case RT_IR_GAVETA:            return "Indo até a gaveta";
    case RT_AVANCAR_GAVETA:       return "Entrando na gaveta";
    case RT_FECHAR_GARRA:         return "Pegando a peça";
    case RT_RECUAR_GAVETA:        return "Recuando da gaveta";
    case RT_IR_ENTREGA:           return "Indo até a entrega";
    case RT_AVANCAR_ENTREGA:      return "Aproximando da entrega";
    case RT_ABRIR_GARRA_SOLTAR:   return "Soltando a peça na entrega";
    case RT_RECUAR_ENTREGA:       return "Recuando da entrega";
    case RT_VOLTAR_HOME:          return "Voltando para a HOME";
    default:                      return "Parado";
  }
}

// /iniciar-processo?pecas=N  (N de 1 a 9)
// Resposta: {"iniciado":true,"livres":X}  ou  {"iniciado":false,"motivo":"..."}
void handleIniciarProcesso() {
  if (!server.hasArg("pecas")) {
    server.send(400, "text/plain", "Parametros ausentes");
    return;
  }
  int n = server.arg("pecas").toInt();
  if (n < 1 || n > NUM_POSICOES_ARMARIO) {
    server.send(400, "text/plain", "Quantidade invalida");
    return;
  }
  if (processo_ativo || modo_automatico_ativo || indo_para_posicao) {
    server.send(409, "text/plain", "Braco ocupado");
    return;
  }

  // Conta as gavetas livres (e confere se dá para começar)
  int livres = 0;
  for (int i = 0; i < NUM_POSICOES_ARMARIO; i++) {
    if (rfid.leitor_ok[i] && !rfid.peca_presente[i]) livres++;
  }
  if (livres == 0) {
    motivo_fim = "armario_cheio";
    server.send(200, "application/json", "{\"iniciado\":false,\"motivo\":\"armario_cheio\"}");
    return;
  }
  if (EXIGIR_PECA_NA_COLETA && !temPecaNaColeta()) {
    motivo_fim = "sem_peca_coleta";
    server.send(200, "application/json", "{\"iniciado\":false,\"motivo\":\"sem_peca_coleta\"}");
    return;
  }

  pecas_pedidas = n;
  pecas_restantes = n;
  pecas_guardadas = 0;
  tipo_processo = TIPO_GUARDAR;
  gaveta_idx = -1;
  parar_solicitado = false;
  motivo_fim = "";
  processo_ativo = true;
  modo_automatico_ativo = true;    // trava sliders/Salvar durante todo o processo
  Serial.printf("■ Processo iniciado: %d peça(s), %d gaveta(s) livre(s)\n", n, livres);
  irParaEstado(PR_PROXIMA_PECA);

  server.send(200, "application/json", String("{\"iniciado\":true,\"livres\":") + livres + "}");
}

// /iniciar-retirada?gavetas=1,3,5   (gavetas de 1 a 9 escolhidas pelo usuário)
// Resposta: {"iniciado":true,"comPeca":X}  ou  {"iniciado":false,"motivo":"sem_peca_selecionada"}
void handleIniciarRetirada() {
  if (!server.hasArg("gavetas")) {
    server.send(400, "text/plain", "Parametros ausentes");
    return;
  }
  if (processo_ativo || modo_automatico_ativo || indo_para_posicao) {
    server.send(409, "text/plain", "Braco ocupado");
    return;
  }

  // Lê a lista "1,3,5" (só números de 1 a 9 separados por vírgula)
  String lista = server.arg("gavetas");
  bool sel[NUM_POSICOES_ARMARIO];
  for (int i = 0; i < NUM_POSICOES_ARMARIO; i++) sel[i] = false;
  int n = 0;
  int num = -1;
  bool invalido = false;
  for (unsigned int k = 0; k <= lista.length(); k++) {
    char c = (k < lista.length()) ? lista[k] : ',';
    if (c >= '0' && c <= '9') {
      num = (num < 0 ? 0 : num) * 10 + (c - '0');
      if (num > 99) invalido = true;
    } else if (c == ',') {
      if (num >= 1 && num <= NUM_POSICOES_ARMARIO) {
        if (!sel[num - 1]) { sel[num - 1] = true; n++; }
      } else if (num >= 0) {
        invalido = true;
      }
      num = -1;
    } else {
      invalido = true;
    }
  }
  if (invalido || n == 0) {
    server.send(400, "text/plain", "Gavetas invalidas");
    return;
  }

  // Precisa ter peça em pelo menos uma das gavetas escolhidas
  int comPeca = 0;
  for (int i = 0; i < NUM_POSICOES_ARMARIO; i++) {
    if (sel[i] && gavetaTemPeca(i)) comPeca++;
  }
  if (comPeca == 0) {
    server.send(200, "application/json", "{\"iniciado\":false,\"motivo\":\"sem_peca_selecionada\"}");
    return;
  }

  for (int i = 0; i < NUM_POSICOES_ARMARIO; i++) retirada_pendente[i] = sel[i];
  tipo_processo = TIPO_RETIRAR;
  pecas_pedidas = n;
  pecas_retiradas = 0;
  gavetas_puladas = 0;
  gaveta_candidata = -1;
  gaveta_idx = -1;
  parar_solicitado = false;
  motivo_fim = "";
  processo_ativo = true;
  modo_automatico_ativo = true;    // trava sliders/Salvar durante todo o processo
  Serial.printf("■ Retirada iniciada: %d gaveta(s) escolhida(s), %d com peça agora\n", n, comPeca);
  lcdRetiradaIniciada();                                // LCD da entrega
  irParaEstado(RT_PROXIMA_PECA);

  server.send(200, "application/json", String("{\"iniciado\":true,\"comPeca\":") + comPeca + "}");
}

// /parar-processo -> termina a peça atual, volta para a HOME e não guarda mais nada
void handlePararProcesso() {
  if (!processo_ativo) {
    server.send(200, "application/json", "{\"parando\":false}");
    return;
  }
  parar_solicitado = true;
  Serial.println("■ PARAR solicitado: termina a peça atual e volta para a HOME");
  server.send(200, "application/json", "{\"parando\":true}");
}

// /status-processo -> estado do processo para a página
void handleStatusProcesso() {
  String json = "{";
  json += String("\"ativo\":") + (processo_ativo ? "true" : "false") + ",";
  json += String("\"parando\":") + ((processo_ativo && parar_solicitado) ? "true" : "false") + ",";
  json += "\"etapa\":\"" + String(descricaoEtapa()) + "\",";
  json += "\"pedidas\":" + String(pecas_pedidas) + ",";
  json += "\"guardadas\":" + String(pecas_guardadas) + ",";
  json += "\"restantes\":" + String(pecas_restantes) + ",";
  json += "\"gaveta\":" + String((processo_ativo && gaveta_idx >= 0) ? gaveta_idx + 1 : 0) + ",";
  json += "\"retiradas\":" + String(pecas_retiradas) + ",";
  json += "\"puladas\":" + String(gavetas_puladas) + ",";
  json += String("\"tipo\":\"") + (tipo_processo == TIPO_GUARDAR ? "guardar" : (tipo_processo == TIPO_RETIRAR ? "retirar" : "")) + "\",";
  json += "\"motivo\":\"" + motivo_fim + "\"";
  json += "}";
  server.send(200, "application/json", json);
}

// ===================================================================
// CONTROLE DOS SLIDERS
// ===================================================================
void handleSetServo() {
  // Trava do modo automático (desligada por padrão)
  if (modo_automatico_ativo) {
    server.send(409, "text/plain", "Braco ocupado");
    return;
  }

  // Fita LED: os sliders estão mexendo no braço
  ultimo_comando_manual_ms = millis();
  comando_manual_recebido = true;

  if (server.hasArg("id") && server.hasArg("value")) {
    String id = server.arg("id");
    int angulo = server.arg("value").toInt();

    // Limita o ângulo pelo mínimo/máximo do servo (coluna 0=base ... 6=rotação)
    int col = -1;
    if      (id == "base")                    col = 0;
    else if (id == "ombro")                   col = 1;
    else if (id == "cotovelo")                col = 2;
    else if (id == "pulso_x")                 col = 3;
    else if (id == "pulso_y")                 col = 4;
    else if (id == "Garra" || id == "garra")  col = 5;
    else if (id == "rotacao")                 col = 6;
    angulo = (col >= 0) ? constrain(angulo, LIM_MIN[col], LIM_MAX[col]) : constrain(angulo, 0, 180);

    if (id == "base") {
      posicao_atual_servo_1 = angulo;
      servo_1.write(posicao_atual_servo_1);
    } 
    else if (id == "ombro") {
      // Ombro_2 fica espelhado em relação ao Ombro_1 (um de frente para o outro)
      posicao_atual_servo_2 = angulo;
      posicao_atual_servo_3 = 180 - angulo; 
      servo_2.write(posicao_atual_servo_2);
      servo_3.write(posicao_atual_servo_3);
    } 
    else if (id == "cotovelo") {
      posicao_atual_servo_4 = angulo;
      servo_4.write(posicao_atual_servo_4);
    } 
    else if (id == "pulso_x") {
      posicao_atual_servo_5 = angulo;
      servo_5.write(posicao_atual_servo_5);
    } 
    else if (id == "pulso_y") {
      posicao_atual_servo_6 = angulo;
      servo_6.write(posicao_atual_servo_6);
    } 
    else if (id == "Garra" || id == "garra") {
      posicao_atual_servo_7 = angulo;
      servo_7.write(posicao_atual_servo_7);
    }
    else if (id == "rotacao") {
      posicao_atual_servo_8 = angulo;
      servo_8.write(posicao_atual_servo_8);
    }

    server.send(200, "text/plain", "OK");
  } else {
    server.send(400, "text/plain", "Parametros ausentes");
  }
}

// ===================================================================
// SALVA NA MEMÓRIA RAM - TUDO OU NADA (SUPORTA GET E POST)
// Aceita posicao_1 a posicao_11 (10 = Entrega, 11 = Coleta)
// ===================================================================
void handleSalvarPosicao() {
  // Trava do modo automático (desligada por padrão)
  if (modo_automatico_ativo) {
    server.send(409, "text/plain", "Braco ocupado");
    return;
  }

  if (!server.hasArg("id")) {
    server.send(400, "text/plain", "Parametros invalidos");
    return;
  }

  String idStr = server.arg("id"); 
  int idx = idStr.substring(idStr.indexOf('_') + 1).toInt() - 1;

  if (idx < 0 || idx >= NUM_POSICOES_AJUSTE) {
    server.send(400, "text/plain", "Posicao invalida");
    return;
  }

  // Valida que TODOS os 7 eixos chegaram antes de gravar qualquer coisa
  const char* obrigatorios[] = {"base", "ombro", "cotovelo", "pulso_x", "pulso_y", "garra", "rotacao"};
  for (auto nome : obrigatorios) {
    if (!server.hasArg(nome)) {
      Serial.printf("✗ Salvar rejeitado: faltou '%s'\n", nome);
      server.send(400, "text/plain", "Parametro ausente");
      return;
    }
  }

  memoria_ram_armario[idx][0] = constrain(server.arg("base").toInt(), LIM_MIN[0], LIM_MAX[0]);
  memoria_ram_armario[idx][1] = constrain(server.arg("ombro").toInt(), LIM_MIN[1], LIM_MAX[1]);
  memoria_ram_armario[idx][2] = constrain(server.arg("cotovelo").toInt(), LIM_MIN[2], LIM_MAX[2]);
  memoria_ram_armario[idx][3] = constrain(server.arg("pulso_x").toInt(), LIM_MIN[3], LIM_MAX[3]);
  memoria_ram_armario[idx][4] = constrain(server.arg("pulso_y").toInt(), LIM_MIN[4], LIM_MAX[4]);
  memoria_ram_armario[idx][5] = constrain(server.arg("garra").toInt(), LIM_MIN[5], LIM_MAX[5]);
  memoria_ram_armario[idx][6] = constrain(server.arg("rotacao").toInt(), LIM_MIN[6], LIM_MAX[6]);

  // Log de confirmação no Monitor Serial
  const char* rotulo = (idx == 9) ? " (Entrega)" : (idx == 10) ? " (Coleta)" : "";
  Serial.printf("✓ Posição [%d]%s GRAVADA na RAM: Base=%d, Ombro=%d, Cotovelo=%d, PulsoX=%d, PulsoY=%d, Garra=%d, Rotação=%d\n",
                idx + 1,
                rotulo,
                memoria_ram_armario[idx][0],
                memoria_ram_armario[idx][1],
                memoria_ram_armario[idx][2],
                memoria_ram_armario[idx][3],
                memoria_ram_armario[idx][4],
                memoria_ram_armario[idx][5],
                memoria_ram_armario[idx][6]);

  server.send(200, "text/plain", "OK");
}

// ===================================================================
// SALVA A CALIBRAÇÃO DA GARRA (tipo = aberta | fechada, valor = ângulo)
// Valem para todas as posições. Recusa valores fora da faixa do slider
// (5 a 175) e aberta igual a fechada. Suporta GET e POST.
// ===================================================================
void handleSalvarGarra() {
  // Trava do modo automático (desligada por padrão)
  if (modo_automatico_ativo) {
    server.send(409, "text/plain", "Braco ocupado");
    return;
  }

  if (!server.hasArg("tipo") || !server.hasArg("valor")) {
    server.send(400, "text/plain", "Parametros ausentes");
    return;
  }

  String tipo = server.arg("tipo");
  int valor = server.arg("valor").toInt();

  if (valor < LIM_MIN[5] || valor > LIM_MAX[5]) {
    server.send(400, "text/plain", "Valor invalido");
    return;
  }

  if (tipo == "aberta") {
    if (valor == garra_fechada) {
      server.send(400, "text/plain", "Aberta e fechada nao podem ser iguais");
      return;
    }
    garra_aberta = valor;
  } 
  else if (tipo == "fechada") {
    if (valor == garra_aberta) {
      server.send(400, "text/plain", "Aberta e fechada nao podem ser iguais");
      return;
    }
    garra_fechada = valor;
  } 
  else {
    server.send(400, "text/plain", "Tipo invalido");
    return;
  }

  Serial.printf("✓ Garra calibrada na RAM: ABERTA=%d, FECHADA=%d\n", garra_aberta, garra_fechada);
  server.send(200, "text/plain", "OK");
}

// ===================================================================
// RETORNA A CALIBRAÇÃO DA GARRA E O ÂNGULO ATUAL (JSON)
// ===================================================================
void handleObterGarra() {
  String json = "{";
  json += "\"aberta\":" + String(garra_aberta) + ",";
  json += "\"fechada\":" + String(garra_fechada) + ",";
  json += "\"atual\":" + String(posicao_atual_servo_7);
  json += "}";

  server.send(200, "application/json", json);
}

// ===================================================================
// RETORNA AS POSIÇÕES DA RAM + STATUS RFID EM JSON
// Todas as 11 posições (9 gavetas + Entrega + Coleta) trazem "ocupado".
// ===================================================================
void handleObterPosicoes() {
  String json = "{";
  for (int i = 0; i < NUM_POSICOES_AJUSTE; i++) {
    String id = "posicao_" + String(i + 1);

    json += "\"" + id + "\":{";
    json += "\"base\":" + String(memoria_ram_armario[i][0]) + ",";
    json += "\"ombro\":" + String(memoria_ram_armario[i][1]) + ",";
    json += "\"cotovelo\":" + String(memoria_ram_armario[i][2]) + ",";
    json += "\"pulso_x\":" + String(memoria_ram_armario[i][3]) + ",";
    json += "\"pulso_y\":" + String(memoria_ram_armario[i][4]) + ",";
    json += "\"Garra\":" + String(memoria_ram_armario[i][5]) + ",";
    json += "\"garra\":" + String(memoria_ram_armario[i][5]) + ",";
    json += "\"rotacao\":" + String(memoria_ram_armario[i][6]);
    if (i < NUM_LEITORES_RFID) {
      json += ",\"ocupado\":" + String(rfid.peca_presente[i] ? "true" : "false");
      json += ",\"leitor_ok\":" + String(rfid.leitor_ok[i] ? "true" : "false");
      json += ",\"uid\":\"" + String(rfid.uid_texto[i]) + "\"";
    }
    json += "}";

    if (i < NUM_POSICOES_AJUSTE - 1) json += ",";
  }
  json += "}";

  server.send(200, "application/json", json);
}

// ===================================================================
// FITA LED: escolhe cor/efeito conforme o estado do braço
// Chamada a cada volta do loop() (não bloqueante, a biblioteca usa millis)
// ===================================================================
// true (fita vermelha) enquanto o usuário está usando o braço:
//   - clicou numa posição (armario.html / ajuste_garra.html) e o braço está indo
//   - está mexendo nos sliders (ajuste_garra.html)
//   - há um processo rodando (armario.html / processo.html)
// Fora disso (e assim que o usuário clica em Parar) a fita fica verde.
bool bracoEmMovimento() {
  // Parar clicado: a fita já volta para o verde (o braço ainda termina a peça
  // atual e vai para a HOME). Para a fita ficar vermelha até o braço chegar na
  // HOME, apague esta linha.
  if (processo_ativo && parar_solicitado) return false;
  if (processo_ativo || indo_para_posicao || garra_movendo) return true;
  return comando_manual_recebido && (millis() - ultimo_comando_manual_ms < TEMPO_SLIDER_MS);
}

const unsigned long INTERVALO_FITA_MS = 25;
unsigned long ultima_atualizacao_fita_ms = 0;

void atualizarFita() {
  if (millis() - ultima_atualizacao_fita_ms < INTERVALO_FITA_MS) return;
  ultima_atualizacao_fita_ms = millis();

  bool movendo = bracoEmMovimento();

  // Avisa no Monitor Serial quando o estado muda (ajuda a conferir o teste)
  if ((int)movendo != fita_estado_anterior) {
    fita_estado_anterior = (int)movendo;
    Serial.println(movendo ? "Fita: braço MOVENDO (vermelho)" : "Fita: braço PARADO (verde)");
  }

  if (movendo) fita.atualizar(COR_BRACO_MOVENDO, EFEITO_BRACO_MOVENDO);
  else         fita.atualizar(COR_BRACO_PARADO,  EFEITO_BRACO_PARADO);
}

// ===================================================================
// BUZZER: 3 bipes na partida; tema do Mario enquanto um processo (guardar/retirar) roda
// Chamada a cada volta do loop() (não bloqueante, a biblioteca usa millis)
// ===================================================================
void atualizarBuzzer() {
  // Desligado pela página Configuração: silêncio total, mesmo durante um processo
  if (!buzzer_habilitado) {
    buzzer_confirmando = false;
    buzzer.atualizar(BUZZER_DESLIGADO);
    return;
  }

  // Processo rodando (guardar ou retirar): Mario até o processo terminar
  if (processo_ativo) {
    buzzer_partida_concluida = true;                 // um processo cortou os bipes da partida
    buzzer_confirmando = false;
    buzzer.atualizar(BUZZER_MARIO_REPETIR);
    return;
  }

  // Confirmação do botão Ligar: 3 bipes, uma vez só
  if (buzzer_confirmando) {
    buzzer.atualizar(BUZZER_TRES_BIPES);
    if (buzzer.terminou()) buzzer_confirmando = false;
    return;
  }

  // Partida do sistema: 3 bipes, uma vez só
  if (!buzzer_partida_concluida) {
    buzzer.atualizar(BUZZER_TRES_BIPES);
    if (buzzer.terminou()) buzzer_partida_concluida = true;
    return;
  }

  buzzer.atualizar(BUZZER_DESLIGADO);                // silêncio
}

// O buzzer roda numa tarefa própria (FreeRTOS), chamada a cada 1 ms, para o ritmo do
// Mario não depender da velocidade do loop() (RFID, LCD, Wi-Fi e fita podem demorar
// dezenas de ms por volta e "esticar" as notas). Prioridade 2 > loop() (prioridade 1).
void tarefaBuzzer(void* parametro) {
  for (;;) {
    atualizarBuzzer();
    vTaskDelay(1);   // 1 tick = 1 ms
  }
}

// ===================================================================
// SUPERVISÓRIO (página garra.html): o braço está operando ou parado?
// Operando = processo rodando (guardar/retirar), indo para uma posição, garra se
// movendo ou sliders sendo usados agora. Diferente da fita, continua "operando"
// depois de clicar em Parar, até o braço terminar a peça e chegar na HOME.
// ===================================================================
bool bracoOperando() {
  if (processo_ativo || indo_para_posicao || garra_movendo) return true;
  return comando_manual_recebido && (millis() - ultimo_comando_manual_ms < TEMPO_SLIDER_MS);
}

// /status-braco -> {"operando":true|false}
void handleStatusBraco() {
  server.send(200, "application/json",
              String("{\"operando\":") + (bracoOperando() ? "true" : "false") + "}");
}

// ===================================================================
// CONFIGURAÇÃO (página configuracao.html): ligar / desligar o buzzer
//   /buzzer-ligar    -> habilita o buzzer e toca 3 bipes de confirmação
//   /buzzer-desligar -> silencia tudo (nenhum som até religar)
//   /status-buzzer   -> só informa o estado atual
// Todas respondem {"buzzer":true|false}. O estado volta a "ligado" ao reiniciar o ESP32.
// ===================================================================
String jsonBuzzer() {
  return String("{\"buzzer\":") + (buzzer_habilitado ? "true" : "false") + "}";
}

void handleBuzzerLigar() {
  buzzer_habilitado = true;
  buzzer_confirmando = true;                         // 3 bipes para o usuário ouvir que ligou
  Serial.println("• Buzzer LIGADO (página Configuração)");
  server.send(200, "application/json", jsonBuzzer());
}

void handleBuzzerDesligar() {
  buzzer_habilitado = false;
  buzzer_partida_concluida = true;                   // não repete os bipes da partida ao religar
  Serial.println("• Buzzer DESLIGADO (página Configuração)");
  server.send(200, "application/json", jsonBuzzer());
}

void handleStatusBuzzer() {
  server.send(200, "application/json", jsonBuzzer());
}

// ===================================================================
// SETUP
// ===================================================================
void setup() {

  // -----------------------------------------------------------------
  // 1) SERVOS PRIMEIRO
  // Os servos só recebem sinal a partir do attach(). Antes disso ficam sem força
  // e o peso do braço faz ele cair. Por isso eles são ligados logo no começo,
  // ANTES do delay, do RFID (11 leitores, lento) e do Wi-Fi.
  // O attach(pino, 90) já manda cada servo para 90° (não é preciso write antes).
  // Um de cada vez, com um pequeno intervalo, para não puxar corrente de todos juntos.
  // -----------------------------------------------------------------
  servo_1.attach(base, posicao_atual_servo_1);
  delay(INTERVALO_ATTACH_MS);
  servo_2.attach(Ombro_1, posicao_atual_servo_2);
  delay(INTERVALO_ATTACH_MS);
  servo_3.attach(Ombro_2, posicao_atual_servo_3);
  delay(INTERVALO_ATTACH_MS);
  servo_4.attach(cotovelo, posicao_atual_servo_4);
  delay(INTERVALO_ATTACH_MS);
  servo_5.attach(pulso_vertical, posicao_atual_servo_5);
  delay(INTERVALO_ATTACH_MS);
  servo_6.attach(pulso_horizontal, posicao_atual_servo_6);
  delay(INTERVALO_ATTACH_MS);
  servo_7.attach(garra, posicao_atual_servo_7);
  delay(INTERVALO_ATTACH_MS);
  servo_8.attach(pino_rotacao, posicao_atual_servo_8);

  // -----------------------------------------------------------------
  // 2) Serial
  // -----------------------------------------------------------------
  Serial.begin(115200);
  delay(1000);
  Serial.println("✓ Servos iniciados em 90°");

  buzzer.iniciar();   // garante o buzzer desligado
  // Os 3 bipes da partida e o tema do Mario tocam nesta tarefa (não mais no loop())
  xTaskCreatePinnedToCore(tarefaBuzzer, "buzzer", 3072, NULL, 2, NULL, 1);

  // Fita LED logo no começo, para já mostrar o estado durante o RFID/Wi-Fi
  fita.iniciar(BRILHO_FITA);
  atualizarFita();

  // Displays LCD no I2C (SDA = GPIO 22, SCL = GPIO 15)
  Wire.begin(PINO_I2C_SDA, PINO_I2C_SCL);

  uint8_t end_coleta  = ENDERECO_LCD_COLETA;
  uint8_t end_entrega = ENDERECO_LCD_ENTREGA;
  bool iniciar_entrega = true;
  int lcds_achados = 0;
  if (LCD_ENDERECO_AUTOMATICO) {
    uint8_t achados[4];
    lcds_achados = procurarLcds(achados, 4);
    if (lcds_achados >= 2) {
      // O LCD com o A0 soldado tem o endereço MENOR (ex.: 0x27 -> 0x26)
      uint8_t menor = achados[0], maior = achados[1];
      end_entrega = LCD_A0_SOLDADO_NA_ENTREGA ? menor : maior;
      end_coleta  = LCD_A0_SOLDADO_NA_ENTREGA ? maior : menor;
    } else {
      iniciar_entrega = false;                             // só achou 0 ou 1 LCD
      if (lcds_achados == 1) end_coleta = achados[0];
    }
    Serial.printf("LCDs achados no I2C: %d (coleta 0x%02X, entrega 0x%02X)\n", lcds_achados, end_coleta, end_entrega);
  }
  lcdColeta.iniciar(end_coleta);
  if (iniciar_entrega) lcdEntrega.iniciar(end_entrega);

  // Tela de partida (fica visível por uns 5 s depois do setup): mostra o endereço de cada LCD.
  // Serve para conferir a ligação sem o Monitor Serial e para ver qual LCD é qual.
  char linha_endereco[17];
  snprintf(linha_endereco, sizeof(linha_endereco), "Endereco 0x%02X", end_coleta);
  lcdColeta.mostrar("LCD COLETA", linha_endereco);
  if (iniciar_entrega) {
    snprintf(linha_endereco, sizeof(linha_endereco), "Endereco 0x%02X", end_entrega);
    lcdEntrega.mostrar("LCD ENTREGA", linha_endereco);
  }
  // Achou só 1 LCD (ex.: os dois com o mesmo endereço): avisa na tela dele
  if (LCD_ENDERECO_AUTOMATICO && lcds_achados == 1) {
    lcdColeta.mostrar("So 1 LCD achado", "Confira o A0");
  }

  // -----------------------------------------------------------------
  // 3) RFID
  // O RST de todos os RC522 fica ligado direto em 3,3 V (sem pino no ESP32, GPIO 22 livre).
  // O reset de cada leitor é feito por software pela biblioteca (PCD_Init).
  // -----------------------------------------------------------------
  delay(50);   // tempo para os leitores estabilizarem antes de iniciar

  // A biblioteca configura o multiplexador, liga o SPI e inicia os 11 leitores
  rfid.tempo_para_sair_ms = TEMPO_CONFIRMAR_LIVRE_MS;
  rfid.iniciar(DEBUG_RFID);

  // -----------------------------------------------------------------
  // 4) Arquivos, Wi-Fi e servidor
  // -----------------------------------------------------------------
  if (!LittleFS.begin()) {
    Serial.println("Erro no LittleFS!");
    return;
  }

  WiFi.softAP(ssid_ap, password_ap);

  // ROTAS DE ARQUIVOS HTML
  server.on("/", []() {
    File file = LittleFS.open("/home.html", "r");
    server.streamFile(file, "text/html");
    file.close();
  });
  server.on("/home.html", []() {
    File file = LittleFS.open("/home.html", "r");
    server.streamFile(file, "text/html");
    file.close();
  });
  server.on("/garra.html", []() {
    File file = LittleFS.open("/garra.html", "r");
    server.streamFile(file, "text/html");
    file.close();
  });
  server.on("/processo.html", []() {
    File file = LittleFS.open("/processo.html", "r");
    server.streamFile(file, "text/html");
    file.close();
  });
  server.on("/armario.html", []() {
    File file = LittleFS.open("/armario.html", "r");
    server.streamFile(file, "text/html");
    file.close();
  });
  server.on("/ajuste_garra.html", []() {
    File file = LittleFS.open("/ajuste_garra.html", "r");
    server.streamFile(file, "text/html");
    file.close();
  });
  server.on("/configuracao.html", []() {
    File file = LittleFS.open("/configuracao.html", "r");
    server.streamFile(file, "text/html");
    file.close();
  });

  // ROTAS WEB API
  server.on("/set-servo", handleSetServo);
  server.on("/salvar-posicao", handleSalvarPosicao); // Suporta GET e POST
  server.on("/obter-posicoes", handleObterPosicoes);
  server.on("/salvar-garra", handleSalvarGarra);     // Suporta GET e POST
  server.on("/obter-garra", handleObterGarra);
  server.on("/ir-posicao", handleIrPosicao);
  server.on("/status-movimento", handleStatusMovimento);
  server.on("/ir-home", handleIrHome);
  server.on("/pose-atual", handlePoseAtual);
  server.on("/iniciar-processo", handleIniciarProcesso);
  server.on("/parar-processo", handlePararProcesso);
  server.on("/status-processo", handleStatusProcesso);
  server.on("/status-braco", handleStatusBraco);
  server.on("/iniciar-retirada", handleIniciarRetirada);
  server.on("/buzzer-ligar", handleBuzzerLigar);
  server.on("/buzzer-desligar", handleBuzzerDesligar);
  server.on("/status-buzzer", handleStatusBuzzer);

  server.serveStatic("/assets", LittleFS, "/assets", "public, max-age=3600");
  //server.serveStatic("/assets", LittleFS, "/assets", "no-cache");
  server.begin();
  lcd_aviso_ate_ms = millis() + 5000;   // mantém a tela de partida dos LCDs visível por 5 s
  Serial.println("✓ Servidor ativo (7 Eixos em RAM, 11 posições com RFID, calibração da garra, processo de guardar)!");
}

void loop() {
  server.handleClient();

  // Movimento do braço até a posição pedida (um passo por volta, sem bloquear)
  atualizarMovimento();

  // Movimento da garra (um passo por volta, sem bloquear)
  atualizarGarra();

  // Processo de guardar peças (máquina de estados, um passo por volta)
  atualizarProcesso();

  // Fita LED (cor e efeito conforme o estado do braço)
  atualizarFita();

  // Buzzer: roda na tarefaBuzzer() (criada no setup), não precisa ser chamado aqui

  // Displays LCD (nome do produto e mensagens dos processos)
  atualizarDisplays();

  // Leitura do RFID em segundo plano: a biblioteca atende UM leitor por chamada
  rfid.atualizar(DEBUG_RFID);
}