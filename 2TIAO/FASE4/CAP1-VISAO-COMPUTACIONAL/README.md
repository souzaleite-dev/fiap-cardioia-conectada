# CardioIA Conectada • Fase 4: Visão Computacional na Clínica

Bruno de Souza Leite (RM567213) · Grupo 54 · Graduação ON em IA, 2TIAO.

Protótipo **educacional** que compara uma CNN do zero e ResNet18 pré-treinada na classificação de radiografias pediátricas **normal × pneumonia**, usando PneumoniaMNIST. Não realiza diagnóstico e não utiliza dados dos sensores da Fase 3. O uso de radiografias públicas de saúde está previsto no enunciado; a tarefa não é uma classificação cardiológica.

## Entregáveis

- [`CardioIA_Fase4.ipynb`](CardioIA_Fase4.ipynb): notebook completo com preparação, treinamento, avaliação e painel interativo por índice de imagem de teste. Abrir no [Google Colab](https://colab.research.google.com/) e executar em ordem (GPU recomendada).
- [`RELATORIO.pdf`](RELATORIO.pdf) e [`RELATORIO.md`](RELATORIO.md): relatório e justificativas.
- [`figuras/metricas.png`](figuras/metricas.png), [`figuras/matrizes.png`](figuras/matrizes.png) e [`figuras/prototipo.png`](figuras/prototipo.png): capturas de métricas, matrizes e painel da execução.
- [`resultados.json`](resultados.json): métricas e matrizes em formato legível por máquina.

## Reprodução

O notebook baixa o [PneumoniaMNIST do Zenodo](https://zenodo.org/records/10519652/files/pneumoniamnist.npz?download=1), verifica o MD5 `28209eda62fecd6e6a2d98b1501bb15f` e baixa os pesos oficiais de ResNet18 via torchvision quando necessário. Exige Python, PyTorch, torchvision, NumPy, scikit-learn, Pillow e Matplotlib; estão presentes em geral no Colab. Execute todas as células; quatro épocas para CNN e seis para a cabeça ResNet. O teste nunca é usado na seleção da época. No fim, altere `indice` na célula de protótipo para explorar outra imagem.

As partições oficiais têm 4.708/524/624 exemplos; excluímos da validação 8 imagens idênticas ao treino após auditoria de SHA-256, restando 4.708/516/624. Não há imagens exatamente repetidas entre teste e as demais partições; há 18 duplicatas internas no treino e 3 no teste, preservadas para comparabilidade. A fonte reduziu radiografias para 28×28 pixels; o notebook amplia a 64×64, repete canais e normaliza conforme ImageNet. A separação por paciente não pode ser verificada, pois não há IDs disponíveis.

## Resultado observado no teste

| Modelo | Acurácia | Precisão | Recall | F1 |
|---|---:|---:|---:|---:|
| CNN do zero | 85.7% | 84.6% | 94.4% | 89.2% |
| ResNet18 + cabeça | 82.7% | 79.5% | 97.4% | 87.6% |

As probabilidades não foram calibradas. O desempenho em radiografias pediátricas de baixa resolução não permite inferir eficácia em outros pacientes, hospitais ou tarefas. Não houve validação clínica externa nem avaliação de equidade por subgrupo. A tabela é resultado de uma execução; versões e hardware podem alterar valores.

## Fontes e licença

- [MedMNIST v2](https://github.com/MedMNIST/MedMNIST) e [Zenodo](https://zenodo.org/records/10519195): PneumoniaMNIST, CC BY 4.0. Dataset original: Kermany et al., *Cell* (2018), [DOI](https://doi.org/10.1016/j.cell.2018.02.010).
- [Pesos ResNet18 torchvision](https://pytorch.org/vision/stable/models/generated/torchvision.models.resnet18.html).
