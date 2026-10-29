# Relatório da Parte 1 · Edge Computing: armazenamento local e resiliência offline

**CardioIA Conectada · Fase 3, Capítulo 1** · Grupo 20 · Bruno de Souza Leite (RM567213)
FIAP · Graduação ON em Inteligência Artificial · 29/10/2026

## 1. O que o protótipo faz

O protótipo simula, no Wokwi, uma pulseira de monitoramento cardíaco com ESP32. A cada 5 segundos ela lê a temperatura e a umidade (DHT22) e calcula a frequência cardíaca a partir de um botão que faz o papel do sensor de pulso: cada toque é um batimento. Toda leitura é avaliada no próprio dispositivo e guardada num buffer local antes de seguir para a nuvem. Se a conexão cair, a pulseira continua medindo e guardando. Quando a conexão volta, ela envia tudo o que ficou guardado e esvazia o buffer. É o papel do Edge Computing numa aplicação de saúde: a decisão de alerta e a guarda dos dados não dependem da rede.

## 2. Circuito no Wokwi

| Componente | Pino do ESP32 | Função |
|---|---|---|
| DHT22 | GPIO 15 | Temperatura e umidade (conta como 1 sensor, como define o enunciado) |
| Botão "Batimento" | GPIO 4 (pull-up interno, interrupção na descida) | Segundo sensor: cada toque é um batimento |
| Chave deslizante | GPIO 13 (pull-up interno) | Conectividade simulada: direita = online, esquerda = offline |
| LED verde + 220 Ω | GPIO 26 | Aceso quando a pulseira está conectada ao broker |
| LED vermelho + 220 Ω | GPIO 27 | Aceso quando a leitura atual está fora dos limites |

A variável booleana de conectividade que o enunciado pede é `conectividadeSimulada`, lida da chave a cada volta do `loop()`. Quando ela fica falsa, o firmware desconecta o MQTT e o Wi-Fi de verdade, para que o reconectar também seja real.

**Frequência cardíaca pelo botão.** Uma interrupção guarda o instante dos últimos 8 toques, com 200 ms de proteção contra repique (o que limita a medição a 300 bpm). O BPM é calculado pelo intervalo entre os toques dos últimos 15 segundos. Se ninguém tocar o botão por 6 segundos, a pulseira gera um pulso de repouso simulado entre 64 e 84 bpm, marcado como `fonte_bpm = "auto"`, para que os gráficos não fiquem vazios. Tocar o botão volta à medição real (`fonte_bpm = "botao"`).

## 3. Fluxo de funcionamento

A cada 5 segundos, o firmware executa sempre a mesma sequência:

1. Lê o DHT22. Se a leitura falhar, marca `erro_dht` e não usa a temperatura para alertas.
2. Calcula o BPM pelo botão ou, sem toques recentes, pelo modo automático.
3. Avalia os limites clínicos do grupo: febre acima de 38,0 °C, taquicardia acima de 120 bpm e bradicardia abaixo de 50 bpm.
4. Acende ou apaga o LED vermelho. Essa decisão é local e vale mesmo sem conexão.
5. Guarda a leitura no buffer (*store-and-forward*). Nenhuma leitura vai direto para a nuvem.
6. Se estiver online e conectado, envia o buffer: cada leitura é impressa com `Serial.println` (linha `[NUVEM]`, o "envio para a nuvem" da Parte 1), publicada no MQTT (Parte 2) e só então apagada do buffer.

## 4. Lógica de resiliência offline

**Buffer em duas filas circulares na RAM.** As leituras normais e as leituras em alerta ficam em filas separadas. Cada leitura ocupa 16 bytes (sequência, segundos desde o boot, temperatura e umidade × 10, BPM e um byte de indicadores).

| Fila | Capacidade | Tempo coberto (1 leitura a cada 5 s) | Memória |
|---|---|---|---|
| Leituras normais | 2.560 | 3 h 33 min | 40 KB |
| Leituras em alerta | 320 | 26 min de alerta contínuo | 5 KB |
| **Total** | **2.880** | | **cerca de 46 KB** |

**Dimensionamento pelo modelo de negócio.** A pulseira é pensada para pacientes cardiológicos em casa, conectados ao Wi-Fi da residência. As ausências típicas de rede são uma consulta, um exame, um passeio ou um deslocamento, de uma a três horas. Por isso o buffer cobre mais de 3,5 horas de leituras normais. Os 46 KB cabem com folga na RAM do ESP32, que tem cerca de 320 KB, ao lado da pilha de Wi-Fi.

**Política de descarte.** Se a fila normal encher, a leitura normal mais antiga é descartada e um contador de descartes sobe; esse contador é enviado no status da pulseira. As leituras de alerta têm fila própria e nunca são descartadas para abrir espaço para leituras normais. Para o médico, perder minutos de repouso é aceitável; perder o registro de uma febre ou de uma taquicardia não é.

**Reconexão.** Quando a chave volta para online, a pulseira reconecta o Wi-Fi e o MQTT e então:

- espera o relógio (NTP) por até 8 segundos, para mandar o horário real das leituras guardadas;
- envia primeiro as leituras de alerta e depois as normais, sempre da mais antiga para a mais nova;
- envia em lotes de 10 leituras a cada 100 ms, sem travar a medição;
- só apaga cada leitura depois que a publicação dá certo; se falhar, ela continua no buffer para a próxima tentativa;
- marca com `"atrasado": true` a leitura que esperou mais de 10 segundos, e manda no campo `ts` o horário em que ela foi medida, reconstruído a partir do tempo desde o boot.

**Falha real de rede.** A mesma lógica cobre quedas que não vêm da chave: se o broker ficar inacessível com a chave em online, o firmware tenta reconectar a cada 3 segundos e as leituras se acumulam no buffer do mesmo jeito.

**Por que não SPIFFS.** O enunciado deixa o SPIFFS como opcional e explica que, no simulador, ele é volátil e se perde ao encerrar a simulação. Por isso o buffer fica na RAM, que se comporta igual no Wokwi e no chip real. Num ESP32 físico, o próximo passo seria gravar as mesmas leituras de 16 bytes em LittleFS ou SPIFFS: uma partição de 1,5 MB guarda cerca de 98 mil leituras, quase 6 dias a cada 5 segundos, e o buffer resistiria também a um reinício da pulseira.

## 5. Evidência: execução de 29/10/2026

A simulação rodou no Wokwi com o dashboard do Node-RED recebendo os dados pelo broker da HiveMQ:

| Momento | O que o monitor serial mostrou |
|---|---|
| Leituras 1 a 14, online | Cada leitura enviada na hora (`[NUVEM]` com `"atrasado": false`) |
| Chave para offline | `[WIFI] conectividade simulada: OFFLINE`; LED verde apagado |
| Temperatura do DHT22 em 38,8 °C | `[ALERTA] febre: 38.8 °C`, LED vermelho aceso sem conexão |
| Toques rápidos no botão | `BPM=151 (botao)` e `[ALERTA] taquicardia: 151 bpm` |
| Chave para online, antes de o MQTT reconectar | `[OFFLINE] guardada no buffer local (normais 4/2560, alertas 14/320, descartadas 0)` |
| MQTT reconectado | `[MQTT] conectado; 18 leituras esperando no buffer` |
| Sincronização | Alertas 19 a 32 primeiro, depois as normais 15 a 18. Dezesseis chegaram com `"atrasado": true`; as 2 mais recentes esperaram 10 s ou menos e contaram como leitura ao vivo |
| Fim | `[SYNC] buffer local esvaziado: 18 leituras sincronizadas` |

![Offline: febre e taquicardia guardadas no buffer](../assets/prints/03-wokwi-offline-febre-taquicardia.jpg)

![Reconexão: as 18 leituras guardadas saem, alertas primeiro](../assets/prints/05-serial-reconexao-alertas-primeiro.jpg)

## 6. Limitações

- O buffer está na RAM: um reinício da pulseira perde o que ainda não foi enviado. Em hardware real, a solução é a gravação em flash descrita acima.
- O horário real depende do NTP. Sem ele, as leituras saem com `ts = 0` e o dashboard usa o horário de chegada.
- O BPM pelo botão é uma simulação; um sensor óptico real (como o MAX30102) exigiria filtragem do sinal.
