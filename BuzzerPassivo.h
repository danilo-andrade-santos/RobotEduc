#pragma once
#include <Arduino.h>

// ===================================================================
// BUZZER PASSIVO (ligado por transistor NPN: GPIO -> resistor -> base)
// A classe gera a frequência de cada nota (PWM do ESP32, LEDC).
// ===================================================================

// Modos disponíveis
enum ModoBuzzer {
    BUZZER_DESLIGADO,    // buzzer em silêncio
    BUZZER_MARIO,        // tema do Super Mario Bros (toca uma vez, com a música "game over" no fim)
    BUZZER_BIPE,         // "bip bip" espaçado, em sequência infinita
    BUZZER_TRES_BIPES,   // 3 bipes e silêncio (toca uma vez; terminou() avisa quando acabou)
    BUZZER_MARIO_REPETIR // tema do Mario repetindo (sem o "game over") até trocar de modo
};

class BuzzerPassivo {
  public:
    // pino: GPIO ligado ao transistor do buzzer
    // ativoEmHigh: mantido só por compatibilidade com o .ino (com buzzer passivo é ignorado;
    //              o circuito com transistor NPN fica em silêncio com o pino em LOW)
    BuzzerPassivo(uint8_t pino, bool ativoEmHigh = true);

    // Funções padronizadas
    void iniciar();
    void atualizar(ModoBuzzer modo);
    bool estaOperante();
    // true quando um modo de execução única (BUZZER_TRES_BIPES) já terminou
    bool terminou();

    // Utilitário
    void desligar();

  private:
    uint8_t _pino;
    bool _ativoEmHigh;
    int _status;                // 0 = OK, 99 = Falha

    // Controle de estado e tempo (sem delay, tudo por millis)
    int _modoAnterior;          // detecta mudança de modo
    unsigned long _tempoAnterior;
    bool _buzzerLigado;

    // Mario
    uint16_t _indiceNota;       // posição atual na melodia
    unsigned long _duracaoNota; // duração total da nota atual (ms)
    bool _notaComSom;           // true = nota | false = pausa
    bool _musicaTerminada;
    bool _repetir;              // true no modo BUZZER_MARIO_REPETIR
    bool _emPausaRepeticao;     // pausa entre uma volta e outra da música

    // Bipe
    uint8_t _passoBipe;
    bool _bipesTerminados;      // 3 bipes já terminaram

    // Funções internas
    void tocar(uint16_t frequencia);   // toca a frequência (Hz); 0 = silêncio
    void silenciar();
    void ligar();                      // bip (frequência FREQ_BIPE)
    void executarMario();
    void iniciarNota();
    void executarBipe();
    void executarTresBipes();
};
