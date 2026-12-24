#include "DisplayLcd.h"

#define LCD_COLUNAS 16
#define LCD_LINHAS  2

// Contador compartilhado entre os objetos: define quem é ENTRADA e quem é SAIDA
uint8_t DisplayLcd::_totalIniciados = 0;

DisplayLcd::DisplayLcd() {
    _lcd = nullptr;
    _endereco = 0;
    _status = 0; // 0 = OK, 99 = Falha
    _iniciado = false;
    _titulo = nullptr;
    _textoAnterior[0] = '\0';
    _linha1Anterior[0] = '\0';
    _linha2Anterior[0] = '\0';
    _forcarDesenho = true;
}

DisplayLcd::~DisplayLcd() {
    if (_lcd != nullptr) {
        delete _lcd;
    }
}

void DisplayLcd::iniciar(uint8_t endereco) {
    if (_iniciado) return;

    _endereco = endereco;

    // Ordem de inicialização: 1º objeto = ENTRADA, 2º objeto = SAIDA
    if (_titulo == nullptr) {
        _titulo = (_totalIniciados == 0) ? "ENTRADA" : "SAIDA";
        _totalIniciados++;
    }

    // Se o endereço não responde, avisa no Serial e lista o que existe na linha
    if (!enderecoExiste(endereco)) {
        _status = 99;
        Serial.print("LCD nao encontrado no endereco 0x");
        if (endereco < 16) Serial.print("0");
        Serial.println(endereco, HEX);
        varrerI2C();
        return;
    }

    _status = 0;
    _lcd = new LiquidCrystal_I2C(endereco, LCD_COLUNAS, LCD_LINHAS);
    _lcd->init();
    _lcd->backlight();
    _iniciado = true;

    // Tela inicial: título e "VAZIA"
    _forcarDesenho = true;
    atualizar(false, "");
}

bool DisplayLcd::estaOperante() {
    return (_status != 99);
}

void DisplayLcd::atualizar(bool pecaPresente, const char* uid) {
    if (!_iniciado || !estaOperante()) return;

    // Define o texto da segunda linha
    char texto[LCD_COLUNAS + 1];
    if (!pecaPresente) {
        strcpy(texto, "VAZIA");
    } else if (uid == nullptr || uid[0] == '\0') {
        strcpy(texto, "SEM ID");
    } else {
        strncpy(texto, uid, LCD_COLUNAS); // o LCD só comporta 16 caracteres
        texto[LCD_COLUNAS] = '\0';
    }

    // Só redesenha se algo mudou
    if (!_forcarDesenho && strcmp(texto, _textoAnterior) == 0) return;

    _forcarDesenho = false;
    strcpy(_textoAnterior, texto);

    escreverCentralizado(0, _titulo);
    escreverCentralizado(1, texto);
}

// Mostra duas linhas, cada uma centralizada. Só redesenha se algum texto mudou
// (evita piscar a tela e tráfego I2C desnecessário).
void DisplayLcd::mostrar(const char* linha1, const char* linha2) {
    if (!_iniciado || !estaOperante()) return;
    if (linha1 == nullptr) linha1 = "";
    if (linha2 == nullptr) linha2 = "";

    char l1[LCD_COLUNAS + 1];
    char l2[LCD_COLUNAS + 1];
    strncpy(l1, linha1, LCD_COLUNAS);  l1[LCD_COLUNAS] = '\0';
    strncpy(l2, linha2, LCD_COLUNAS);  l2[LCD_COLUNAS] = '\0';

    if (strcmp(l1, _linha1Anterior) == 0 && strcmp(l2, _linha2Anterior) == 0) return;

    strcpy(_linha1Anterior, l1);
    strcpy(_linha2Anterior, l2);

    escreverCentralizado(0, l1);
    escreverCentralizado(1, l2);
}

// Testa se existe algum dispositivo respondendo no endereço
bool DisplayLcd::enderecoExiste(uint8_t endereco) {
    Wire.beginTransmission(endereco);
    return (Wire.endTransmission() == 0);
}

// Varredura rápida de todos os endereços possíveis da linha I2C
void DisplayLcd::varrerI2C() {
    Serial.println("Varredura I2C iniciada...");

    uint8_t encontrados = 0;
    for (uint8_t endereco = 1; endereco < 127; endereco++) {
        if (enderecoExiste(endereco)) {
            Serial.print("Dispositivo encontrado em 0x");
            if (endereco < 16) Serial.print("0");
            Serial.println(endereco, HEX);
            encontrados++;
        }
    }

    if (encontrados == 0) {
        Serial.println("Nenhum dispositivo encontrado. Confira fiação (SDA/SCL) e alimentação.");
    } else {
        Serial.print("Total de dispositivos: ");
        Serial.println(encontrados);
    }
}

// Escreve o texto centralizado na linha, preenchendo o resto com espaços
void DisplayLcd::escreverCentralizado(uint8_t linha, const char* texto) {
    char buffer[LCD_COLUNAS + 1];
    memset(buffer, ' ', LCD_COLUNAS);
    buffer[LCD_COLUNAS] = '\0';

    uint8_t tamanho = strlen(texto);
    if (tamanho > LCD_COLUNAS) tamanho = LCD_COLUNAS;

    uint8_t margem = (LCD_COLUNAS - tamanho) / 2;
    memcpy(buffer + margem, texto, tamanho);

    _lcd->setCursor(0, linha);
    _lcd->print(buffer);
}
