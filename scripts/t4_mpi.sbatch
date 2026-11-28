#!/bin/bash
#SBATCH --job-name=t4-pr-mpi
#SBATCH --exclusive
#SBATCH --time=01:00:00
#SBATCH --output=results/mpi-%j.out   # submeter_todos.sh troca por mpi-PXX-<job>.out
# Versao MPI. O numero de nos e de processos vem do sbatch (ver submeter_todos.sh).
# Verificacao com MPI_Allreduce (e, se VERIFICACOES incluir bcast, tambem P broadcasts).
cd "$SLURM_SUBMIT_DIR"
source scripts/ambiente.sh
source scripts/cabecalho.sh
P=$SLURM_NTASKS
PPN=$(( P / SLURM_NNODES ))
# um processo por nucleo fisico; com mais de 8 por no, usa as threads do HT
if [ "$PPN" -gt 8 ]; then
  MAPA="--map-by ppr:$PPN:node --bind-to hwthread --use-hwthread-cpus"
else
  MAPA="--map-by ppr:$PPN:node --bind-to core"
fi
echo "# P=$P processos_por_no=$PPN verificacao=\"$VERIFICACOES\" mpirun $MAPA"
for verif in $VERIFICACOES; do
  for r in $(seq $REPS); do
    # a 1a repeticao grava o vetor final (comparado com o sequencial em analisar.py)
    SAIDA=""; [ "$r" = 1 ] && SAIDA="-o results/ranks-P$P-$verif.bin"
    mpirun -np $P $MAPA ./pagerank_mpi "$GRAFO" -t "$LIMIAR" -v $verif $SAIDA
  done
done
echo "# fim $(date '+%F %T')"
