#pragma once
#include <Arduino.h>
#include <Adafruit_NeoPixel.h>

// Cores disponíveis
enum CorFita {
   
    COR_VERMELHO,
    COR_VERDE,
    COR_AMARELO
   
};

// Ações disponíveis (usadas quando o modo é MODO_NENHUM)
enum AcaoFita {
    ACAO_ALTERNADO,  // ímpares ligam -> apagam -> pares ligam -> apagam -> repete
    ACAO_COBRINHA,   // gradiente de brilho girando pela fita (cobrinha correndo atrás do rabo)
    ACAO_PISCAR,     // todos os LEDs piscam juntos
    ACAO_FIXO        // todos os LEDs ligados direto
};

// Terceiro critério (inteiro): modo especial da fita
enum ModoFita {
    MODO_NENHUM,     // sem critério: usa cor + ação
    MODO_RAINBOW,    // ignora cor e ação: RGB gamer
    MODO_CONTAGEM    // ignora cor e ação: barra verde/vermelha conforme o valor (0 a 9)
};

class FitaLed {
  public:
    // Construtor (padrão: 56 chips WS2811 no pino 4)
    FitaLed(uint8_t numLeds = 56, uint8_t pinoDados = 4);

    // Funções padronizadas
    void iniciar(uint8_t iluminacao = 80);
    // modo  : MODO_NENHUM, MODO_RAINBOW ou MODO_CONTAGEM
    // valor : usado só no MODO_CONTAGEM (0 a 9; fora da faixa é limitado, decimais são arredondados)
    void atualizar(CorFita cor, AcaoFita acao, int modo = MODO_NENHUM, float valor = 0);
    bool estaOperante();

    // Utilitário
    void apagarTodos();

  private:
    Adafruit_NeoPixel _pixels;
    uint8_t _numLeds;
    uint8_t _pinoDados;
    int _status;            // 0 = OK, 99 = Falha

    // Controle de estado e tempo (sem delay, tudo por millis)
    unsigned long _tempoAnterior;
    uint8_t _passo;         // fase do alternado/piscar ou posição da cabeça da cobrinha
    uint16_t _hue;          // posição atual do arco-íris
    int _modoAnterior;      // detecta mudança de ação/modo
    int _corAnterior;       // detecta mudança de cor
    int _nivelAnterior;     // detecta mudança do valor da contagem
    bool _reiniciar;        // força redesenho imediato

    // Funções internas
    void obterRGB(CorFita cor, uint8_t &r, uint8_t &g, uint8_t &b);
    void executarRainbow();
    void executarContagem(int nivel);
    void executarAlternado(uint8_t r, uint8_t g, uint8_t b);
    void executarCobrinha(uint8_t r, uint8_t g, uint8_t b);
    void executarPiscar(uint8_t r, uint8_t g, uint8_t b);
    void executarFixo(uint8_t r, uint8_t g, uint8_t b);
    bool passouIntervalo(unsigned long intervalo);
};
