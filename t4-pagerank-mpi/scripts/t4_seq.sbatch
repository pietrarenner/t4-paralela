#!/bin/bash
#SBATCH --job-name=t4-pr-seq
#SBATCH --nodes=1
#SBATCH --ntasks=1
#SBATCH --exclusive
#SBATCH --time=00:30:00
#SBATCH --output=results/seq-%j.out
# Versao sequencial: tempo de referencia (T1) e fracao sequencial s.
cd "$SLURM_SUBMIT_DIR"
source scripts/ambiente.sh
echo "# $(date) $(hostname) grafo=$GRAFO limiar=$LIMIAR"
echo "# nos do job: $(scontrol show hostnames "$SLURM_JOB_NODELIST" 2>/dev/null | paste -sd, -) (exclusivo)"
echo "# cpu: $(lscpu | sed -n 's/^Model name: *//p'); $(lscpu | sed -n 's/^Core(s) per socket: *//p') nucleos/soquete, $(lscpu | sed -n 's/^Socket(s): *//p') soquete(s), $(lscpu | sed -n 's/^Thread(s) per core: *//p') threads/nucleo"
for r in $(seq $REPS); do
  # a 1a repeticao grava o vetor final, referencia para comparar com o MPI
  SAIDA=""; [ "$r" = 1 ] && SAIDA=results/ranks-seq.bin
  mpirun -np 1 --bind-to core ./pagerank_seq "$GRAFO" "$LIMIAR" 0.85 1000 $SAIDA
done
