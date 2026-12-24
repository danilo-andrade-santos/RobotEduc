#include "RobDucRFID.h"

LeitorRFID::LeitorRFID(int pino_en, int pino_s0, int pino_s1, int pino_s2, int pino_s3,
                       int pino_sck, int pino_miso, int pino_mosi) :
  _rfid(pino_en, UNUSED_PIN) {      // SS do MFRC522 = SIG do CD4067 (ativo em baixo); RST fixo em 3,3 V (so reset por software, so no leitor selecionado)

  _pino_en   = pino_en;
  _pino_s[0] = pino_s0;
  _pino_s[1] = pino_s1;
  _pino_s[2] = pino_s2;
  _pino_s[3] = pino_s3;
  _pino_sck  = pino_sck;
  _pino_miso = pino_miso;
  _pino_mosi = pino_mosi;

  _proximo = 0;
  _volta = 0;
  _versao = 0;
  for (int i = 0; i < N_LEITORES; i++) {
    _faltas[i] = 0;
    _erros[i] = 0;
    _ausente[i] = false;
    _ausente_desde[i] = 0;
    _ultima_tentativa[i] = 0;
  }
}

void LeitorRFID::_prefixo(int leitor) {
  Serial.printf("[%8lu ms] [RFID] ", millis());
  if (leitor >= 0) Serial.printf("leitor %d | ", leitor);
}

const char* LeitorRFID::_nomeVersao(byte versao) {
  switch (versao) {
    case 0x88: return "clone FM17522";
    case 0x90: return "MFRC522 v0.0";
    case 0x91: return "MFRC522 v1.0";
    case 0x92: return "MFRC522 v2.0";
    case 0xB2: return "clone FM17522_1";
    case 0x12: return "clone falsificado";
    case 0x00:
    case 0xFF: return "SEM RESPOSTA";
    default:   return "desconhecido";
  }
}

void LeitorRFID::_selecionar(uint8_t canal) {
  digitalWrite(_pino_en, HIGH);                          // SIG em HIGH = nenhum leitor selecionado, antes de trocar o canal
  for (uint8_t i = 0; i < 4; i++) digitalWrite(_pino_s[i], (canal >> i) & 0x01);
  delayMicroseconds(10);                                 // tempo de acomodacao do mux
}

// Leitor selecionado esta vivo? Le o registrador de versao (rapido, nao espera timeout).
// 0x00 ou 0xFF = barramento sem resposta (leitor desligado, fio solto ou chip travado).
bool LeitorRFID::_chipResponde() {
  _versao = _rfid.PCD_ReadRegister(MFRC522::VersionReg);
  return (_versao != 0x00 && _versao != 0xFF);
}

// Da o leitor i como defeituoso. So mexe nas variaveis dele; os outros leitores seguem normais.
void LeitorRFID::_marcarFalha(uint8_t i, bool monitoramento) {
  leitor_ok[i] = false;
  if (peca_presente[i]) {                                // sem leitor nao da para saber se a peca esta la
    peca_presente[i] = false;
    total_pecas--;
  }
  uid_texto[i][0] = 0;
  uid_tamanho[i] = 0;
  _faltas[i] = 0;
  _erros[i] = 0;
  _ausente[i] = false;
  _ultima_tentativa[i] = millis();
  if (monitoramento) {
    _prefixo(i);
    Serial.printf("  -> %d erros seguidos: PAROU DE RESPONDER (leitor_ok = false), os outros continuam | confira a ligacao\n", erros_para_falha);
    apresentarValores();
  }
}

// Leitor defeituoso: de tempos em tempos olha so o registrador de versao (rapido).
// Se voltou a responder, inicia o chip e o leitor volta a funcionar sozinho.
void LeitorRFID::_tentarRecuperar(uint8_t i, bool monitoramento) {
  unsigned long agora = millis();
  if (agora - _ultima_tentativa[i] < intervalo_retentativa_ms) return;
  _ultima_tentativa[i] = agora;

  if (monitoramento) {
    _prefixo(i);
    Serial.printf("DEFEITUOSO | retentativa: canal %u selecionado, lendo VersionReg...\n", i);
  }
  _selecionar(i);
  if (_chipResponde()) {
    if (monitoramento) {
      _prefixo(i);
      Serial.printf("  -> respondeu (versao 0x%02X, %s) | PCD_Init() para reiniciar o chip\n", _versao, _nomeVersao(_versao));
    }
    _rfid.PCD_Init();                                    // so inicia se ja respondeu (evita esperar o reset de um chip ausente)
    if (_chipResponde()) {
      leitor_ok[i] = true;
      _erros[i] = 0;
      _faltas[i] = 0;
      if (monitoramento) {
        _prefixo(i);
        Serial.println("  -> VOLTOU A RESPONDER (leitor_ok = true)");
        apresentarValores();
      }
    } else if (monitoramento) {
      _prefixo(i);
      Serial.println("  -> parou de responder depois do PCD_Init(), continua defeituoso");
    }
  } else if (monitoramento) {
    _prefixo(i);
    Serial.printf("  -> continua sem resposta (versao 0x%02X), nova tentativa em %lu ms\n", _versao, intervalo_retentativa_ms);
  }
  digitalWrite(_pino_en, HIGH);
}

void LeitorRFID::iniciar(bool monitoramento) {
  if (monitoramento) {
    Serial.println();
    Serial.println("========== [RFID] INICIANDO ==========");
    Serial.printf("[1/4] pinos | SIG/chip select=%d (EN do CD4067 deve ficar no GND) S0=%d S1=%d S2=%d S3=%d | SCK=%d MISO=%d MOSI=%d | RST=nao usado (ligar em 3,3 V)\n",
                  _pino_en, _pino_s[0], _pino_s[1], _pino_s[2], _pino_s[3], _pino_sck, _pino_miso, _pino_mosi);

    const int   pinos[8]  = {_pino_en, _pino_s[0], _pino_s[1], _pino_s[2], _pino_s[3], _pino_sck, _pino_miso, _pino_mosi};
    const char* nomes[8]  = {"SIG", "S0", "S1", "S2", "S3", "SCK", "MISO", "MOSI"};
    bool conflito = false;
    for (int a = 0; a < 8; a++) {
      for (int b = a + 1; b < 8; b++) {
        if (pinos[a] == pinos[b]) {
          Serial.printf("      ATENCAO: o pino %d esta repetido em %s e %s\n", pinos[a], nomes[a], nomes[b]);
          conflito = true;
        }
      }
      if (pinos[a] >= 34 && pinos[a] <= 39 && a != 6) {
        Serial.printf("      ATENCAO: o pino %d (%s) e so ENTRADA no ESP32, nao funciona como saida\n", pinos[a], nomes[a]);
        conflito = true;
      }
    }
    if (!conflito) Serial.println("      pinos sem repeticao e validos");
    Serial.println("[2/4] configurando S0..S3 e SIG como saida, SIG em HIGH (nenhum leitor selecionado)");
  }
  for (uint8_t i = 0; i < 4; i++) pinMode(_pino_s[i], OUTPUT);
  pinMode(_pino_en, OUTPUT);
  digitalWrite(_pino_en, HIGH);

  if (monitoramento) Serial.printf("[3/4] SPI.begin(SCK=%d, MISO=%d, MOSI=%d)\n", _pino_sck, _pino_miso, _pino_mosi);
  SPI.begin(_pino_sck, _pino_miso, _pino_mosi);

  if (monitoramento) Serial.printf("[4/4] iniciando os %d leitores, um por vez\n", (int)N_LEITORES);
  int ok = 0;
  for (uint8_t i = 0; i < N_LEITORES; i++) {
    if (monitoramento) {
      _prefixo(i);
      Serial.printf("canal %u (S3S2S1S0=%u%u%u%u) selecionado, PCD_Init() (reset)\n", i, (i >> 3) & 1, (i >> 2) & 1, (i >> 1) & 1, i & 1);
    }
    _selecionar(i);
    _rfid.PCD_Init();
    byte versao = _rfid.PCD_ReadRegister(MFRC522::VersionReg);
    leitor_ok[i] = (versao != 0x00 && versao != 0xFF);
    _ultima_tentativa[i] = millis();
    digitalWrite(_pino_en, HIGH);
    if (leitor_ok[i]) ok++;

    if (monitoramento) {
      _prefixo(i);
      Serial.printf("  -> VersionReg = 0x%02X (%s) | %s\n", versao, _nomeVersao(versao),
                    leitor_ok[i] ? "OK" : "SEM RESPOSTA, confira a ligacao (os outros funcionam normalmente)");
    }
  }
  if (monitoramento) {
    Serial.printf("========== [RFID] PRONTO: %d de %d leitores respondendo ==========\n", ok, (int)N_LEITORES);
    if (ok < N_LEITORES) {
      Serial.print("      sem resposta:");
      for (int i = 0; i < N_LEITORES; i++) if (!leitor_ok[i]) Serial.printf(" %d", i);
      Serial.printf(" (cada um sera testado de novo a cada %lu ms)\n", intervalo_retentativa_ms);
    }
  }
}

void LeitorRFID::atualizar(bool monitoramento) {
  uint8_t i = _proximo;                                  // rodizio: um leitor por chamada
  _proximo = (_proximo + 1) % N_LEITORES;
  if (i == 0) _volta++;

  if (!leitor_ok[i]) {                                   // leitor defeituoso: so tenta recuperar de tempos em tempos
    _tentarRecuperar(i, monitoramento);
    return;
  }

  // ---------- le a tag (WUPA acorda tag nova e tag que ja estava em espera) ----------
  _selecionar(i);

  byte atqa[2];
  byte tamAtqa = sizeof(atqa);
  MFRC522::StatusCode st = _rfid.PICC_WakeupA(atqa, &tamAtqa);
  bool acordou = (st == MFRC522::STATUS_OK || st == MFRC522::STATUS_COLLISION);
  bool achou = acordou && _rfid.PICC_ReadCardSerial();

  char novo[32] = "";
  if (achou) {
    byte tam = _rfid.uid.size;
    if (tam > TAM_UID_MAX) tam = TAM_UID_MAX;
    for (byte b = 0; b < tam; b++) {
      sprintf(novo + b * 3, b < tam - 1 ? "%02X:" : "%02X", _rfid.uid.uidByte[b]);
    }
    uid_tamanho[i] = tam;
    for (byte b = 0; b < tam; b++) uid[i][b] = _rfid.uid.uidByte[b];

    _rfid.PICC_HaltA();                                  // coloca a tag em espera; o WUPA a acorda na proxima volta
    _rfid.PCD_StopCrypto1();
  }

  // Sem tag: confere se o leitor ainda esta vivo (ainda selecionado). Leitor mudo vira defeituoso.
  bool vivo = achou || _chipResponde();
  digitalWrite(_pino_en, HIGH);

  if (monitoramento) {                                   // passo 1: o que o leitor devolveu
    _prefixo(i);
    Serial.printf("volta %lu | canal %u (S3S2S1S0=%u%u%u%u) | WUPA: ", _volta, i, (i >> 3) & 1, (i >> 2) & 1, (i >> 1) & 1, i & 1);
    Serial.print(MFRC522::GetStatusCodeName(st));
    if (achou)        Serial.printf(" | UID lido: %s (%u bytes), tag em espera (HaltA)", novo, uid_tamanho[i]);
    else if (acordou) Serial.print(" | tag acordou mas o UID nao foi lido");
    else              Serial.print(" | sem tag");
    if (achou) Serial.print(" | chip vivo (tag respondeu)");
    else       Serial.printf(" | chip %s (versao 0x%02X)", vivo ? "vivo" : "MUDO", _versao);
    Serial.printf(" | peca: %s | erros %u/%d | ausente ha %lu/%lu ms\n", peca_presente[i] ? "sim" : "nao",
                  _erros[i], erros_para_falha, _ausente[i] ? (millis() - _ausente_desde[i]) : 0UL, tempo_para_sair_ms);
  }

  if (!vivo) {
    _erros[i]++;
    if (monitoramento) {
      _prefixo(i);
      Serial.printf("  -> chip mudo: erro %u/%d (nao conta como peca retirada)\n", _erros[i], erros_para_falha);
    }
    if (_erros[i] >= erros_para_falha) _marcarFalha(i, monitoramento);
    return;
  }
  _erros[i] = 0;

  // ---------- passo 2: atualiza as variaveis e avisa no Serial ----------
  if (achou) {
    if (_ausente[i] && monitoramento) {
      _prefixo(i);
      Serial.printf("  -> tag voltou apos %lu ms (menos de %lu ms): ausencia ignorada, peca continua presente\n",
                    millis() - _ausente_desde[i], tempo_para_sair_ms);
    }
    _ausente[i] = false;                                 // a tag foi vista: zera o tempo de ausencia
    _faltas[i] = 0;

    if (!peca_presente[i]) {                             // false -> true: peca chegou
      peca_presente[i] = true;
      strcpy(uid_texto[i], novo);
      total_pecas++;
      if (monitoramento) {
        _prefixo(i);
        Serial.printf("  -> PECA PRESENTE: false -> true | ID: %s | total de pecas: %d\n", novo, total_pecas);
        apresentarValores();
      }
    } else if (strcmp(novo, uid_texto[i]) != 0) {        // trocou de tag sem o leitor ficar vazio
      if (monitoramento) {
        _prefixo(i);
        Serial.printf("  -> TAG TROCADA | antes: %s | agora: %s\n", uid_texto[i], novo);
      }
      strcpy(uid_texto[i], novo);
      if (monitoramento) apresentarValores();
    } else if (monitoramento) {
      _prefixo(i);
      Serial.printf("  -> mesma tag de antes (%s), nada mudou\n", novo);
    }

  } else if (peca_presente[i]) {
    // Filtro por TEMPO: so vira "livre" se a tag ficar sem ser vista por tempo_para_sair_ms SEGUIDOS.
    // Qualquer leitura com a tag (acima) zera a contagem, entao falhas curtas nao mudam nada.
    if (!_ausente[i]) {
      _ausente[i] = true;
      _ausente_desde[i] = millis();
    }
    _faltas[i]++;
    unsigned long ausente_ms = millis() - _ausente_desde[i];

    if (ausente_ms >= tempo_para_sair_ms) {              // true -> false: peca saiu
      peca_presente[i] = false;
      total_pecas--;
      if (monitoramento) {
        _prefixo(i);
        Serial.printf("  -> tag nao vista ha %lu ms (limite %lu ms): PECA PRESENTE: true -> false | saiu o ID: %s | total de pecas: %d\n",
                      ausente_ms, tempo_para_sair_ms, uid_texto[i], total_pecas);
      }
      uid_texto[i][0] = 0;
      uid_tamanho[i] = 0;
      _faltas[i] = 0;
      _ausente[i] = false;
      if (monitoramento) apresentarValores();
    } else if (monitoramento) {
      _prefixo(i);
      Serial.printf("  -> tag nao vista ha %lu de %lu ms, a peca ainda conta como presente\n", ausente_ms, tempo_para_sair_ms);
    }
  }
}

void LeitorRFID::apresentarValores() {
  Serial.println("----- RFID -----");
  for (int i = 0; i < N_LEITORES; i++) {
    Serial.print("leitor_");
    Serial.print(i);
    Serial.print(" | ok: ");
    Serial.print(leitor_ok[i]);
    Serial.print(" | peca: ");
    Serial.print(peca_presente[i]);
    Serial.print(" | ID: ");
    Serial.println(peca_presente[i] ? uid_texto[i] : "-");
  }
  Serial.print("Total de pecas: ");
  Serial.println(total_pecas);
}
