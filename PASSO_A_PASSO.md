# Passo a passo no Atlântica

Tudo é rodado **no nó de login**, de dentro da pasta do projeto. Os scripts
submetem os jobs com `sbatch`; nada pesado roda no login.

## 0. Levar o projeto para o cluster

```bash
scp t4-pagerank-mpi.zip USUARIO@ATLANTICA:~
ssh USUARIO@ATLANTICA
unzip t4-pagerank-mpi.zip
cd t4-pagerank-mpi
```

(Ou, se já tiver criado o repositório no GitHub: `git clone ...` e `cd`.)

## 1. Conferir o MPI e escolher os nós

```bash
which mpicc mpirun && mpirun --version   # se funcionar (como nos outros trabalhos), não precisa de módulo
sinfo -N -o "%N %P %c %T"                # nós: nome, partição, CPUs, estado
```

No `sinfo -N`, escolha **4 nós da mesma partição e com o mesmo número de CPUs**
(de preferência `idle`). Anote os nomes.

## 2. Editar `scripts/ambiente.sh`

```bash
nano scripts/ambiente.sh
```

Obrigatório, só esta linha:

```bash
NOS=${NOS:-atl01,atl02,atl03,atl04}                # os 4 nós escolhidos
```

Só se precisar (normalmente ficam como estão). `GRAFO` e `LIMIAR` **não** se
editam: a calibração escolhe e grava em `scripts/escolha.sh`.

```bash
MODULO_MPI=${MODULO_MPI:-}     # só se "which mpicc" não achou nada (ver: module avail)
PARTICAO=${PARTICAO:-}         # só se não for a partição padrão (ver: sinfo)
REPS=${REPS:-10}               # repetições por medição
VERIFICACOES=${VERIFICACOES:-allreduce}   # "allreduce bcast" = também mede P broadcasts (opcional)
```

Os scripts usam opções do `mpirun` do **Open MPI**; se o `mpirun --version`
mostrar outro MPI (MPICH, Intel MPI), avise.

## 3. Compilar e baixar o grafo

```bash
bash scripts/preparar.sh
```

Compila (`make`) e baixa o `soc-LiveJournal1` do SNAP para `data/` (~250 MB
compactado, ~1 GB descompactado). Se o cluster não tiver internet, o download
falha; tudo bem: a calibração usa um grafo sintético no lugar.

## 4. Calibração (versão sequencial entre 30 e 60 s)

```bash
bash scripts/calibrar.sh
squeue -u $USER                         # espere o job sumir da fila
cat results/calibracao/calibracao-*.out
cat scripts/escolha.sh
```

O job roda no 1º nó de `NOS` e tenta, em ordem:
1. grafo real com limiar 1e-10, 1e-11, … 1e-15, até cair em 30–60 s;
2. se não der, grafo sintético, ajustando o número de vértices pelo tempo medido.

O resultado fica em `scripts/escolha.sh` (grafo e limiar). Todos os jobs
seguintes usam esse arquivo. Se terminar com `ERRO`, mande a saída do `.out`.

## 5. Série de medições

```bash
bash scripts/submeter_todos.sh
squeue -u $USER                         # espere os 8 jobs terminarem
```

Submete, todos com `--exclusive` e sempre nos mesmos nós:

| job | nós | processos |
|---|---|---|
| sequencial | 1º | 1 |
| MPI P = 1, 2, 4, 8 | 1º | P |
| MPI P = 16 | 1º e 2º | 8 por nó |
| MPI P = 32 | os 4 | 8 por nó |
| MPI P = 64 (HT) | os 4 | 16 por nó |

Cada job roda `REPS` (10) vezes, com a verificação feita por um único
`MPI_Allreduce`. Com `VERIFICACOES="allreduce bcast"` cada P roda também 10
vezes com P broadcasts, só para comparar o custo das duas coletivas (opcional;
o enunciado pede qual coletiva foi usada e quanto ela custa).

As saídas ficam em `results/`, com o número de processos no nome:
`seq-P01-<job>.out`, `mpi-P01-<job>.out`, `mpi-P02-<job>.out` … `mpi-P64-<job>.out`.
No `squeue` os jobs aparecem como `t4-seq`, `t4-mpi-P01` … `t4-mpi-P64`.

Conferir se algum job falhou:

```bash
grep -L RESULT results/*.out            # arquivos sem nenhum resultado = job com problema
grep -il "error\|abort\|killed" results/*.out
```

## 5b. Segunda série: divisão por arestas

Na primeira série cada processo fica com 1/P dos **vértices**; no LiveJournal
isso deu a um processo 58 M das 69 M arestas (P = 2), e os outros ficaram
esperando por ele. Esta série repete tudo (mesmos nós, grafo, limiar e
repetições) dividindo por **arestas** (`-b arestas`): cada processo fica com
~1/P de vértices + arestas. O código C não muda.

```bash
bash scripts/submeter_arestas.sh
squeue -u $USER                         # espere os 7 jobs terminarem
python3 scripts/analisar.py results/arestas relatorio/fig-arestas
python3 scripts/excel.py results/arestas results/arestas/resultados.xlsx relatorio/fig-arestas
```

As saídas vão para `results/arestas/` (`mpi-P01-<job>.out` … `mpi-P64-<job>.out`),
separadas da primeira série. A versão sequencial não roda de novo: o script
copia `results/seq-*.out` e `results/ranks-seq.bin` para lá.

## 6. Análise (gráficos e tabelas)

No cluster, se tiver Python com matplotlib:

```bash
python3 -m pip install --user matplotlib    # só se faltar
python3 scripts/analisar.py results relatorio/fig
```

Se não der no cluster, copie a pasta `results/` para o seu PC e rode lá o
mesmo comando (os arquivos `results/ranks-*.bin` são necessários para a
comparação vértice a vértice).

Confira no início de `relatorio/fig/tabela.txt`:
- `Equivalencia pelo resumo: OK`
- todos os `ranks-P*.bin` com N/N iguais bit a bit
- `Nos fixos: OK (...)`

## 7. Relatório

Em `relatorio/relatorio.tex`:
1. troque os nomes e o link do repositório (início do arquivo);
2. troque cada valor em **vermelho** (`\VAL{...}`) pelo número de
   `relatorio/fig/tabela.txt`; revise as frases sobre HT e Amdahl conforme os
   resultados;
3. apague a nota vermelha no topo da página de tabelas (“Os números abaixo são
   de um teste local…”);
4. compile (no PC ou no Overleaf, enviando a pasta `relatorio/` e a `src/` e
   `scripts/`, que o anexo de código usa):

```bash
cd relatorio && pdflatex relatorio.tex && pdflatex relatorio.tex
```

## 8. Repositório público

```bash
git add -A
git commit -m "Medicoes no Atlantica"
git remote add origin https://github.com/USUARIO/t4-pagerank-mpi.git
git push -u origin main
```

Precisam estar no repositório: o código, os scripts e a pasta `results/`
inteira, com estes arquivos:

| arquivo | o que tem |
|---|---|
| `results/calibracao/calibracao-*.out` | cada tentativa da calibração e a escolha |
| `results/escolha.sh` | grafo e limiar usados na série |
| `results/submissao-*.txt` | data, nós, configuração e job id de cada job submetido |
| `results/seq-P01-<job>.out`, `results/mpi-P01-<job>.out` … `mpi-P64-<job>.out` | saídas do Slurm: cabeçalho (job, nós, CPU, MPI, compilador, commit, problema) e cada execução |
| `results/analise.txt` | resultado do `analisar.py`: tempos, speed-up, fases, equivalência e nós |

Os `results/ranks-*.bin` (vetores finais, ~39 MB cada) ficam fora do git por
tamanho; a comparação deles fica registrada em `results/analise.txt`.

## Se algo der errado

| Sintoma | O que fazer |
|---|---|
| `Defina NOS em scripts/ambiente.sh` | faltou o passo 2 |
| `Rode antes a calibracao` | faltou o passo 4 |
| job fica `PD` muito tempo | algum dos 4 nós está ocupado: `squeue -w atl01,...`; se demorar demais, troque a lista inteira de `NOS` e **refaça a calibração** |
| `mpicc: command not found` | `MODULO_MPI` errado |
| `Illegal instruction` | não deveria acontecer (sem `-march=native`); avise |
| erro no `mpirun` sobre `--map-by`/`--bind-to` | o MPI não é Open MPI; avise qual é |
| `analisar.py` mostra `ATENCAO` | leia a mensagem: execuções de outro problema ou fora dos nós fixos |
