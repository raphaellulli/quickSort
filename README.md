# Experimento QuickSort - PAA

Este projeto gera a parte pratica do exercicio de PAA sobre QuickSort.

O experimento usa vetores aleatorios de inteiros com elementos distintos,
gerados como permutacoes de `0` ate `n - 1`, e tamanhos de `2^10` ate `2^20`.
Para cada tamanho, sao feitas 1000 execucoes. A contagem considera comparacoes
entre elemento e pivo na particao classica em que uma chamada sobre um subvetor
de tamanho `m` realiza `m - 1` comparacoes.

## Variantes implementadas

- `original_fixed_pivot`: QuickSort original com pivo fixo no ultimo elemento.
- `randomized_pivot`: QuickSort randomizado, que escolhe um pivo aleatorio em
  cada particao e o move para a posicao final antes de particionar.
- `introsort_deterministic`: alternativa deterministica. Comeca como QuickSort
  e troca para HeapSort quando a profundidade das particoes passa de
  `2 floor(log2 n)`, garantindo pior caso `O(n log n)`.

Para vetores aleatorios com elementos distintos, o pivo fixo do algoritmo
original tem rank uniformemente distribuido. Por isso, no caso medio, a
distribuicao do numero de comparacoes e a mesma da versao randomizada. A
vantagem da versao randomizada aparece contra entradas adversarias, como vetores
ja ordenados, que fazem o pivo fixo cair no pior caso.

Pelo artigo de JaJa, a versao melhorada mais alinhada ao enunciado e o
QuickSort randomizado: ele evita o pior caso sistematico do pivo fixo com alta
probabilidade, independentemente da distribuicao da entrada. Se o professor
exigir garantia deterministica de pior caso `O(n log n)`, use a opcao
`--improved introsort`.

## Como reproduzir

Compile:

```powershell
New-Item -ItemType Directory -Force -Path build
g++ -O2 -std=c++17 -Wall -Wextra -pedantic src/quicksort_experiment.cpp -o build/quicksort_experiment.exe
```

Execute os experimentos:

```powershell
.\build\quicksort_experiment.exe --runs 1000 --min-exp 10 --max-exp 20 --seed 20260617 --out-dir data
```

Para gerar a versao alternativa com garantia deterministica:

```powershell
.\build\quicksort_experiment.exe --runs 1000 --min-exp 10 --max-exp 20 --seed 20260617 --out-dir data_introsort --improved introsort
```

Gere os graficos:

```powershell
python scripts/plot_results.py --data-dir data --out-dir charts
```

## Saidas

- `data/comparisons_summary.csv`: medias, desvios, minimos, maximos e valor
  empirico de `X = media / (n log2 n)`.
- `data/comparisons_runs.csv`: comparacoes de cada execucao.
- `data/final_comparison_table.csv`: tabela final lado a lado com original e
  melhorado, incluindo tambem os testes adversarios.
- `data/final_comparison_table.md`: a mesma tabela em Markdown para colar no
  relatorio.
- `data/adversarial_comparisons.csv`: contagens do teste com vetor ordenado e
  reversamente ordenado.
- `data/adversarial_comparison_table.csv`: tabela adversaria resumida.
- `data/adversarial_comparison_table.md`: tabela adversaria em Markdown.
- `data/worst_case_reference.csv`: comparacao entre o pior caso do pivo fixo e
  a expectativa do QuickSort randomizado.
- `data/report_notes.md`: texto e numeros prontos para usar no relatorio.
- `charts/media_comparacoes.png`: media de comparacoes em funcao de `n`.
- `charts/comparativo_media_original_introsort.png`: grafico comparativo da
  media de comparacoes do original e do Introsort.
- `charts/x_empirico.png`: valor empirico de `X` por tamanho.
- `charts/comparativo_x_original_introsort.png`: grafico comparativo de `X`.
- `charts/pior_caso_original_introsort.png`: grafico do teste adversario com
  vetor ordenado e reversamente ordenado.
- `charts/pior_caso_vs_randomizado.png`: referencia visual do pior caso.

## Observacao metodologica

O programa executa de fato as duas versoes do QuickSort sobre vetores
materializados. Em cada rodada, uma permutacao aleatoria e gerada, copiada, e as
duas copias sao ordenadas separadamente: uma com pivo fixo no ultimo elemento e
outra com pivo aleatorio.
