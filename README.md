# FIAP - Faculdade de Informática e Administração Paulista

<p align="center">
<a href= "https://www.fiap.com.br/"><img src="assets/logo-fiap.png" alt="FIAP - Faculdade de Informática e Administração Paulista" border="0" width=40% height=40%></a>
</p>

<br>

# 🎓 Graduação ON em Inteligência Artificial
## 📚 CardioIA · Fases 3 e 4

---

## 👩🏻‍💻 Sobre este Repositório

Este repositório reúne as entregas CardioIA da graduação em IA (2TIAO): a simulação de monitoramento da Fase 3 e o protótipo educacional de visão computacional da Fase 4.

➡️ **Fase 4 · Grupo 54:** [Visão Computacional na Clínica](2TIAO/FASE4/CAP1-VISAO-COMPUTACIONAL/README.md) — notebook executado, métricas e relatório.

➡️ **Fase 3 · Grupo 20:** [CardioIA Conectada](2TIAO/FASE3/CAP1-CARDIOIA-CONECTADA/README.md).

Uma pulseira cardíaca simulada no Wokwi com ESP32 lê temperatura, umidade e batimentos, guarda as leituras localmente quando fica sem conexão e sincroniza tudo pelo MQTT (HiveMQ) quando a conexão volta. Um dashboard no Node-RED mostra os sinais vitais em tempo real, com alertas automáticos de febre, taquicardia e bradicardia.

## 👨‍🎓 Integrantes

- Bruno de Souza Leite (RM567213)

---

## 🧠 Estrutura do Repositório

```bash
📂 fiap-cardioia-conectada
│
├── 📂 assets                         logo da FIAP
├── 📂 2TIAO
│   ├── 📂 FASE4/CAP1-VISAO-COMPUTACIONAL   notebook, relatório e resultados
│   └── 📂 FASE3
│       └── 📂 CAP1-CARDIOIA-CONECTADA
│           ├── README.md             descrição, links, arquitetura e como executar
│           ├── 📂 assets/prints      prints da simulação, do dashboard e do fluxo
│           ├── 📂 docs               relatórios das Partes 1 e 2 (Markdown e PDF)
│           ├── 📂 node-red           fluxo exportado (flows.json) e settings.js
│           └── 📂 src/esp32          sketch.ino comentado, diagram.json e libraries.txt
│
└── README.md
```

---

## 📋 Licença

<img style="height:22px!important;margin-left:3px;vertical-align:text-bottom;" src="https://mirrors.creativecommons.org/presskit/icons/cc.svg?ref=chooser-v1"><img style="height:22px!important;margin-left:3px;vertical-align:text-bottom;" src="https://mirrors.creativecommons.org/presskit/icons/by.svg?ref=chooser-v1"><p xmlns:cc="http://creativecommons.org/ns#" xmlns:dct="http://purl.org/dc/terms/"><a property="dct:title" rel="cc:attributionURL" href="https://github.com/SabrinaOtoni/TEMPLATE-FIAP-GRAD-ON-IA">MODELO GIT FIAP</a> por <a rel="cc:attributionURL dct:creator" property="cc:attributionName" href="https://fiap.com.br">FIAP</a> está licenciado sob <a href="http://creativecommons.org/licenses/by/4.0/?ref=chooser-v1" target="_blank" rel="license noopener noreferrer" style="display:inline-block;">Attribution 4.0 International</a>.</p>
