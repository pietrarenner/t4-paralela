# T4 – Fases paralelas com MPI: PageRank

PageRank por iteração de potência, em C com MPI, no modelo de fases paralelas
(cálculo local → verificação da parada → troca com todos).

## Origem do código

Adaptado de **nikos912000/parallel-pagerank** (Nikos Katirtzis, 2014),
<https://github.com/nikos912000/parallel-pagerank>, versão serial
`pagerank_serial.c`, baseada na implementação em MATLAB de Cleve Moler.
A cópia original está em [`original/`](original/) para comparação.

O que mudou em relação ao original:

| Original | Aqui |
|---|---|
| `N` passado como argumento | `N` = maior id + 1, lido do arquivo |
| lista de saída por vértice, `realloc` a cada aresta | transposta em CSR (quem aponta para `v`) |
| *push*: cada vértice soma no rank dos destinos | *pull*: cada vértice soma as contribuições que recebe, então cada processo só escreve nos seus vértices |
| só versão serial e Pthreads | versão sequencial (`pagerank_seq`) e MPI (`pagerank_mpi`) |
| imprime só o tempo | imprime iterações, resíduo, soma dos ranks, vértice de maior rank e o tempo de cada fase |

Mantidos: o modelo (fator `d`, teletransporte uniforme, massa dos vértices sem
saída espalhada para todos) e a parada (maior `|p_t1 - p_t0|` < limiar).

## Fases de cada iteração (`src/pagerank_mpi.c`)

1. **Cálculo local** – cada processo calcula o novo rank dos seus `N/P` vértices,
   a maior variação local, a massa local dos vértices sem saída e as
   contribuições `x[v] = p[v]/grau(v)` do seu bloco.
2. **Verificação** – `MPI_Allreduce(MAX)` da maior variação; todos param juntos
   se ela for menor que o limiar (`-v bcast` troca por `P` chamadas de `MPI_Bcast`).
3. **Troca com todos** – `MPI_Allgatherv` das contribuições (todos ficam com o
   vetor inteiro) e `MPI_Allreduce(SUM)` da massa sem saída.

## Equivalência com a versão sequencial

Os resultados são **idênticos bit a bit** aos da versão sequencial, para qualquer P:

- Dentro de cada vértice, as duas versões fazem a mesma conta na mesma ordem.
- As somas globais (massa dos vértices sem saída, soma dos ranks, checksum) são
  feitas em ponto fixo com inteiros de 64 bits (`src/soma_fixa.h`). Soma de
  inteiros é associativa, então a ordem das parciais no `MPI_Allreduce` não muda
  o resultado (em ponto flutuante mudaria o último bit).
- Toda execução imprime: iterações, resíduo final, soma dos ranks, vértice de
  maior rank e um checksum `Σ p_v·(v mod 1009 + 1)` (também como inteiro exato).
- A 1ª repetição de cada job grava o vetor final (`results/ranks-*.bin`);
  `scripts/analisar.py` (via `scripts/comparar.py`) compara vértice a vértice
  com o da versão sequencial e gera a tabela de equivalência do relatório.

## Como reproduzir no Atlântica

```bash
bash scripts/preparar.sh                 # compila e baixa soc-LiveJournal1 do SNAP
# editar NOS em scripts/ambiente.sh: 4 nós fixos (ver: sinfo -N -o "%N %P %c %T")
bash scripts/calibrar.sh                 # escolhe grafo/limiar p/ T1 entre 30 e 60 s (no 1º nó)
cat scripts/escolha.sh                   # conferir a escolha (depois que o job terminar)
bash scripts/submeter_todos.sh           # seq + P = 1, 2, 4, 8, 16, 32, 64
python3 scripts/analisar.py results relatorio/fig   # tabelas e gráficos
cd relatorio && pdflatex relatorio.tex
```

- **Nós exclusivos e fixos:** todos os jobs usam `--exclusive` e `--nodelist`
  com os nós de `NOS`: calibração, sequencial e P = 1..8 no 1º nó; P = 16 nos
  2 primeiros; P = 32 e 64 nos 4. Cada execução imprime em que nós rodou (e
  quantos processos em cada); o log do job traz também o modelo da CPU.
  `analisar.py` lista os nós por P e avisa se algum job fugiu dos nós fixos.
- **Calibração:** `calibrar.sbatch` roda só a versão sequencial, num nó exclusivo.
  Primeiro aperta o limiar no grafo real (1e-10 … 1e-15); se nenhum cair em
  30–60 s, gera um grafo sintético e ajusta `N` pelo tempo medido. A escolha
  vai para `scripts/escolha.sh` (versione esse arquivo) e é usada por todos os
  outros scripts. Faixa: `ALVO_MIN`/`ALVO_MAX`.
- Na primeira leitura de um grafo é gravado `<grafo>.csr` (binário); as
  execuções seguintes leem esse cache em vez do texto.
- Ajuste o `module load` do MPI em `scripts/ambiente.sh` (veja `module avail`).
- Sem acesso à internet: `bash scripts/preparar.sh sintetico` e
  `GRAFO=data/sintetico-4M.txt bash scripts/submeter_todos.sh`.
- Variáveis: `GRAFO`, `LIMIAR` (padrão `1e-12`), `REPS` (padrão 5).
- Nós exclusivos: 1 nó até 8 processos, 2 nós com 16, 4 nós com 32 e 64 (HT).

## Uso direto

```bash
make
mpirun -np 1 ./pagerank_seq grafo.txt [limiar] [d] [max_iter] [ranks.bin]   # usa MPI_Wtime, sem comunicação
mpirun -np 8 ./pagerank_mpi grafo.txt -t 1e-12 [-d 0.85] [-i max_iter] [-v allreduce|bcast] [-b nos|arestas]
./gen_graph N grau_medio semente > grafo.txt     # grafo sintético no formato SNAP
```

Cada execução termina com uma linha `RESULT ...` que `scripts/analisar.py` lê.
`-b arestas` divide os vértices para equilibrar vértices + arestas por processo
(o padrão, `nos`, dá `N/P` vértices a cada um).

## Arquivos

```
src/soma_fixa.h      somas globais em ponto fixo (resultado igual para qualquer P)
src/graph.h          leitura do grafo SNAP, montagem da CSR e cache binário
src/pagerank_seq.c   versão sequencial (referência, T1 e fração sequencial s)
src/pagerank_mpi.c   versão MPI, fases paralelas
src/gen_graph.c      gerador de grafo sintético
scripts/             sbatch, submissão (nós fixos em ambiente.sh), análise
results/             saídas do Slurm (results/local: teste num PC de 4 núcleos)
relatorio/           relatório LaTeX
original/            código de partida, sem alterações
```
