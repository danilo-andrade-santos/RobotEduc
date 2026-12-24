# Robot Educ 4.0

**Desenvolvimento e validação de uma célula didática de manufatura robótica para aplicações na Indústria 4.0**

Trabalho de Conclusão de Curso do Técnico em Mecatrônica do SENAI “Almirante Tamandaré”, São Bernardo do Campo (SP), 2026.

![Protótipo do Robot Educ 4.0](docs/fotos/Foto_Projeto_1.jpg)

## Sobre o projeto

O Robot Educ 4.0 é uma célula de manufatura flexível, didática e de baixo custo, para o ensino de Indústria 4.0 e IIoT. Um braço robótico guarda e retira peças de um armário 3×3, a tecnologia RFID identifica cada uma, e tudo é comandado por uma página web hospedada no próprio ESP32.

## Funcionalidades

- Armazenamento automático de 1 a 9 peças na primeira posição livre.
- Retirada das peças escolhidas até o ponto de entrega.
- 11 leitores RFID: 9 no armário, 1 na coleta e 1 na entrega.
- Braço com 6 eixos e garra, acionado por 8 servos (2 no ombro).
- Ajuste e salvamento das posições pela página web.
- Dois LCDs, fita de LED de estado e buzzer.

## Galeria

| Protótipo | Projeto do armário | Projeto da mesa |
|---|---|---|
| ![Protótipo](docs/fotos/Foto_Projeto_2.jpg) | ![Armário](docs/fotos/Projeto_Armario.png) | ![Mesa](docs/fotos/Projeto_Mesa.png) |

![Peça](docs/fotos/Peca.png)

### Telas do site

| Inicial | Colocar peças | Coletar peças | Ajuste da garra |
|---|---|---|---|
| ![Tela inicial](docs/fotos/Foto_Tela_Inicial_Site.jpg) | ![Colocar peças](docs/fotos/Foto_Site_Colocar_Pecas.jpg) | ![Coletar peças](docs/fotos/Foto_Site_Coletar_Pecas.jpg) | ![Ajuste da garra](docs/fotos/Foto_Site_Ajuste_Garra.jpg) |

## Documentos

- [Artigo](docs/Artigo_UniSenai.pdf)
- [Slides do pitch](docs/Slide_Pitch.pdf)
- [Banner](docs/Banner_RobotEduc.pptx)

## Vídeos

- [Funcionamento completo]([COLE_AQUI_O_LINK_DO_YOUTUBE](https://www.youtube.com/shorts/h8iSwA39bC0))

## Hardware

| Item | Quantidade |
|---|---|
| ESP32 | 1 |
| Leitor RFID RC522 | 11 |
| Multiplexador CD74HC4067 | 1 |
| Servo MG996R / MG995 | 4 |
| Servo MG90S | 4 |
| LCD 16x2 com módulo I2C | 2 |
| Fita de LED endereçável (WS2811), 56 LEDs em uso | 1 |
| Buzzer passivo, transistor BC548 e resistor de 1 kΩ | 1 de cada |
| Buffer SN74HCT245N | 1 |
| Fonte chaveada 12 V 20 A | 2 |
| Regulador LM2596 | 1 |
| Rolamentos 6203ZZ (2) e 608ZZ (1) | 3 |
| Peças impressas em 3D (PET-G) | 1 kit |

O custo estimado dos materiais é de cerca de **R$ 917**. Desse total, o **SENAI forneceu cerca de R$ 500** em componentes, como os sensores RFID, as fontes e o ESP32.

## Ligações principais

| Função | GPIO |
|---|---|
| Base | 4 |
| Ombro (2 servos) | 13 e 14 |
| Cotovelo | 18 |
| Pulso vertical | 19 |
| Pulso horizontal | 23 |
| Garra | 25 |
| Rotação | 26 |
| Multiplexador S0, S1, S2, S3 | 32, 33, 27, 21 |
| Multiplexador SIG | 5 |
| SPI: SCK, MISO, MOSI | 16, 34, 17 |
| LCDs: SDA, SCL | 22, 15 |
| Fita de LED | 12 |
| Buzzer | 2 |

> Alimente os servos com fonte própria, na tensão deles (**nunca direto em 12 V**), e una o GND da fonte ao GND do ESP32.

## Como usar

### 1. Preparar a Arduino IDE

1. Instale a Arduino IDE 2.2.1 ou mais recente.
2. No Gerenciador de Placas, instale o pacote **esp32**, da Espressif.
3. No Gerenciador de Bibliotecas, instale **ServoEasing**, **ESP32Servo** e **MFRC522**.
4. Mantenha as bibliotecas do projeto (`RobDucRFID`, `DisplayLcd`, `FitaLed` e `BuzzerPassivo`) na mesma pasta do `RobotEduc.ino`.

### 2. Instalar o envio para o LittleFS

O **LittleFS** é um sistema de arquivos que usa parte da memória flash do ESP32. As páginas HTML e os arquivos do site ficam nele, separados do código. Assim o ESP32 entrega o site sozinho, sem precisar de internet.

1. Baixe o arquivo `.vsix` em [arduino-littlefs-upload](https://github.com/earlephilhower/arduino-littlefs-upload/releases).
2. Copie o arquivo para `C:\Users\SEU_USUARIO\.arduinoIDE\plugins\` (crie a pasta `plugins` se não existir).
3. Feche e abra a Arduino IDE.

### 3. Gravar o código e o site

1. Abra o `RobotEduc.ino`.
2. Selecione a placa **ESP32 Dev Module** e a porta COM.
3. Clique em **Upload** para gravar o código.
4. Confira se a pasta `data/`, com as páginas e a subpasta `assets/`, está junto do `.ino`.
5. Feche o Monitor Serial.
6. Pressione `Ctrl + Shift + P` e escolha **Upload LittleFS to Pico/ESP8266/ESP32**.

O código e o site são gravados separadamente. Ao mudar uma página, repita o passo 6. Ao mudar o `.ino`, repita o passo 3.

### 4. Acessar o supervisório

1. Ligue a célula.
2. No celular ou computador, conecte-se ao Wi-Fi **RobotEduc**, com a senha `Esdeath_`.
3. Abra `http://192.168.4.1` no navegador.

### 5. Operar

- **Guardar:** coloque a peça na coleta, escolha a quantidade e inicie o processo.
- **Retirar:** na tela do armário, selecione as posições e clique em **Trazer**.
- **Ajustar:** use os controles deslizantes e salve a posição.

As posições ajustadas pela página ficam na RAM e se perdem ao reiniciar. Para torná-las fixas, copie os valores para o código e grave novamente.

### Problemas comuns

| Problema | O que verificar |
|---|---|
| `Erro no LittleFS!` no Monitor Serial | Se o envio da pasta `data/` foi feito |
| Falha no envio por causa da porta | Se o Monitor Serial está fechado |
| Tag aparece como “Sem cadastro” | Copie o ID para a tabela `PRODUTOS` no código |
| Só um LCD funciona | Se os dois módulos I2C têm endereços diferentes |

## Estrutura do repositório 

```
RobotEduc/
├── RobotEduc.ino
├── bibliotecas do projeto (.h e .cpp)
├── data/          páginas do site e assets
├── docs/
│   ├── fotos/
│   └── artigo e banner
└── README.md
```

## Limitações e próximos passos

- Os servos apresentam leve trepidação nos movimentos verticais do ombro.
- O grau de liberdade adicional está em fase de teste.
- Trabalho futuro: controle por joystick, como um *teach pendant*.

## Autores

| Nome | Função |
|---|---|
| Alex Valença Tomaz | Programação |
| Danilo Andrade Santos | Documentação técnica |
| Felipe Souza Nogueira | Montagem e projeto |
| Guilherme Cardoso Simões | Mecânica e montagem |
| Gustavo Benicio da Silva Sousa | Projeto e modelagem |

**Orientador:** Prof. Vinícius Baratieri Suterio

## Agradecimentos

Ao orientador, ao SENAI “Almirante Tamandaré”, aos professores e aos colegas pelo apoio.
