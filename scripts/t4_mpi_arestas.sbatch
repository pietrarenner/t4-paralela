#!/bin/bash
#SBATCH --job-name=t4-mpi-arestas
#SBATCH --exclusive
#SBATCH --time=01:00:00
#SBATCH --output=results/arestas/mpi-%j.out   # submeter_arestas.sh troca por mpi-PXX-<job>.out
# Igual a t4_mpi.sbatch, mas com a DIVISAO POR ARESTAS (opcao -b arestas do
# pagerank_mpi): os blocos de vertices sao escolhidos para que cada processo
# fique com ~1/P de (vertices + arestas), em vez de 1/P dos vertices.
# As saidas vao para results/arestas/, separadas da serie original.
set -e
cd "$SLURM_SUBMIT_DIR"
source scripts/ambiente.sh
source scripts/cabecalho.sh
RES="results/arestas${TROCA:+-$TROCA}"
P=$SLURM_NTASKS
PPN=$(( P / SLURM_NNODES ))
# um processo por nucleo fisico; com mais de 8 por no, usa as threads do HT
if [ "$PPN" -gt 8 ]; then
  MAPA="--map-by ppr:$PPN:node --bind-to hwthread --use-hwthread-cpus"
else
  MAPA="--map-by ppr:$PPN:node --bind-to core"
fi
echo "# P=$P processos_por_no=$PPN divisao=arestas troca=${TROCA:-completa} verificacao=\"$VERIFICACOES\" mpirun $MAPA"
for verif in $VERIFICACOES; do
  for r in $(seq $REPS); do
    # a 1a repeticao grava o vetor final (comparado com o sequencial em analisar.py)
    SAIDA=""; [ "$r" = 1 ] && SAIDA="-o $RES/ranks-P$P-$verif.bin"
    mpirun -np $P $MAPA ./pagerank_mpi "$GRAFO" -t "$LIMIAR" -v $verif -b arestas -x "${TROCA:-completa}" $SAIDA
  done
done
echo "# fim $(date '+%F %T')"
