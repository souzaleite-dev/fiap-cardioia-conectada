# FIAP - Faculdade de Informática e Administração Paulista

<p align="center">
<a href="https://www.fiap.com.br/">
  <img src="../../../assets/logo-fiap.png"
       alt="FIAP - Faculdade de Informática e Administração Paulista"
       width="40%">
</a>
</p>

<br>

# CardioIA Conectada · Monitoramento contínuo com IoT

**Fase 3 · Capítulo 1** · Graduação ON em Inteligência Artificial · 2TIAO · entrega até 04/11/2026

## Nome do grupo

Grupo 20

## 👨‍🎓 Integrantes:
- Bruno de Souza Leite (RM567213)

## 👩‍🏫 Professores:
### Tutor(a)
- <a href="https://www.linkedin.com/in/caique-nonato/">Caique Nonato</a>
### Coordenador(a)
- <a href="https://www.linkedin.com/in/andregodoichiovato/">Andre Godoi</a>

## 🔗 Links da entrega

- **Projeto no Wokwi:** https://wokwi.com/projects/479222715901190145
- **Relatório da Parte 1** (Edge Computing, resiliência offline): [PDF](docs/relatorio-parte1.pdf) · [Markdown](docs/relatorio-parte1.md)
- **Relatório da Parte 2** (MQTT e dashboard no Node-RED): [PDF](docs/relatorio-parte2.pdf) · [Markdown](docs/relatorio-parte2.md)
- **Código do ESP32, comentado:** [`src/esp32/sketch.ino`](src/esp32/sketch.ino), com [`diagram.json`](src/esp32/diagram.json) e [`libraries.txt`](src/esp32/libraries.txt)
- **Fluxo do Node-RED exportado:** [`node-red/flows.json`](node-red/flows.json)
- **Prints da execução:** [`assets/prints`](assets/prints)

## 📜 Descrição

Uma pulseira de monitoramento cardíaco simulada no Wokwi com ESP32. A cada 5 segundos, ela lê temperatura e umidade (DHT22) e mede a frequência cardíaca por um botão: cada toque é um batimento. A própria pulseira avalia os limites clínicos e acende um LED vermelho em caso de alerta, mesmo sem conexão. Toda leitura passa por um buffer local. Sem rede, a pulseira continua medindo e guardando; quando a rede volta, ela envia tudo o que ficou guardado, com os alertas primeiro. Os dados seguem por MQTT para o broker público da HiveMQ, e um fluxo no Node-RED monta o dashboard com gráficos, gauges e um indicador de alerta.

| Limite clínico | Valor | Onde é avaliado |
|---|---|---|
| Febre | acima de 38,0 °C | no ESP32 (LED) e no Node-RED (dashboard) |
| Taquicardia | acima de 120 bpm | no ESP32 e no Node-RED |
| Bradicardia | abaixo de 50 bpm | no ESP32 e no Node-RED |

## 🏗️ Arquitetura

```mermaid
flowchart LR
  subgraph EDGE["Edge · ESP32 no Wokwi"]
    S1["DHT22<br/>temperatura e umidade"] --> FW
    S2["Botão<br/>batimentos"] --> FW
    SW["Chave<br/>conectividade simulada"] --> FW
    FW["Firmware<br/>limites e LED de alerta"] --> BUF[("Buffer local<br/>2.560 normais + 320 alertas")]
  end
  BUF -- "MQTT<br/>fiap/cardioia/g20/pulseira-01/#" --> BR["broker.hivemq.com:1883<br/>cloud"]
  BR --> NR["Node-RED<br/>fog: limites e formatação"]
  NR --> UI["Dashboard /ui<br/>gráficos, gauges e alerta"]
```

## Parte 1 · Armazenamento local e resiliência offline

- **Sensores:** DHT22 no GPIO 15 e botão de batimento no GPIO 4, com interrupção. O BPM vem do intervalo entre os toques dos últimos 15 s. Sem toques por 6 s, a pulseira gera um pulso de repouso simulado (64 a 84 bpm), marcado como `fonte_bpm = "auto"`.
- **Conectividade simulada:** a chave no GPIO 13 alimenta a variável booleana `conectividadeSimulada`. Offline, o firmware desliga o MQTT e o Wi-Fi de verdade.
- **Buffer:** duas filas circulares na RAM, com 2.560 leituras normais (3 h 33 min) e 320 de alerta (26 min de alerta contínuo), cerca de 46 KB. Quando a fila normal enche, sai a leitura normal mais antiga, e o descarte é contado. Os alertas nunca perdem espaço para leituras normais.
- **Sincronização:** ao voltar, a pulseira envia os alertas primeiro, da leitura mais antiga para a mais nova, em lotes de 10 a cada 100 ms. Cada leitura é impressa no serial (`[NUVEM]`), publicada no MQTT e só então apagada. As que esperaram mais de 10 s vão com `"atrasado": true` e o horário original da medição.

Na execução de 29/10/2026, a pulseira guardou 18 leituras offline (4 normais e 14 de alerta, com febre e taquicardia) e, ao reconectar, sincronizou todas, sem descartes.

| Offline: febre e taquicardia guardadas | Reconexão: alertas enviados primeiro |
|---|---|
| ![offline](assets/prints/03-wokwi-offline-febre-taquicardia.jpg) | ![reconexão](assets/prints/05-serial-reconexao-alertas-primeiro.jpg) |

## Parte 2 · MQTT e dashboard

- **Tópicos:** `fiap/cardioia/g20/pulseira-01/telemetria` (uma leitura por mensagem, em JSON) e `fiap/cardioia/g20/pulseira-01/status` (retido, com Last Will `{"online":false}`).
- **Node-RED:** assina `fiap/cardioia/g20/+/telemetria`, aplica os limites, separa as leituras ao vivo das atrasadas e alimenta o dashboard. As leituras atrasadas entram nos gráficos no horário em que foram medidas, sem acender o alerta ao vivo.
- **Dashboard:** gráfico de BPM e de temperatura (15 min), gauges de temperatura e de BPM, LED virtual de alerta com o motivo, status da conexão e resumo do buffer sincronizado.
- **Segurança:** o broker público não tem autenticação nem TLS; qualquer pessoa que conheça o tópico pode ler ou publicar nele. Ele serve só porque os dados são simulados e o projeto precisa rodar sem credenciais. A seção 7 do [relatório da Parte 2](docs/relatorio-parte2.md) descreve a configuração para produção: broker privado, TLS na porta 8883, credencial por pulseira e regras de acesso por tópico.

![Dashboard com alerta de febre e o buffer offline sincronizado](assets/prints/10-dashboard-alerta-e-buffer.png)

![Fluxo no editor do Node-RED](assets/prints/12-node-red-fluxo.png)

## 🔧 Como executar o código

**Simulação (ESP32):** abra o projeto no Wokwi pelo link acima e clique em ▶. Para montar do zero, crie um projeto ESP32 em [wokwi.com](https://wokwi.com) e cole os três arquivos de `src/esp32`. Na simulação:

- a chave à esquerda do ESP32 liga e desliga a conectividade;
- clicar no DHT22 abre os controles de temperatura e umidade;
- o botão vermelho, ou a tecla `b`, marca batimentos.

**Dashboard (Node-RED):**

```bash
npm install -g node-red
mkdir -p ~/.node-red && cd ~/.node-red
npm install node-red-dashboard
cp <este-repositório>/2TIAO/FASE3/CAP1-CARDIOIA-CONECTADA/node-red/settings.js ~/.node-red/
node-red
```

No editor (`http://127.0.0.1:1880`), importe `node-red/flows.json` pelo menu e clique em **Implementar**. O dashboard abre em `http://127.0.0.1:1880/ui`. O `settings.js` faz o Node-RED ouvir só em `127.0.0.1`, porque o editor não tem senha. Testado com Node-RED 4.1.17, node-red-dashboard 3.6.6 e Node.js 24.

## 📁 Estrutura de pastas

```
CAP1-CARDIOIA-CONECTADA/
├── README.md
├── assets/prints/      prints da simulação, do serial, do dashboard e do fluxo
├── docs/               relatórios das Partes 1 e 2 (Markdown e PDF)
├── node-red/           flows.json (export do fluxo) e settings.js
└── src/esp32/          sketch.ino comentado, diagram.json e libraries.txt do Wokwi
```

## 🗃 Histórico de lançamentos

* 1.0.0 - 29/10/2026
    * Partes 1 e 2: firmware com buffer offline, MQTT no HiveMQ, dashboard no Node-RED, relatórios e prints da execução.

## 📋 Licença

<img style="height:22px!important;margin-left:3px;vertical-align:text-bottom;" src="https://mirrors.creativecommons.org/presskit/icons/cc.svg?ref=chooser-v1"><img style="height:22px!important;margin-left:3px;vertical-align:text-bottom;" src="https://mirrors.creativecommons.org/presskit/icons/by.svg?ref=chooser-v1"><p xmlns:cc="http://creativecommons.org/ns#" xmlns:dct="http://purl.org/dc/terms/"><a property="dct:title" rel="cc:attributionURL" href="https://github.com/SabrinaOtoni/TEMPLATE-FIAP-GRAD-ON-IA">MODELO GIT FIAP</a> por <a rel="cc:attributionURL dct:creator" property="cc:attributionName" href="https://fiap.com.br">FIAP</a> está licenciado sob <a href="http://creativecommons.org/licenses/by/4.0/?ref=chooser-v1" target="_blank" rel="license noopener noreferrer" style="display:inline-block;">Attribution 4.0 International</a>.</p>
