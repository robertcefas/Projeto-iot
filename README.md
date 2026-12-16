# Lumen Home — Casa Inteligente

Projeto fictício de automação residencial em duas partes que "falam a mesma língua":

| Parte | Pasta | O que é |
|---|---|---|
| **Lado do Cliente** | [`cliente/`](cliente/index.html) | Painel web (HTML + JS puro, sem instalar nada) que mostra os sensores e envia comandos |
| **Lado IoT** | [`iot/`](iot/) | Circuito ESP32 no **Cirkit Designer** (e também no Wokwi) com sensores e atuadores; firmware que lê comandos e publica telemetria no Serial Monitor |

```
 ┌──────────────────────┐   comando JSON (casa/<dispositivo>/cmd)   ┌──────────────────────┐
 │  Painel Lumen Home   │ ────────────────────────────────────────▶ │   Hub ESP32 (Cirkit) │
 │  (cliente/index.html)│ ◀──────────────────────────────────────── │   sensores/atuadores │
 └──────────────────────┘   telemetria JSON (casa/hub/telemetria)   └──────────────────────┘
          hoje: simulação no navegador · USB (Web Serial)  ·  amanhã: MQTT / Wi-Fi
```

## Sistemas controlados

| Sistema | No painel | No circuito |
|---|---|---|
| Ar-condicionado | Liga/desliga, temperatura alvo (16–30 °C), modo (auto/resfriar/aquecer/ventilar), ventilação, gráfico da temperatura | DHT22 (temperatura e umidade) + LED azul = compressor (brilho = potência) |
| Luzes | Liga/desliga e intensidade de cada cômodo, planta da casa clicável | 5 LEDs com PWM (sala, cozinha, quarto, banheiro, garagem) |
| Garagem | Sensor de chegada, acendimento automático por 30 s, histórico da última chegada | Sensor PIR + LED branco |
| Chuveiro / banheira | Abre/fecha a água, temperatura desejada, nível da banheira (fecha sozinha ao encher) | Relé = válvula de água, LED laranja = aquecedor |
| Forno | Liga/desliga, temperatura alvo (50–280 °C), timer, aviso de pré-aquecido | LED vermelho = resistência, buzzer = avisos |
| Cortinas | Abertura 0–100 % (sala e quarto), programação de horário para abrir/fechar | 2 servomotores |
| Geral | Cenas (Cheguei, Cinema, Dormir, Sair), consumo em W e kWh, luminosidade externa | LDR (luz externa) |

## Como fazer o projeto funcionar (passo a passo)

O projeto funciona em quatro níveis. Cada um aproveita o anterior, e nenhum exige reescrever o painel ou a lógica do firmware: muda só o "fio" entre os dois.

| Nível | O que você tem | Precisa de | Tempo |
|---|---|---|---|
| **1. Demonstração** | Painel + circuito simulado no Cirkit | Só um navegador | 5 min |
| **2. Protótipo na bancada** | ESP32 real controlado pelo painel via cabo USB | ESP32 + componentes + Arduino IDE | 1 a 2 h |
| **3. Pela internet** | Painel controla o ESP32 de qualquer lugar via Wi-Fi | Rede Wi-Fi + broker MQTT (gratuito) | +30 min |
| **4. Casa real** | Aparelhos de verdade no lugar dos LEDs | Relés/módulos de potência + eletricista | Projeto de instalação |

---

### Nível 1 — Demonstração (sem nenhum hardware)

1. **Abra o painel:** dê dois cliques em `cliente/index.html` (Chrome ou Edge). Ele já começa em **modo simulação**, com sensores fictícios e todos os botões funcionando.
2. **Abra o circuito:** entre no projeto do Cirkit (link na seção [Circuito IoT no Cirkit Designer](#2-circuito-iot-no-cirkit-designer-principal)), vá na aba **Simular** e clique em ▶. Abra o **Console de simulação → Serial**.
3. **Faça os dois "conversarem":** clique em um botão no painel (por exemplo, ligar o forno). No quadro *Comunicação com o hub IoT*, clique em **copiar** no comando, cole no campo **"Mensagem para enviar"** do Cirkit e tecle Enter. O ESP32 responde `<< CMD #... - Forno LIGADO - alvo 180 C`, e a telemetria seguinte mostra o forno esquentando.

**Roteiro sugerido para apresentar (3 minutos):**
1. Mostre a planta da casa e clique em um cômodo: a luz acende.
2. Ative a cena **"Cheguei em casa"** e mostre os vários comandos JSON saindo de uma vez.
3. Ligue o forno com timer e mostre o medidor subindo até aparecer o aviso "Forno pré-aquecido".
4. Encha a banheira e mostre que ela fecha a água sozinha ao chegar em 100%.
5. No Cirkit, cole um desses comandos no Serial e depois use **Sensor PIR → Simulate motion**: aparece "Presenca detectada na garagem - luz da garagem acionada".
6. Feche explicando que, para virar real, só muda o canal de comunicação (níveis 2 e 3).

---

### Nível 2 — Protótipo real na bancada (ESP32 + cabo USB)

**Materiais**

| Qtd | Componente | Função |
|---|---|---|
| 1 | ESP32 DevKit (ESP32-WROOM-32) + cabo USB **de dados** | Hub da casa |
| 1 | Sensor DHT22 (AM2302) | Temperatura e umidade |
| 1 | Módulo LDR com saída analógica (AO) | Luz externa |
| 1 | Sensor de presença PIR HC-SR501 | Chegada na garagem |
| 8 | LEDs (5 amarelos/brancos, 1 azul, 1 vermelho, 1 laranja) + 8 resistores de 220 Ω | Luzes, ar, forno, aquecedor |
| 1 | Módulo relé 5 V (1 canal) | Válvula de água |
| 2 | Servos SG90 | Cortinas |
| 1 | Buzzer ativo ou passivo | Avisos |
| 1 | Protoboard grande + jumpers | Montagem |
| 1 | Fonte 5 V / 2 A externa (recomendada) | Alimentar servos e relé |

**Passo a passo**

1. **Instale a Arduino IDE 2** (<https://www.arduino.cc/en/software>).
2. **Adicione o suporte ao ESP32:** *Arquivo → Preferências → URLs adicionais* e cole
   `https://espressif.github.io/arduino-esp32/package_esp32_index.json`.
   Depois, em *Ferramentas → Placa → Gerenciador de placas*, instale **"esp32 by Espressif Systems"**.
3. **Instale as bibliotecas** (*Ferramentas → Gerenciar bibliotecas*):
   **DHT sensor library for ESPx** (de beegee-tokyo), **ESP32Servo** e **ArduinoJson** (versão 7).
4. **Monte o circuito** seguindo a [Pinagem do ESP32](#pinagem-do-esp32) (é a mesma do Cirkit).
   - Todos os **GND ligados juntos**, inclusive o GND da fonte externa.
   - **Servos e relé no 5 V da fonte externa**, não no pino 5V do ESP32: os servos puxam corrente e podem reiniciar a placa.
   - **DHT22 e LDR no 3V3.** O pino 34 do ESP32 não aceita 5 V.
5. **Grave o firmware:** abra `iot/sketch.ino` e escolha *Placa → ESP32 Dev Module* e a porta COM correta. Clique em **Carregar** (→).
   Se aparecer "Connecting...." e travar, segure o botão **BOOT** da placa até começar a gravar.
6. **Teste sozinho:** abra o *Monitor Serial* em **115200** baud. A telemetria aparece a cada 3 s. Digite `status` ou cole um comando JSON.
7. **Feche o Monitor Serial** da IDE. A porta USB só pode ser usada por um programa por vez.
8. **Conecte o painel:** abra `cliente/index.html` no **Chrome ou Edge**, clique em **🔌 Conectar ESP32 (USB)** e escolha a porta do ESP32.
   O indicador fica verde, os botões passam a comandar a placa de verdade e os números da tela passam a vir dos sensores reais.

**Problemas comuns**

| Sintoma | Solução |
|---|---|
| A porta COM não aparece | Use um cabo USB de **dados** e instale o driver CP210x ou CH340, conforme o chip da placa |
| Botão "Conectar ESP32" não faz nada | Use Chrome/Edge no computador. Se ainda falhar, sirva a pasta por um servidor local: `npx serve cliente` e abra `http://localhost:3000` |
| "Failed to open serial port" | O Monitor Serial da IDE (ou outro programa) está usando a porta: feche-o |
| ESP32 reinicia quando a cortina mexe | Servos sem fonte externa: alimente-os por uma fonte 5 V com GND comum |
| Temperatura fica em 0 C | Confira o fio de dados do DHT22 no pino 15 e o resistor de pull-up de 10 kΩ, se o sensor não for em módulo |

---

### Nível 3 — Controle pela internet (Wi-Fi + MQTT)

O MQTT funciona como um "correio": o painel publica comandos em `casa/<dispositivo>/cmd`, o ESP32 publica a telemetria em `casa/hub/telemetria`, e um servidor chamado **broker** entrega as mensagens. Os tópicos e o formato JSON já são os mesmos do projeto.

**3.1 Escolha um broker**
- **Para testes:** `broker.hivemq.com`, público e gratuito, sem cadastro. Qualquer pessoa pode ler e enviar nele, então troque `casa/` por um prefixo só seu, como `shock2026/casa/`, no firmware e no painel.
- **Para uso real:** crie um broker privado com usuário e senha, por exemplo HiveMQ Cloud (plano gratuito) ou Mosquitto num Raspberry Pi.

**3.2 Altere o firmware** (`iot/sketch.ino`). A lógica dos aparelhos não muda; só entra o Wi-Fi:

```cpp
// 1) No topo, junto dos outros #include
#include <WiFi.h>
#include <PubSubClient.h>   // instalar "PubSubClient" (Nick O'Leary) no gerenciador de bibliotecas

const char* WIFI_SSID  = "NOME_DA_SUA_REDE";
const char* WIFI_SENHA = "SENHA_DA_REDE";
const char* MQTT_HOST  = "broker.hivemq.com";
const int   MQTT_PORTA = 1883;

WiFiClient wifi;
PubSubClient mqtt(wifi);

// 2) Antes de setup(): o que chega do broker vira um comando, igual ao Serial
void aoReceberMqtt(char* topico, byte* payload, unsigned int tamanho) {
  String linha;
  for (unsigned int i = 0; i < tamanho; i++) linha += (char)payload[i];
  processarComando(linha);
}

void manterConexao() {
  if (WiFi.status() != WL_CONNECTED) {
    WiFi.begin(WIFI_SSID, WIFI_SENHA);
    while (WiFi.status() != WL_CONNECTED) delay(300);
    registrar("Wi-Fi conectado: " + WiFi.localIP().toString());
  }
  while (!mqtt.connected()) {
    if (mqtt.connect("lumen-hub-shock")) {
      mqtt.subscribe("casa/+/cmd");
      registrar("MQTT conectado");
    } else delay(2000);
  }
}

// 3) No final de setup()
mqtt.setServer(MQTT_HOST, MQTT_PORTA);
mqtt.setBufferSize(1024);          // a telemetria tem ~300 bytes; o padrão (256) não cabe
mqtt.setCallback(aoReceberMqtt);

// 4) No começo de loop()
manterConexao();
mqtt.loop();

// 5) Em publicarEvento() e imprimirTelemetria(), logo depois de serializeJson(d, Serial):
char buffer[512];
serializeJson(d, buffer);
mqtt.publish(d["topico"].as<const char*>(), buffer);
```

**3.3 Conecte o painel:** abra o painel com o endereço do broker na própria URL:

```
cliente/index.html?mqtt=wss://broker.hivemq.com:8884/mqtt
```

O painel baixa o `mqtt.js` sozinho, assina `casa/hub/#` e mostra **"Conectado via MQTT (Wi-Fi)"**. Para um broker com senha, use o console do navegador (F12):
`gateway.conectarMQTT('wss://SEU-BROKER:8884/mqtt', {username:'usuario', password:'senha'})`.
O painel usa **WebSocket** (`wss://`, porta 8884), e o ESP32 usa **TCP** (porta 1883). O mesmo broker atende os dois.

**3.4 Testar sem placa:** o Wokwi simula o Wi-Fi. Use `WIFI_SSID = "Wokwi-GUEST"` e senha `""`, e o ESP32 simulado conversa com o painel de verdade pelo broker.

---

### Nível 4 — Da maquete para a casa real

Os LEDs representam aparelhos. Para controlar equipamentos de verdade, cada saída do ESP32 aciona um módulo de potência. **Nunca ligue 127/220 V direto no ESP32 nem na protoboard.** A parte elétrica deve ser feita por um eletricista, seguindo a NBR 5410.

| Na simulação | Na casa real | Sensor real |
|---|---|---|
| LED azul (ar) | LED infravermelho + biblioteca `IRremoteESP8266`, imitando o controle remoto do split (não precisa mexer no aparelho) | DHT22 / SHT31 no ambiente |
| LEDs das luzes | Módulo **dimmer AC** com detecção de passagem por zero (TRIAC), ou lâmpadas/fitas LED 12 V com MOSFET | — |
| LED da garagem + PIR | Relé ou dimmer na lâmpada da garagem | PIR externo ou sensor de micro-ondas (RCWL-0516) |
| Relé (água) | **Válvula solenoide** 12 V para água (NF) acionada pelo relé | Sensor de fluxo YF-S201 |
| LED laranja (aquecedor) | Contator para o aquecedor/chuveiro (alta corrente, circuito dedicado) | Sensor de temperatura à prova d'água DS18B20 |
| Nível da banheira (simulado) | — | Sensor ultrassônico JSN-SR04T ou boia de nível |
| LED vermelho (forno) | Relé de estado sólido (SSR) para a resistência, ou tomada inteligente | Termopar tipo K + módulo **MAX6675** |
| Servos (cortinas) | Motor de cortina com driver (relé duplo ou driver de motor DC) + fim de curso | Fim de curso ou encoder |

No firmware, os valores **fictícios** ficam todos em `simularProcessos()`: temperatura do forno, temperatura da água e nível da banheira. Ao instalar os sensores reais, substitua essas contas pela leitura do sensor (por exemplo, `forno.temp = termopar.readCelsius();`). No painel, a função `simular()` deixa de ser usada automaticamente quando há conexão USB ou MQTT, porque os valores passam a vir da telemetria.

---

## Referência dos simuladores

### 1. Painel do cliente
Abra `cliente/index.html` no navegador (Chrome ou Edge recomendados). Funciona sozinho em **modo simulação**: os sensores recebem dados fictícios, a garagem "detecta" chegadas de vez em quando e todos os botões funcionam. Cada comando aparece no quadro **Comunicação com o hub IoT** como uma mensagem JSON.

### 2. Circuito IoT no Cirkit Designer (principal)
O circuito foi montado no **Cirkit Designer** (<https://app.cirkitdesigner.com>), projeto **"Residência de Shock - Casa Inteligente (Lumen Home)"** (público): <https://app.cirkitdesigner.com/project/3dba834e-887b-4a59-8a15-fcc3e9db3e26>
- ESP32 DevKitC + DHT22, sensor LDR (saída AO), PIR, 8 LEDs com resistores de 220 Ω, módulo relé, 2 servos e buzzer, na pinagem da tabela abaixo.
- No Cirkit, os LEDs da garagem e do aquecedor ficaram **verde** e **amarelo**, porque os modelos branco e laranja não simulam.
- Aba **Código** → `sketch.ino` = conteúdo de [`iot/sketch.ino`](iot/sketch.ino) (compila sem instalar bibliotecas extras).
- Aba **Simular** → ▶. O **Console de simulação** (aba *Serial*) mostra a telemetria a cada 3 s, e o campo "Mensagem para enviar" aceita os comandos JSON do painel.
- Em **Painéis dos componentes**, abra o **Sensor PIR → Controls → Simulate motion** para simular uma chegada na garagem. O DHT22 e o LDR também têm controles de temperatura, umidade e luz.

As mensagens do Serial saem **sem acentos** de propósito: o console do Cirkit não exibe acentuação.

### 2b. Alternativa: Wokwi
1. Entre em <https://wokwi.com> → **New Project** → **ESP32**.
2. Substitua o conteúdo de `sketch.ino` e `diagram.json` pelos arquivos da pasta `iot/`.
3. Crie o arquivo `libraries.txt` (aba **+** → *New file*) com o conteúdo de `iot/libraries.txt`.
4. Clique em **▶ Start**. O Serial Monitor mostra a telemetria a cada 3 s:

```
========== TELEMETRIA #1 - 06:29:48 ==========
Temperatura: 26.5 C | Umidade: 61 % | Luz externa: 498 lux
Ar-condicionado: LIGADO | modo auto | alvo 23 C | ventilacao auto
Luzes: Sala=70% Cozinha=85% Quarto=off Banheiro=off Garagem=off
...
{"tipo":"telemetria","temp":26.5,"umid":61,"lux":498,...}
```

Interações no simulador:
- **Clique no sensor PIR** → "Presenca detectada na garagem - luz da garagem acionada".
- **Clique no DHT22 / LDR** e mexa nos controles para mudar temperatura, umidade e luminosidade.
- O relógio interno começa às 06:29:45, então em ~15 s a **programação abre as cortinas** (servos giram).

### 3. Testando a conversa entre os dois
No painel, cada comando enviado tem o botão **copiar**. Cole a linha no campo de entrada do Serial Monitor (Cirkit ou Wokwi) e tecle Enter: o ESP32 executa e confirma, por exemplo:

```
{"id":12,"origem":"painel","dispositivo":"luzes","acao":"intensidade","valor":30,"comodo":"sala"}
[06:31:02] << CMD #12 - Luz Sala em 30%
```

Digite `status` para um relatório imediato.

## Protocolo de mensagens

Todas as mensagens são JSON em uma linha. Os tópicos já seguem o padrão MQTT.

**Comando (painel → hub)** · tópico `casa/<dispositivo>/cmd`

| dispositivo | acao | valor | comodo |
|---|---|---|---|
| `ar` | `energia` | `true` / `false` | — |
| `ar` | `setpoint` | 16–30 | — |
| `ar` | `modo` | `auto` `frio` `quente` `ventilar` | — |
| `ar` | `ventilacao` | `auto` `baixa` `media` `alta` | — |
| `luzes` | `energia` | `true` / `false` | `sala` `cozinha` `quarto` `banheiro` `garagem` |
| `luzes` | `intensidade` | 0–100 | idem |
| `luzes` | `sensor_auto` | `true` / `false` | `garagem` |
| `chuveiro` | `energia` / `temperatura` | bool / 25–45 | — |
| `banheira` | `encher` / `esvaziar` / `temperatura` | bool / `true` / 25–42 | — |
| `forno` | `energia` / `temperatura` / `timer` | bool / 50–280 / minutos (0 = cancelar) | — |
| `cortinas` | `posicao` | 0–100 (% aberta) | `sala` `quarto` |
| `cortinas` | `agenda` | `{"ativo":true,"abrir":"06:30","fechar":"18:30"}` | — |
| `sistema` | `sincronizar_hora` | `"HH:MM"` | — |

**Telemetria (hub → painel)** · tópico `casa/hub/telemetria`, a cada 3 s

```json
{"tipo":"telemetria","temp":24.1,"umid":55,"lux":640,"presenca_garagem":false,
 "forno_temp":182,"chuveiro_temp":38.0,"banheira_nivel":40,"banheira_temp":36.8,
 "cortina_sala":100,"cortina_quarto":30,"potencia_w":2950,"hora":"18:02"}
```

**Eventos (hub → painel)** · tópico `casa/hub/evento`: `{"tipo":"evento","mensagem":"Forno pré-aquecido a 180 °C"}`

## Pinagem do ESP32

| Pino | Componente | Pino | Componente |
|---|---|---|---|
| 15 | DHT22 (dados) | 23 | LED azul — compressor do ar |
| 34 | LDR (saída analógica) | 19 | LED vermelho — resistência do forno |
| 27 | PIR garagem | 21 | LED laranja — aquecedor de água |
| 4 | LED luz da sala | 26 | Relé — válvula de água |
| 16 | LED luz da cozinha | 13 | Servo — cortina da sala |
| 17 | LED luz do quarto | 14 | Servo — cortina do quarto |
| 5 | LED luz do banheiro | 25 | Buzzer |
| 18 | LED luz da garagem | | |
