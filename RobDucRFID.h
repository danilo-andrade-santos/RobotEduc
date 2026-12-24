#pragma once
#include <Arduino.h>
#include <SPI.h>
#include <MFRC522.h>

// ===================================================================
// LeitorRFID: 11 leitores RC522 em SPI compartilhado, com o CD4067
// (modulo V599) gerando o chip select de cada um.
// O .ino so le as variaveis abaixo; a biblioteca faz todo o resto.
//
// Esquema fisico (padroes do construtor):
//   CD4067: S0=32  S1=33  S2=27  S3=21  SIG=5 (chip select, e o "pino_en" do construtor)  EN(INH)=GND
//   C0..C10 -> SDA dos leitores 0..10 (cada um com pull-up 10k para 3,3 V)
//   SPI compartilhado: SCK=16  MISO=34  MOSI=17
//   RST dos RC522: todos ligados em 3,3 V, o codigo nao usa pino de RST (IRQ nao usado)
//   SDA de cada leitor: resistor de 10k para 3,3 V (obrigatorio: canal solto do mux nao pode flutuar)
//
// FALHA DE UM LEITOR NAO PARA OS OUTROS:
//   - cada leitor tem o proprio estado (leitor_ok[i]); leitor com problema e pulado
//   - leitor que nao responde no iniciar() fica leitor_ok[i] = false e e testado de novo
//     sozinho a cada "intervalo_retentativa_ms" (se voltar a responder, volta a funcionar)
//   - leitor que para de responder DEPOIS de iniciado e detectado e tambem vira leitor_ok[i] = false
//   - enquanto leitor_ok[i] = false: peca_presente[i] = false e uid_texto[i] = "" (valor nao confiavel)
//
// MONITORAMENTO: iniciar(true) e atualizar(true) escrevem no Serial cada passo
// (pinos, versao de cada chip, cada leitura, cada decisao). Com false nao escrevem nada.
// ===================================================================
class LeitorRFID {
  public:
    enum { N_LEITORES = 11, TAM_UID_MAX = 10 };

    LeitorRFID(int pino_en = 5, int pino_s0 = 32, int pino_s1 = 33, int pino_s2 = 27, int pino_s3 = 21,
               int pino_sck = 16, int pino_miso = 34, int pino_mosi = 17);

    // Funcoes padronizadas
    void iniciar(bool monitoramento = false);      // setup(): liga o SPI e inicia os leitores
    void atualizar(bool monitoramento = false);    // loop(): atende UM leitor por chamada (rodizio pelos leitores)
    void apresentarValores();                      // imprime a tabela dos leitores no Serial

    // ---------- LER (biblioteca -> .ino) ----------
    bool peca_presente[N_LEITORES] = {};       // true ENQUANTO a tag esta sobre o leitor; false quando sai
    char uid_texto[N_LEITORES][32] = {};       // ID da tag presente, ex.: "04:A3:5B:6E" ("" quando nao ha tag)
    byte uid[N_LEITORES][TAM_UID_MAX] = {};    // ID da tag presente em bytes
    byte uid_tamanho[N_LEITORES] = {};         // quantos bytes validos em uid[][] (0 = sem tag)
    bool leitor_ok[N_LEITORES] = {};           // false = leitor sem resposta (confira a ligacao); os outros continuam normais
    int  total_pecas = 0;                      // quantos leitores tem peca agora

    // ---------- AJUSTE ----------
    unsigned long tempo_para_sair_ms = 3000;   // tempo SEGUIDO sem ver a tag para dar a peca como retirada (se a tag voltar antes, nada muda)
    int erros_para_falha = 3;                  // leituras seguidas com o chip mudo para dar o leitor como defeituoso
    unsigned long intervalo_retentativa_ms = 3000;   // de quanto em quanto tempo testar de novo um leitor defeituoso

  private:
    void _prefixo(int leitor = -1);            // "[  tempo ms] [RFID] leitor i | "
    const char* _nomeVersao(byte versao);
    void _selecionar(uint8_t canal);
    bool _chipResponde();                      // true se o leitor selecionado responde (VersionReg valido)
    void _marcarFalha(uint8_t i, bool monitoramento);
    void _tentarRecuperar(uint8_t i, bool monitoramento);

    MFRC522 _rfid;

    int _pino_en;
    int _pino_s[4];
    int _pino_sck;
    int _pino_miso;
    int _pino_mosi;

    uint8_t _proximo;
    unsigned long _volta;                      // quantos rodizios completos (0..10) ja foram feitos
    byte _versao;                              // ultimo VersionReg lido por _chipResponde()
    uint8_t _faltas[N_LEITORES];
    uint8_t _erros[N_LEITORES];
    bool _ausente[N_LEITORES];                 // true enquanto a tag nao esta sendo vista (contando o tempo)
    unsigned long _ausente_desde[N_LEITORES];  // millis() da primeira leitura sem tag desta ausencia
    unsigned long _ultima_tentativa[N_LEITORES];
};
