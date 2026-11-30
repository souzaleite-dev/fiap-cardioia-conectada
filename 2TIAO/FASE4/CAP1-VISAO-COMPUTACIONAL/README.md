# CardioIA Conectada • Fase 4: Visão Computacional na Clínica

Bruno de Souza Leite (RM567213) · Grupo 54 · Graduação ON em IA, 2TIAO.

Protótipo **educacional** que compara uma CNN do zero e ResNet18 pré-treinada na classificação de radiografias pediátricas **normal × pneumonia**, usando PneumoniaMNIST. Não realiza diagnóstico e não utiliza dados dos sensores da Fase 3. O uso de radiografias públicas de saúde está previsto no enunciado; a tarefa não é uma classificação cardiológica.

## Entregáveis

- [`CardioIA_Fase4.ipynb`](CardioIA_Fase4.ipynb): notebook completo com preparação, treinamento, avaliação e painel interativo por índice de imagem de teste. Abrir no [Google Colab](https://colab.research.google.com/) e executar em ordem (GPU recomendada).
- [`RELATORIO.pdf`](RELATORIO.pdf) e [`RELATORIO.md`](RELATORIO.md): relatório e justificativas.
- [`figuras/metricas.png`](figuras/metricas.png), [`figuras/matrizes.png`](figuras/matrizes.png) e [`figuras/prototipo.png`](figuras/prototipo.png): capturas de métricas, matrizes e painel da execução.
- [`resultados.json`](resultados.json): métricas e matrizes em formato legível por máquina.
- [`modelos/`](modelos/): pesos finais da CNN e da cabeça de classificação da ResNet18. Para a ResNet também são necessários os pesos oficiais do extrator, obtidos automaticamente pelo torchvision.
- [`scripts/verificar_resultados.py`](scripts/verificar_resultados.py): recarrega os pesos e verifica as matrizes e métricas no conjunto de teste, sem retreinar.
- [`requirements.txt`](requirements.txt): versões do ambiente usado na execução registrada.

## Reprodução

O notebook baixa o [PneumoniaMNIST do Zenodo](https://zenodo.org/records/10519652/files/pneumoniamnist.npz?download=1), verifica o MD5 `28209eda62fecd6e6a2d98b1501bb15f` e baixa os pesos oficiais de ResNet18 via torchvision quando necessário. Exige Python, PyTorch, torchvision, NumPy, scikit-learn, Pillow e Matplotlib; estão presentes em geral no Colab. Execute todas as células; quatro épocas para CNN e seis para a cabeça ResNet. O teste nunca é usado na seleção da época. No fim, altere `indice` na célula de protótipo para explorar outra imagem.

As partições oficiais têm 4.708/524/624 exemplos; excluímos da validação 8 imagens idênticas ao treino após auditoria de SHA-256, restando 4.708/516/624. Não há imagens exatamente repetidas entre teste e as demais partições; há 18 duplicatas internas no treino e 3 no teste, preservadas para comparabilidade. A fonte reduziu radiografias para 28×28 pixels; o notebook amplia a 64×64, repete canais e normaliza conforme ImageNet. A separação por paciente não pode ser verificada, pois não há IDs disponíveis.

### Passo a passo no Google Colab

1. Acesse o [Colab](https://colab.research.google.com/), escolha **Arquivo → Fazer upload de notebook** e selecione `CardioIA_Fase4.ipynb`. Também é possível abrir o notebook por GitHub se a conta tiver acesso ao repositório privado.
2. Em **Ambiente de execução**, selecione GPU se disponível. CPU também funciona, porém o treinamento pode demorar mais.
3. Escolha **Executar tudo**. O notebook baixa o dataset e os pesos ImageNet, verifica o MD5 do dataset, audita duplicatas, treina os modelos usando treino/validação e só então avalia o teste. É necessário acesso à internet na primeira execução.
4. Na última célula, altere `indice` para explorar uma das 624 imagens de teste e execute-a novamente. O gráfico mostra o rótulo conhecido e as saídas dos modelos; não é uma ferramenta para receber exames de pacientes.

Os resultados e figuras já registrados podem ser conferidos no repositório sem repetir o treinamento. A execução salva novos arquivos relativos ao diretório de trabalho do Colab; baixe-os caso queira preservá-los. Versões e hardware diferentes podem alterar os resultados.

### Verificar os pesos e as métricas sem treinar

Com Python 3.12, em terminal, estando nesta pasta:

```bash
python3.12 -m venv .venv
source .venv/bin/activate
pip install -r requirements.txt
python scripts/verificar_resultados.py
```

O teste baixa o NPZ para uma pasta temporária quando necessário e usa os pesos oficiais ResNet18 via cache do torchvision ou download. Verifica o MD5 do dataset, carrega os pesos salvos da CNN e da cabeça, classifica as 624 imagens de teste em CPU e compara os resultados com `resultados.json`. Para executar inteiramente offline após obter os dois arquivos oficiais, use:

```bash
python scripts/verificar_resultados.py --dados /caminho/pneumoniamnist.npz --resnet-pesos /caminho/resnet18-f37072fd.pth
```

Essa verificação foi executada com Python 3.12, PyTorch 2.15.0 e torchvision 0.29.2. As duas matrizes e métricas coincidiram com os resultados registrados. A disponibilidade das mesmas versões de PyTorch depende do sistema operacional e da arquitetura.

## Resultado observado no teste

| Modelo | Acurácia | Precisão | Recall | F1 |
|---|---:|---:|---:|---:|
| CNN do zero | 85.7% | 84.6% | 94.4% | 89.2% |
| ResNet18 + cabeça | 82.7% | 79.5% | 97.4% | 87.6% |

A matriz da CNN foi `[[167, 67], [22, 368]]` e a da ResNet foi `[[136, 98], [10, 380]]`; as linhas são a classe real (normal, pneumonia) e as colunas a previsão. Assim, houve respectivamente 22 e 10 pneumonias classificadas como normais. As probabilidades não foram calibradas. O desempenho em radiografias pediátricas de baixa resolução não permite inferir eficácia em outros pacientes, hospitais ou tarefas. Não houve validação clínica externa nem avaliação de equidade por subgrupo. A tabela é resultado de uma execução; versões e hardware podem alterar valores.

## Fontes e licença

- [MedMNIST v2](https://github.com/MedMNIST/MedMNIST) e [Zenodo](https://zenodo.org/records/10519195): PneumoniaMNIST, CC BY 4.0. Dataset original: Kermany et al., *Cell* (2018), [DOI](https://doi.org/10.1016/j.cell.2018.02.010).
- [Pesos ResNet18 torchvision](https://pytorch.org/vision/stable/models/generated/torchvision.models.resnet18.html).
