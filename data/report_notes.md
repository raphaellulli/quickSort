# Notas para o relatorio

## Metodologia

Foram avaliados vetores aleatorios de inteiros com elementos distintos, gerados como permutacoes de `0` ate `n - 1`, e tamanhos de `2^10` ate `2^20`. Para cada tamanho foram feitas 1000 execucoes. Em cada execucao, a mesma permutacao foi copiada para as duas versoes do QuickSort, e ambas foram ordenadas de fato. A contagem considera apenas comparacoes entre elemento e pivo durante a particao.

A versao original usa pivo fixo no ultimo elemento. A versao melhorada usa Introsort: ela comeca como QuickSort, mas troca para HeapSort quando a profundidade das particoes passa de `2 floor(log2 n)`. Essa troca fornece garantia deterministica de pior caso `O(n log n)`.

## Valores empiricos de X

- Ajuste por minimos quadrados para o original: `X = 1.242334`.
- Ajuste por minimos quadrados para o melhorado: `X = 1.242444`.
- No maior tamanho (`n = 1048576`), o original teve `X = 1.244741` e media de `26104105.786` comparacoes.
- No maior tamanho (`n = 1048576`), o melhorado teve `X = 1.244844` e media de `26106279.542` comparacoes.

O valor discutido em sala foi aproximadamente `1,4` para `n log2 n`. Os valores empiricos ficam abaixo disso na faixa finita testada porque a formula completa do numero esperado de comparacoes possui um termo linear negativo: `E[C_n] = 2(n + 1)H_n - 4n`. Como `2 ln(n) = 2 ln(2) log2(n)`, o coeficiente assintotico tende a `2 ln(2) ~= 1,386`, isto e, aproximadamente `1,4`.

## Discussao da nova versao

O Introsort evita deterministicamente o pior caso quadratico porque limita a profundidade da arvore de particoes e usa HeapSort nos subproblemas restantes. Assim, mesmo quando o pivo fixo produzir particoes muito desbalanceadas, o custo total fica em `O(n log n)`. No caso medio aleatorio, a diferenca tende a ser pequena, pois o fallback raramente e necessario.
