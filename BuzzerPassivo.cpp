#include "BuzzerPassivo.h"

// ===================================================================
// BUZZER PASSIVO: o ESP32 gera a frequência de cada nota (PWM / LEDC)
// ===================================================================

// ---------------- Ajustes do tema do Mario ----------------
#define MARIO_TEMPO 200            // quanto maior, mais rápido (igual ao código original)
#define MARIO_OITAVA 2             // 1 = tom original (mais grave) | 2 = uma oitava acima (mais alto em buzzer pequeno)
#define MARIO_PAUSA_REPETICAO 1500 // pausa entre uma volta e outra no modo BUZZER_MARIO_REPETIR (ms)
#define MARIO_PERCENTUAL_SOM 90    // quanto de cada nota fica tocando (1 a 99); o resto é pausa. 90 = igual ao original;
                                   // 80 separa melhor notas iguais seguidas (ex.: as duas primeiras do tema)

// ---------------- Ajustes do "bip bip" e dos "3 bipes" ----------------
#define FREQ_BIPE           2000  // tom dos bipes (Hz). Buzzer passivo costuma ficar mais alto entre 2000 e 4000
#define BIPE_DURACAO_BIP    150   // tempo de cada bip do "bip bip" (ms)
#define BIPE_PAUSA_CURTA    150   // pausa entre os dois bips (ms)
#define BIPE_PAUSA_LONGA    2000  // pausa entre cada "bip bip" (ms)
#define TRES_BIPES_DURACAO  200   // tempo de cada bip dos 3 bipes (ms)
#define TRES_BIPES_PAUSA    150   // pausa entre os bips (ms)

// ---------------- PWM (LEDC) ----------------
#define BUZZER_RESOLUCAO    8     // bits do PWM
#define BUZZER_FREQ_INICIAL 2000  // frequência inicial do PWM (Hz), muda a cada nota
// Só para o ESP32 core 2.x (no core 3.x o canal é escolhido automaticamente).
// Canal alto para não bater com o dos servos, que usam os primeiros canais.
#define BUZZER_CANAL_LEDC   15

#if defined(ESP_ARDUINO_VERSION_MAJOR) && (ESP_ARDUINO_VERSION_MAJOR >= 3)
  #define BUZZER_LEDC_V3 1
#else
  #define BUZZER_LEDC_V3 0
#endif

// ---------------- Notas (Hz) ----------------
#define PAUSA     0
#define NOTA_C4   262
#define NOTA_D4   294
#define NOTA_E4   330
#define NOTA_G4   392
#define NOTA_GS4  415
#define NOTA_A4   440
#define NOTA_AS4  466
#define NOTA_B4   494
#define NOTA_C5   523
#define NOTA_D5   587
#define NOTA_DS5  622
#define NOTA_E5   659
#define NOTA_F5   698
#define NOTA_FS5  740
#define NOTA_G5   784
#define NOTA_A5   880

// Melodia do Super Mario Bros (tema de Koji Kondo, adaptado do código de Robson Couto)
// Cada item vem em pares: {frequência da nota (PAUSA = silêncio), duração}
// Duração: 4 = semínima, 8 = colcheia, etc. Negativo = nota pontuada (+50%)
const int16_t melodia[] = {
  NOTA_E5,8, NOTA_E5,8, PAUSA,8, NOTA_E5,8, PAUSA,8, NOTA_C5,8, NOTA_E5,8, //1
  NOTA_G5,4, PAUSA,4, NOTA_G4,8, PAUSA,4,
  NOTA_C5,-4, NOTA_G4,8, PAUSA,4, NOTA_E4,-4, // 3
  NOTA_A4,4, NOTA_B4,4, NOTA_AS4,8, NOTA_A4,4,
  NOTA_G4,-8, NOTA_E5,-8, NOTA_G5,-8, NOTA_A5,4, NOTA_F5,8, NOTA_G5,8,
  PAUSA,8, NOTA_E5,4, NOTA_C5,8, NOTA_D5,8, NOTA_B4,-4,
  NOTA_C5,-4, NOTA_G4,8, PAUSA,4, NOTA_E4,-4, // repeats from 3
  NOTA_A4,4, NOTA_B4,4, NOTA_AS4,8, NOTA_A4,4,
  NOTA_G4,-8, NOTA_E5,-8, NOTA_G5,-8, NOTA_A5,4, NOTA_F5,8, NOTA_G5,8,
  PAUSA,8, NOTA_E5,4, NOTA_C5,8, NOTA_D5,8, NOTA_B4,-4,

  PAUSA,4, NOTA_G5,8, NOTA_FS5,8, NOTA_F5,8, NOTA_DS5,4, NOTA_E5,8,//7
  PAUSA,8, NOTA_GS4,8, NOTA_A4,8, NOTA_C4,8, PAUSA,8, NOTA_A4,8, NOTA_C5,8, NOTA_D5,8,
  PAUSA,4, NOTA_DS5,4, PAUSA,8, NOTA_D5,-4,
  NOTA_C5,2, PAUSA,2,

  PAUSA,4, NOTA_G5,8, NOTA_FS5,8, NOTA_F5,8, NOTA_DS5,4, NOTA_E5,8,//repeats from 7
  PAUSA,8, NOTA_GS4,8, NOTA_A4,8, NOTA_C4,8, PAUSA,8, NOTA_A4,8, NOTA_C5,8, NOTA_D5,8,
  PAUSA,4, NOTA_DS5,4, PAUSA,8, NOTA_D5,-4,
  NOTA_C5,2, PAUSA,2,

  NOTA_C5,8, NOTA_C5,4, NOTA_C5,8, PAUSA,8, NOTA_C5,8, NOTA_D5,4,//11
  NOTA_E5,8, NOTA_C5,4, NOTA_A4,8, NOTA_G4,2,

  NOTA_C5,8, NOTA_C5,4, NOTA_C5,8, PAUSA,8, NOTA_C5,8, NOTA_D5,8, NOTA_E5,8,//13
  PAUSA,1,
  NOTA_C5,8, NOTA_C5,4, NOTA_C5,8, PAUSA,8, NOTA_C5,8, NOTA_D5,4,
  NOTA_E5,8, NOTA_C5,4, NOTA_A4,8, NOTA_G4,2,
  NOTA_E5,8, NOTA_E5,8, PAUSA,8, NOTA_E5,8, PAUSA,8, NOTA_C5,8, NOTA_E5,4,
  NOTA_G5,4, PAUSA,4, NOTA_G4,4, PAUSA,4,
  NOTA_C5,-4, NOTA_G4,8, PAUSA,4, NOTA_E4,-4, // 19

  NOTA_A4,4, NOTA_B4,4, NOTA_AS4,8, NOTA_A4,4,
  NOTA_G4,-8, NOTA_E5,-8, NOTA_G5,-8, NOTA_A5,4, NOTA_F5,8, NOTA_G5,8,
  PAUSA,8, NOTA_E5,4, NOTA_C5,8, NOTA_D5,8, NOTA_B4,-4,

  NOTA_C5,-4, NOTA_G4,8, PAUSA,4, NOTA_E4,-4, // repeats from 19
  NOTA_A4,4, NOTA_B4,4, NOTA_AS4,8, NOTA_A4,4,
  NOTA_G4,-8, NOTA_E5,-8, NOTA_G5,-8, NOTA_A5,4, NOTA_F5,8, NOTA_G5,8,
  PAUSA,8, NOTA_E5,4, NOTA_C5,8, NOTA_D5,8, NOTA_B4,-4,

  NOTA_E5,8, NOTA_C5,4, NOTA_G4,8, PAUSA,4, NOTA_GS4,4,//23
  NOTA_A4,8, NOTA_F5,4, NOTA_F5,8, NOTA_A4,2,
  NOTA_D5,-8, NOTA_A5,-8, NOTA_A5,-8, NOTA_A5,-8, NOTA_G5,-8, NOTA_F5,-8,

  NOTA_E5,8, NOTA_C5,4, NOTA_A4,8, NOTA_G4,2, //26
  NOTA_E5,8, NOTA_C5,4, NOTA_G4,8, PAUSA,4, NOTA_GS4,4,
  NOTA_A4,8, NOTA_F5,4, NOTA_F5,8, NOTA_A4,2,
  NOTA_B4,8, NOTA_F5,4, NOTA_F5,8, NOTA_F5,-8, NOTA_E5,-8, NOTA_D5,-8,
  NOTA_C5,8, NOTA_E4,4, NOTA_E4,8, NOTA_C4,2,

  NOTA_E5,8, NOTA_C5,4, NOTA_G4,8, PAUSA,4, NOTA_GS4,4,//repeats from 23
  NOTA_A4,8, NOTA_F5,4, NOTA_F5,8, NOTA_A4,2,
  NOTA_D5,-8, NOTA_A5,-8, NOTA_A5,-8, NOTA_A5,-8, NOTA_G5,-8, NOTA_F5,-8,

  NOTA_E5,8, NOTA_C5,4, NOTA_A4,8, NOTA_G4,2, //26
  NOTA_E5,8, NOTA_C5,4, NOTA_G4,8, PAUSA,4, NOTA_GS4,4,
  NOTA_A4,8, NOTA_F5,4, NOTA_F5,8, NOTA_A4,2,
  NOTA_B4,8, NOTA_F5,4, NOTA_F5,8, NOTA_F5,-8, NOTA_E5,-8, NOTA_D5,-8,
  NOTA_C5,8, NOTA_E4,4, NOTA_E4,8, NOTA_C4,2,
  NOTA_C5,8, NOTA_C5,4, NOTA_C5,8, PAUSA,8, NOTA_C5,8, NOTA_D5,8, NOTA_E5,8,
  PAUSA,1,

  NOTA_C5,8, NOTA_C5,4, NOTA_C5,8, PAUSA,8, NOTA_C5,8, NOTA_D5,4, //33
  NOTA_E5,8, NOTA_C5,4, NOTA_A4,8, NOTA_G4,2,
  NOTA_E5,8, NOTA_E5,8, PAUSA,8, NOTA_E5,8, PAUSA,8, NOTA_C5,8, NOTA_E5,4,
  NOTA_G5,4, PAUSA,4, NOTA_G4,4, PAUSA,4,
  NOTA_E5,8, NOTA_C5,4, NOTA_G4,8, PAUSA,4, NOTA_GS4,4,
  NOTA_A4,8, NOTA_F5,4, NOTA_F5,8, NOTA_A4,2,
  NOTA_D5,-8, NOTA_A5,-8, NOTA_A5,-8, NOTA_A5,-8, NOTA_G5,-8, NOTA_F5,-8,

  NOTA_E5,8, NOTA_C5,4, NOTA_A4,8, NOTA_G4,2, //40
  NOTA_E5,8, NOTA_C5,4, NOTA_G4,8, PAUSA,4, NOTA_GS4,4,
  NOTA_A4,8, NOTA_F5,4, NOTA_F5,8, NOTA_A4,2,
  NOTA_B4,8, NOTA_F5,4, NOTA_F5,8, NOTA_F5,-8, NOTA_E5,-8, NOTA_D5,-8,
  NOTA_C5,8, NOTA_E4,4, NOTA_E4,8, NOTA_C4,2,

  //game over sound
  NOTA_C5,-4, NOTA_G4,-4, NOTA_E4,4, //45
  NOTA_A4,-8, NOTA_B4,-8, NOTA_A4,-8, NOTA_GS4,-8, NOTA_AS4,-8, NOTA_GS4,-8,
  NOTA_G4,8, NOTA_D4,8, NOTA_E4,-2
};

const uint16_t TOTAL_NOTAS = sizeof(melodia) / sizeof(melodia[0]) / 2;

// A "game over sound" no fim da melodia tem 12 notas: no modo BUZZER_MARIO_REPETIR ela é pulada
const uint16_t NOTAS_GAME_OVER = 12;

// Duração de uma nota inteira em ms
const unsigned long NOTA_INTEIRA = (60000UL * 4) / MARIO_TEMPO;

// Duração de cada passo do bipe: {bip, pausa curta, bip, pausa longa}
const unsigned long passosBipe[4] = {
    BIPE_DURACAO_BIP,
    BIPE_PAUSA_CURTA,
    BIPE_DURACAO_BIP,
    BIPE_PAUSA_LONGA
};

// Duração de cada passo dos 3 bipes: {bip, pausa, bip, pausa, bip}
const unsigned long passosTresBipes[5] = {
    TRES_BIPES_DURACAO,
    TRES_BIPES_PAUSA,
    TRES_BIPES_DURACAO,
    TRES_BIPES_PAUSA,
    TRES_BIPES_DURACAO
};

BuzzerPassivo::BuzzerPassivo(uint8_t pino, bool ativoEmHigh) {
    _pino = pino;
    _ativoEmHigh = ativoEmHigh;
    _status = 0; // 0 = OK, 99 = Falha

    _modoAnterior = -1;
    _tempoAnterior = 0;
    _buzzerLigado = false;

    _indiceNota = 0;
    _duracaoNota = 0;
    _notaComSom = false;
    _musicaTerminada = false;
    _repetir = false;
    _emPausaRepeticao = false;

    _passoBipe = 0;
    _bipesTerminados = false;
}

void BuzzerPassivo::iniciar() {
#if BUZZER_LEDC_V3
    ledcAttach(_pino, BUZZER_FREQ_INICIAL, BUZZER_RESOLUCAO);
#else
    ledcSetup(BUZZER_CANAL_LEDC, BUZZER_FREQ_INICIAL, BUZZER_RESOLUCAO);
    ledcAttachPin(_pino, BUZZER_CANAL_LEDC);
#endif
    silenciar();
}

bool BuzzerPassivo::estaOperante() {
    return (_status != 99);
}

bool BuzzerPassivo::terminou() {
    return _bipesTerminados;
}

// Toca a frequência pedida (Hz). 0 = silêncio.
void BuzzerPassivo::tocar(uint16_t frequencia) {
    if (frequencia == 0) {
        silenciar();
        return;
    }
#if BUZZER_LEDC_V3
    ledcWriteTone(_pino, frequencia);
#else
    ledcWriteTone(BUZZER_CANAL_LEDC, frequencia);
#endif
    _buzzerLigado = true;
}

// Silêncio: duty 0, o pino fica em LOW (transistor desligado)
void BuzzerPassivo::silenciar() {
#if BUZZER_LEDC_V3
    ledcWriteTone(_pino, 0);
#else
    ledcWriteTone(BUZZER_CANAL_LEDC, 0);
#endif
    _buzzerLigado = false;
}

void BuzzerPassivo::ligar() {
    tocar(FREQ_BIPE);
}

void BuzzerPassivo::desligar() {
    silenciar();
}

void BuzzerPassivo::atualizar(ModoBuzzer modo) {
    if (!estaOperante()) return;

    // Se mudou o modo, recomeça tudo do zero
    if ((int)modo != _modoAnterior) {
        _modoAnterior = (int)modo;
        silenciar();

        _indiceNota = 0;
        _musicaTerminada = false;
        _bipesTerminados = false;
        _emPausaRepeticao = false;
        _repetir = (modo == BUZZER_MARIO_REPETIR);
        _passoBipe = 0;

        if (modo == BUZZER_MARIO || modo == BUZZER_MARIO_REPETIR) {
            iniciarNota();
        } else if (modo == BUZZER_BIPE || modo == BUZZER_TRES_BIPES) {
            ligar();
            _tempoAnterior = millis();
        }
        return;
    }

    switch (modo) {
        case BUZZER_DESLIGADO: break; // já está em silêncio
        case BUZZER_MARIO:         executarMario();     break;
        case BUZZER_MARIO_REPETIR: executarMario();     break;
        case BUZZER_BIPE:          executarBipe();      break;
        case BUZZER_TRES_BIPES:    executarTresBipes(); break;
        default:               silenciar(); _status = 99; break;
    }
}

// Prepara e começa a tocar a nota atual
void BuzzerPassivo::iniciarNota() {
    int frequencia = melodia[_indiceNota * 2];
    int divisor = melodia[_indiceNota * 2 + 1];

    _duracaoNota = NOTA_INTEIRA / abs(divisor);
    if (divisor < 0) {
        _duracaoNota = _duracaoNota * 3 / 2; // nota pontuada: +50%
    }

    _tempoAnterior = millis();
    _notaComSom = (frequencia != PAUSA);

    if (_notaComSom) {
        tocar(frequencia * MARIO_OITAVA);
    } else {
        silenciar();
    }
}

void BuzzerPassivo::executarMario() {
    if (_musicaTerminada) return;

    unsigned long decorrido = millis() - _tempoAnterior;

    // Pausa entre uma volta e outra (só no modo que repete)
    if (_emPausaRepeticao) {
        if (decorrido >= MARIO_PAUSA_REPETICAO) {
            _emPausaRepeticao = false;
            _indiceNota = 0;
            iniciarNota();
        }
        return;
    }

    if (decorrido >= _duracaoNota) {
        // Passa para a próxima nota
        _indiceNota++;
        uint16_t fim = _repetir ? (TOTAL_NOTAS - NOTAS_GAME_OVER) : TOTAL_NOTAS;
        if (_indiceNota >= fim) {
            silenciar();
            if (_repetir) {                  // BUZZER_MARIO_REPETIR: pausa e recomeça
                _emPausaRepeticao = true;
                _tempoAnterior = millis();
            } else {
                _musicaTerminada = true;     // toca uma vez só (para repetir, troque de modo e volte)
            }
            return;
        }
        iniciarNota();
    } else if (_buzzerLigado && decorrido >= (_duracaoNota * MARIO_PERCENTUAL_SOM) / 100) {
        // Toca só parte da nota (MARIO_PERCENTUAL_SOM) e deixa o resto de pausa (separa as notas)
        silenciar();
    }
}

void BuzzerPassivo::executarBipe() {
    if (millis() - _tempoAnterior < passosBipe[_passoBipe]) return;

    _tempoAnterior = millis();
    _passoBipe = (_passoBipe + 1) % 4;

    // Passos 0 e 2 = bip ligado | passos 1 e 3 = pausa
    if (_passoBipe == 0 || _passoBipe == 2) {
        ligar();
    } else {
        silenciar();
    }
}

// 3 bipes e depois silêncio (toca uma vez; terminou() passa a ser true no fim)
void BuzzerPassivo::executarTresBipes() {
    if (_bipesTerminados) return;
    if (millis() - _tempoAnterior < passosTresBipes[_passoBipe]) return;

    _tempoAnterior = millis();
    _passoBipe++;

    if (_passoBipe >= 5) {
        silenciar();
        _bipesTerminados = true;
        return;
    }

    // Passos 0, 2 e 4 = bip ligado | passos 1 e 3 = pausa
    if (_passoBipe % 2 == 0) {
        ligar();
    } else {
        silenciar();
    }
}
