# CardioIA — Relatório de pré-processamento e classificação

**Fase 4, Capítulo 1 · Bruno de Souza Leite (RM567213) · Grupo 54**  
Experimento educacional com radiografias pediátricas; não é ferramenta de diagnóstico.

## Dados e preparação

Foi utilizado o PneumoniaMNIST, parte do MedMNIST v2, distribuído pelo [Zenodo](https://zenodo.org/records/10519195) sob [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). Os dados derivam do conjunto de radiografias pediátricas de Kermany et al. (Cell, 2018, [doi:10.1016/j.cell.2018.02.010](https://doi.org/10.1016/j.cell.2018.02.010)). A fonte fez corte central e reduziu imagens para 28×28 pixels em tons de cinza. Rótulos são normal (0) e pneumonia (1). É uma aplicação de visão em saúde admitida pelo enunciado, mas não representa diagnóstico cardiológico.

Partimos das partições oficiais da fonte, que separou 90/10 do treino original para treino/validação e reservou teste próprio. O MD5 é verificado. Uma auditoria de hashes SHA-256 encontrou 8 imagens idênticas no treino e validação: removemos as 8 da validação (524 → 516). Nenhuma coincidência exata com o teste; há 18 linhas duplicadas no treino e 3 no teste, preservadas. Ausência de IDs impede verificar separação por paciente ou quase duplicatas.

| Partição | Normal | Pneumonia | Total |
|---|---:|---:|---:|
| train | 1214 | 3494 | 4708 |
| val | 135 | 381 | 516 |
| test | 234 | 390 | 624 |

Pipeline idêntico nas duas abordagens: leitura do NPZ para matriz uint8; conversão a PIL em cinza; redimensionamento bilinear 28×28 → 64×64; repetição do canal para RGB; conversão para tensor em [0,1]; normalização por médias e desvios do ImageNet. Essa padronização aceita ResNet pré-treinada, mas a ampliação não recria detalhes. Não houve aumento artificial de imagens.

## Modelos e avaliação

A CNN do zero possui três blocos convolucionais, ReLU, pooling e camada linear. Treinou por quatro épocas com Adam (taxa 0,001). Na ResNet18 pré-treinada no ImageNet, o extrator foi congelado e a nova camada linear de duas classes foi treinada por seis épocas com Adam (0,001), em atributos pré-computados. Em ambos os casos, selecionou-se a época de menor perda na validação; o teste foi reservado para avaliação final. Semente 42; lotes de 64. Classe positiva: pneumonia.

| Modelo | Acurácia | Precisão | Recall | F1 |
|---|---:|---:|---:|---:|
| CNN do zero | 85.7% | 84.6% | 94.4% | 89.2% |
| ResNet18 + camada treinada | 82.7% | 79.5% | 97.4% | 87.6% |

Matrizes de confusão (linhas: real normal/pneumonia; colunas: previsto normal/pneumonia): CNN `[[167, 67], [22, 368]]` e ResNet `[[136, 98], [10, 380]]`. A precisão mede a proporção de previsões positivas corretas; recall mede a parcela das pneumonias identificadas. Os falsos negativos devem ser considerados, ainda que acurácia seja elevada. Imagens das métricas e matrizes estão em `figuras/` e no notebook.

## Limitações e apresentação

O protótipo é o painel interativo no notebook: seleciona uma imagem de teste e mostra rótulo e saídas dos modelos. Não recebe exames reais e não orienta tratamento. As saídas não foram calibradas. Dados pediátricos, baixa resolução, proveniência limitada, desbalanceamento e transferência de imagens naturais prejudicam generalização. Não há validação externa, intervalos de confiança ou atributos suficientes para avaliação de fairness. A avaliação deve ser ampliada por instituição e subgrupos demográficos com base legal e supervisão profissional antes de qualquer aplicação clínica. A solução não usa os sinais de IoT da fase anterior.

**Reprodução:** abrir `CardioIA_Fase4.ipynb` no Google Colab e executar em ordem. Ele baixa dados e pesos públicos se não existirem. As métricas podem variar conforme versão e hardware; os resultados registrados refletem a execução documentada no notebook.
