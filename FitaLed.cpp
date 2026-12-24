#include "FitaLed.h"

// Chaves internas para detectar mudança de modo (fora da faixa das ações)
#define CHAVE_RAINBOW  101
#define CHAVE_CONTAGEM 102

FitaLed::FitaLed(uint8_t numLeds, uint8_t pinoDados)
  : _pixels(numLeds, pinoDados, NEO_BRG + NEO_KHZ800) {
    _numLeds = numLeds;
    _pinoDados = pinoDados;
    _status = 0; // 0 = OK, 99 = Falha

    _tempoAnterior = 0;
    _passo = 0;
    _hue = 0;
    _modoAnterior = -1;
    _corAnterior = -1;
    _nivelAnterior = -1;
    _reiniciar = true;
}

void FitaLed::iniciar(uint8_t iluminacao) {
    _pixels.begin();
    _pixels.setBrightness(iluminacao);
    apagarTodos();
}

bool FitaLed::estaOperante() {
    return (_status != 99);
}

void FitaLed::apagarTodos() {
    _pixels.clear();
    _pixels.show();
}

void FitaLed::obterRGB(CorFita cor, uint8_t &r, uint8_t &g, uint8_t &b) {
    switch (cor) {
        
        case COR_VERMELHO: r = 255; g = 0;   b = 0;   break;
        case COR_VERDE:    r = 0;   g = 255; b = 0;   break;
        case COR_AMARELO:  r = 255; g = 255; b = 0;   break;
       
      
        default:           r = 0;   g = 0;   b = 0;   _status = 99; break;
    }
}

// Retorna true quando já passou o intervalo (ou quando precisa redesenhar)
bool FitaLed::passouIntervalo(unsigned long intervalo) {
    unsigned long tempoAtual = millis();

    if (!_reiniciar && (tempoAtual - _tempoAnterior < intervalo)) {
        return false;
    }

    _tempoAnterior = tempoAtual;
    _reiniciar = false;
    return true;
}

void FitaLed::atualizar(CorFita cor, AcaoFita acao, int modo, float valor) {
    if (!estaOperante()) return;

    // Valor da contagem: limita em 0 a 9 e arredonda para o inteiro mais próximo
    if (valor < 0) valor = 0;
    if (valor > 9) valor = 9;
    int nivel = (int)(valor + 0.5);

    // Define qual animação está ativa (modo desconhecido é tratado como MODO_NENHUM)
    int chave;
    if (modo == MODO_RAINBOW) {
        chave = CHAVE_RAINBOW;
    } else if (modo == MODO_CONTAGEM) {
        chave = CHAVE_CONTAGEM;
    } else {
        chave = (int)acao;
    }

    // Se mudou o modo, a cor ou o nível da contagem, recomeça a animação do zero
    if (chave != _modoAnterior || (int)cor != _corAnterior || nivel != _nivelAnterior) {
        _modoAnterior = chave;
        _corAnterior = (int)cor;
        _nivelAnterior = nivel;
        _passo = 0;
        _reiniciar = true;
    }

    // Rainbow e contagem têm prioridade: cor e ação são ignoradas
    if (chave == CHAVE_RAINBOW) {
        executarRainbow();
        return;
    }

    if (chave == CHAVE_CONTAGEM) {
        executarContagem(nivel);
        return;
    }

    uint8_t r, g, b;
    obterRGB(cor, r, g, b);
    if (!estaOperante()) return;

    switch (acao) {
        case ACAO_ALTERNADO: executarAlternado(r, g, b); break;
        case ACAO_COBRINHA:  executarCobrinha(r, g, b);  break;
        case ACAO_PISCAR:    executarPiscar(r, g, b);    break;
        case ACAO_FIXO:      executarFixo(r, g, b);      break;
        default:             _status = 99;               break;
    }
}

// RGB gamer padrão: arco-íris girando pela fita
void FitaLed::executarRainbow() {
    if (!passouIntervalo(20)) return;

    for (int i = 0; i < _numLeds; i++) {
        uint16_t pixelHue = _hue + (uint16_t)((i * 65536L) / _numLeds);
        _pixels.setPixelColor(i, _pixels.gamma32(_pixels.ColorHSV(pixelHue)));
    }
    _pixels.show();

    _hue += 512; // velocidade do arco-íris
}

// Contagem: nível 9 = 100% verde, nível 0 = 100% vermelho
// O verde começa no início da fita e o vermelho ocupa o resto até o fim
void FitaLed::executarContagem(int nivel) {
    if (!_reiniciar) return; // só redesenha quando o nível muda
    _reiniciar = false;

    // Quantidade de LEDs verdes (arredondada)
    int ledsVerdes = (nivel * _numLeds + 4) / 9;

    for (int i = 0; i < _numLeds; i++) {
        if (i < ledsVerdes) {
            _pixels.setPixelColor(i, _pixels.Color(0, 255, 0));
        } else {
            _pixels.setPixelColor(i, _pixels.Color(255, 0, 0));
        }
    }
    _pixels.show();
}

// Fases: 0 = ímpares ligados, 1 = tudo apagado, 2 = pares ligados, 3 = tudo apagado
// Numeração contada a partir de 1: LED 1, 3, 5... são os ímpares (índices 0, 2, 4...)
void FitaLed::executarAlternado(uint8_t r, uint8_t g, uint8_t b) {
    if (!passouIntervalo(400)) return;

    _pixels.clear();

    if (_passo == 0 || _passo == 2) {
        // fase 0 liga índices pares (LEDs ímpares); fase 2 liga índices ímpares (LEDs pares)
        uint8_t inicio = (_passo == 0) ? 0 : 1;
        for (int i = inicio; i < _numLeds; i += 2) {
            _pixels.setPixelColor(i, _pixels.Color(r, g, b));
        }
    }

    _pixels.show();
    _passo = (_passo + 1) % 4;
}

// Todos os LEDs ligados, cada um mais fraco que o anterior, girando pela fita
void FitaLed::executarCobrinha(uint8_t r, uint8_t g, uint8_t b) {
    if (!passouIntervalo(65)) return;

    for (int i = 0; i < _numLeds; i++) {
        // distância do LED até a cabeça da cobrinha (0 = cabeça)
        int distancia = (_passo - i + _numLeds) % _numLeds;

        // fator vai de 255 (cabeça) até perto de 0 (cauda)
        int fator = 255 - (distancia * 255) / _numLeds;
        fator = (fator * fator) / 255; // curva quadrática deixa o degradê mais natural

        _pixels.setPixelColor(i, _pixels.Color((r * fator) / 255,
                                               (g * fator) / 255,
                                               (b * fator) / 255));
    }
    _pixels.show();

    _passo = (_passo + 1) % _numLeds;
}

// Todos os LEDs piscam juntos
void FitaLed::executarPiscar(uint8_t r, uint8_t g, uint8_t b) {
    if (!passouIntervalo(500)) return;

    uint32_t corLigada = (_passo == 0) ? _pixels.Color(r, g, b) : 0;

    for (int i = 0; i < _numLeds; i++) {
        _pixels.setPixelColor(i, corLigada);
    }
    _pixels.show();

    _passo = (_passo + 1) % 2;
}

// Todos os LEDs ligados direto (só redesenha quando muda cor/modo)
void FitaLed::executarFixo(uint8_t r, uint8_t g, uint8_t b) {
    if (!_reiniciar) return;
    _reiniciar = false;

    for (int i = 0; i < _numLeds; i++) {
        _pixels.setPixelColor(i, _pixels.Color(r, g, b));
    }
    _pixels.show();
}
