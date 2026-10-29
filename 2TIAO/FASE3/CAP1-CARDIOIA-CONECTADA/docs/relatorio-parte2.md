# Relatório da Parte 2 · Transmissão MQTT e dashboard no Node-RED

**CardioIA Conectada · Fase 3, Capítulo 1** · Grupo 20 · Bruno de Souza Leite (RM567213)
FIAP · Graduação ON em Inteligência Artificial · 29/10/2026

## 1. Arquitetura

A pulseira (ESP32 no Wokwi) publica as leituras por MQTT num broker na nuvem. O Node-RED assina esses tópicos, avalia os limites clínicos e monta o dashboard. O broker e o Node-RED desacoplam os dois lados: a pulseira não sabe quem consome os dados, e o dashboard não precisa saber onde a pulseira está.

```
ESP32 no Wokwi           edge: mede, decide o alerta local e guarda no buffer
      │  Wi-Fi Wokwi-GUEST · MQTT na porta 1883
      ▼
broker.hivemq.com        cloud: recebe e distribui as mensagens
      │  assinatura de fiap/cardioia/g20/+/telemetria e /status
      ▼
Node-RED                 fog: aplica os limites e separa leitura ao vivo de atrasada
      │
      ▼
Dashboard em /ui         gráficos, gauges, indicador de alerta e status
```

- **Edge (pulseira):** mede, decide o alerta local (LED vermelho) e guarda as leituras quando está sem conexão.
- **Cloud (broker):** o broker MQTT público da HiveMQ, na porta TCP 1883, recebe e distribui as mensagens.
- **Fog (Node-RED):** roda perto do usuário, aplica os mesmos limites clínicos, separa leituras ao vivo das leituras atrasadas e entrega tudo pronto para o dashboard.

Versões usadas: Wokwi (ESP32 DevKit C v4), bibliotecas PubSubClient e DHT sensor library for ESPx, Node-RED 4.1.17, node-red-dashboard 3.6.6 e Node.js 24.

## 2. Tópicos e mensagens

| Tópico | Quem publica | QoS | Retido | Conteúdo |
|---|---|---|---|---|
| `fiap/cardioia/g20/pulseira-01/telemetria` | ESP32 | 0 | não | Uma leitura por mensagem, ao vivo ou vinda do buffer |
| `fiap/cardioia/g20/pulseira-01/status` | ESP32 e broker (Last Will) | 0 | sim | Conexão e ocupação do buffer |

O prefixo `fiap/cardioia/g20` evita colisão com outros usuários do broker público, e o nível `pulseira-01` permite várias pulseiras: o Node-RED assina `fiap/cardioia/g20/+/telemetria`, com o curinga `+` no lugar do dispositivo.

Exemplo real de telemetria, capturado no monitor serial durante a sincronização: uma leitura de alerta guardada offline e enviada depois.

```json
{"dispositivo":"pulseira-01","seq":26,"ts":1793280477,"uptime_s":130,
 "temperatura":38.8,"umidade":55.0,"bpm":150,"fonte_bpm":"botao",
 "alerta":true,"febre":true,"taquicardia":true,"bradicardia":false,
 "erro_dht":false,"atrasado":true}
```

| Campo | Significado |
|---|---|
| `seq` | Número sequencial da leitura; permite detectar perdas e duplicatas |
| `ts` | Horário real da medição (UTC, em segundos), reconstruído para leituras guardadas |
| `uptime_s` | Segundos desde o boot no momento da medição |
| `temperatura`, `umidade` | DHT22, com uma casa decimal |
| `bpm`, `fonte_bpm` | Frequência cardíaca e sua origem: `botao` (medida) ou `auto` (pulso de repouso simulado) |
| `alerta`, `febre`, `taquicardia`, `bradicardia` | Avaliação feita no próprio ESP32 |
| `erro_dht` | Falha de leitura do sensor; a temperatura não vale para alertas |
| `atrasado` | `true` quando a leitura esperou mais de 10 s no buffer |

O status é publicado retido: quem abre o dashboard recebe na hora o último estado conhecido. A mensagem traz `online`, o tamanho das filas normal e de alerta, a capacidade total (2.880), o número de leituras descartadas e o sinal do Wi-Fi (`rssi`).

## 3. Configuração do cliente MQTT no ESP32

- **Identificador do cliente:** `cardioia-g20-` seguido de um número aleatório gerado a cada boot. Dois simuladores abertos ao mesmo tempo não derrubam um ao outro por usar o mesmo identificador.
- **Last Will:** ao conectar, a pulseira registra no broker a mensagem `{"online":false}` no tópico de status. Se a conexão cair sem aviso, o broker publica essa mensagem por ela. No desligamento normal pela chave, a pulseira publica a mesma mensagem antes de desconectar.
- **Tamanho do buffer do PubSubClient:** 512 bytes. A telemetria tem cerca de 230 bytes de dados; com o tópico e o cabeçalho, o pacote passa de 270 bytes e não cabe no padrão de 256.
- **Reconexão:** uma tentativa a cada 3 segundos, sem bloquear a medição.
- **Entrega:** o PubSubClient só publica com QoS 0. A garantia vem do buffer da pulseira, porque a leitura só é apagada depois que a publicação retorna sucesso. QoS 0 não tem confirmação do broker, então uma queda no exato momento do envio ainda pode perder uma mensagem; o campo `seq` deixa essa perda visível no servidor. Na seção 7 está a melhoria para produção.

## 4. Fluxo no Node-RED

O fluxo exportado está em `node-red/flows.json`, pronto para importar.

| Nó | Tipo | O que faz |
|---|---|---|
| telemetria da pulseira | mqtt in | Assina `fiap/cardioia/g20/+/telemetria` e converte o JSON |
| telemetria recebida | debug | Mostra cada mensagem e exibe o último BPM embaixo do nó |
| Avaliar limites e separar sinais | function, 6 saídas | Aplica os limites e distribui os valores para os widgets |
| Frequência cardíaca (BPM) e Temperatura (°C) | ui_chart | Gráficos de linha dos últimos 15 minutos |
| Temperatura e Frequência cardíaca | ui_gauge | Valor atual com faixas verde, amarela e vermelha |
| Indicador de alerta | ui_template | LED virtual verde ou vermelho com o motivo do alerta |
| Buffer sincronizado | ui_template | Quantas leituras chegaram de um período offline e quantas eram alerta |
| status da pulseira | mqtt in | Assina `fiap/cardioia/g20/+/status` |
| Status da pulseira | ui_template | Selo ONLINE ou OFFLINE e ocupação do buffer |

A função usa os mesmos limites do firmware: febre acima de 38,0 °C, taquicardia acima de 120 bpm e bradicardia abaixo de 50 bpm. Ela descarta mensagens sem o formato esperado e trata de forma diferente as leituras com `atrasado: true`:

- **Leitura ao vivo:** atualiza os gráficos, os gauges e o indicador de alerta.
- **Leitura atrasada:** entra nos gráficos no horário em que foi medida, porque a função passa `msg.timestamp` com o valor de `ts` e o gráfico insere o ponto no lugar certo. Ela não acende o alerta ao vivo, já que descreve o passado. Em vez disso, é contada no quadro "Buffer offline sincronizado", que mostra quantas leituras atrasadas tinham alerta e qual foi o último.

## 5. Dashboard

O dashboard abre em `http://127.0.0.1:1880/ui` e tem dois grupos: **Paciente agora** e **Sinais vitais**.

| Widget | Tipo | Faixa | Destaque |
|---|---|---|---|
| Indicador de alerta | LED virtual + texto | — | Vermelho com o motivo (febre, taquicardia, bradicardia); verde dentro dos limites |
| Temperatura | Gauge | 30 a 42 °C | Amarelo a partir de 37,5 °C, vermelho acima de 38 °C |
| Frequência cardíaca | Gauge | 40 a 200 bpm | Amarelo a partir de 100 bpm, vermelho acima de 120 bpm |
| Status da pulseira | Selo + texto | — | ONLINE ou OFFLINE, filas e descartes |
| Buffer offline sincronizado | Texto | — | Total de leituras atrasadas e alertas entre elas |
| Frequência cardíaca (BPM) | Gráfico de linha | 40 a 200 bpm, 15 min | Mostra o episódio de taquicardia |
| Temperatura (°C) | Gráfico de linha | 34 a 42 °C, 15 min | Mostra o período de febre |

![Dashboard com alerta ao vivo e o buffer offline já sincronizado](../assets/prints/10-dashboard-alerta-e-buffer.png)

O print acima foi tirado logo depois da reconexão descrita no relatório da Parte 1. O alerta ao vivo mostra febre de 38,8 °C. O quadro do buffer registra 16 leituras atrasadas, 12 delas com alerta. No gráfico de BPM, o episódio de cerca de 150 bpm medido offline aparece no horário em que aconteceu, por volta das 10h28. Depois que a temperatura voltou a 36,7 °C, o indicador ficou verde de novo (print `11-dashboard-recuperacao.png`).

![Fluxo no editor do Node-RED, com os dois nós MQTT conectados ao broker](../assets/prints/12-node-red-fluxo.png)

## 6. Como reproduzir

1. Abra o projeto no Wokwi (link no README) e inicie a simulação. O ESP32 conecta na rede `Wokwi-GUEST` e no broker sozinho.
2. Instale o Node-RED e o dashboard: `npm install -g node-red` e, na pasta de usuário do Node-RED, `npm install node-red-dashboard`.
3. Copie `node-red/settings.js` para a pasta de usuário. Ele faz o Node-RED ouvir só em `127.0.0.1`, porque o editor não tem senha.
4. Rode `node-red`, importe `node-red/flows.json` pelo menu (Importar) e clique em Implementar.
5. Abra `http://127.0.0.1:1880/ui`. Para testar, mova a chave para offline, aumente a temperatura do DHT22 acima de 38 °C, toque o botão rapidamente e depois volte a chave para online.

## 7. Segurança, privacidade e eficiência

- **Broker público é só para simulação.** No `broker.hivemq.com`, qualquer pessoa que conheça o tópico pode ler ou publicar mensagens. Por isso os dados aqui são simulados e o tópico não identifica paciente. Em produção, o caminho é um broker privado (HiveMQ Cloud ou próprio) com TLS na porta 8883, credencial ou certificado por pulseira e regras de acesso que deixem cada dispositivo publicar só no próprio tópico.
- **Dado de saúde é dado pessoal sensível (LGPD, art. 11).** Isso exige finalidade definida, criptografia em trânsito e em repouso, controle de acesso ao dashboard e prazo de retenção. O identificador `pulseira-01` deve ser pseudônimo, nunca o nome ou o CPF do paciente.
- **Node-RED protegido.** O editor e o dashboard rodam só em `127.0.0.1`. Para acesso remoto, é preciso ativar `adminAuth` e `httpNodeAuth` e colocar o serviço atrás de HTTPS.
- **Entrega garantida.** Com um cliente que suporte QoS 1 (por exemplo, o esp-mqtt do ESP-IDF), o broker confirma cada mensagem; somado ao `seq`, o servidor descarta duplicatas e detecta lacunas.
- **Eficiência.** Cada telemetria tem cerca de 230 bytes de dados; a 1 leitura a cada 5 segundos, são cerca de 4 MB por paciente por dia, sem contar o cabeçalho MQTT. Na reconexão, o envio em lotes curtos evita travar o dispositivo. Numa pulseira real, o próximo passo seria agrupar várias leituras por mensagem, usar o celular do paciente como gateway via Bluetooth Low Energy e colocar o ESP32 em modo de baixo consumo entre as leituras.

## 8. Resultado

O fluxo completo funcionou com a simulação real: captura no ESP32, processamento e guarda local, transmissão por MQTT, visualização no Node-RED e alerta automático. A integração com o Grafana Cloud, opcional no enunciado, não foi feita.
