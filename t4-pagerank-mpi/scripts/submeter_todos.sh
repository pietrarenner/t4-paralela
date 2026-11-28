#!/bin/bash
# Submete toda a serie de medicoes: nos exclusivos (--exclusive nos .sbatch),
# o minimo que de um processo por nucleo fisico (1 no ate 8 processos, 2 com 16,
# 4 com 32 e 64/HT), e SEMPRE OS MESMOS NOS (lista NOS em scripts/ambiente.sh):
#   seq e P=1..8 -> no 1;  P=16 -> nos 1-2;  P=32 e 64 -> nos 1-4
cd "$(dirname "$0")/.."
mkdir -p results
if [ ! -f scripts/escolha.sh ] && [ -z "$GRAFO" ]; then
  echo "Rode antes a calibracao: bash scripts/calibrar.sh"
  echo "(ela escolhe grafo e limiar para T1 entre 30 e 60 s e grava scripts/escolha.sh)"
  exit 1
fi
source scripts/ambiente.sh
source scripts/nos.sh
confere_nos
N1=$(lista_nos 1); N2=$(lista_nos 2); N4=$(lista_nos 4)
echo "Medindo com GRAFO=$GRAFO LIMIAR=$LIMIAR"
sbatch $SB_PART --nodelist=$N1 scripts/t4_seq.sbatch
sbatch $SB_PART --nodelist=$N1 --nodes=1 --ntasks=1  scripts/t4_mpi.sbatch
sbatch $SB_PART --nodelist=$N1 --nodes=1 --ntasks=2  scripts/t4_mpi.sbatch
sbatch $SB_PART --nodelist=$N1 --nodes=1 --ntasks=4  scripts/t4_mpi.sbatch
sbatch $SB_PART --nodelist=$N1 --nodes=1 --ntasks=8  scripts/t4_mpi.sbatch
sbatch $SB_PART --nodelist=$N2 --nodes=2 --ntasks=16 --ntasks-per-node=8  scripts/t4_mpi.sbatch
sbatch $SB_PART --nodelist=$N4 --nodes=4 --ntasks=32 --ntasks-per-node=8  scripts/t4_mpi.sbatch
sbatch $SB_PART --nodelist=$N4 --nodes=4 --ntasks=64 --ntasks-per-node=16 --overcommit scripts/t4_mpi.sbatch
