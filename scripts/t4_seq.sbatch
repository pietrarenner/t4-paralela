#!/bin/bash
#SBATCH --job-name=t4-pr-seq
#SBATCH --nodes=1
#SBATCH --ntasks=1
#SBATCH --exclusive
#SBATCH --time=00:30:00
#SBATCH --output=results/seq-%j.out   # submeter_todos.sh troca por seq-P01-<job>.out
# Versao sequencial: tempo de referencia (T1) e fracao sequencial s.
cd "$SLURM_SUBMIT_DIR"
source scripts/ambiente.sh
source scripts/cabecalho.sh
for r in $(seq $REPS); do
  # a 1a repeticao grava o vetor final, referencia para comparar com o MPI
  SAIDA=""; [ "$r" = 1 ] && SAIDA=results/ranks-seq.bin
  mpirun -np 1 --bind-to core ./pagerank_seq "$GRAFO" "$LIMIAR" 0.85 1000 $SAIDA
done
echo "# fim $(date '+%F %T')"
