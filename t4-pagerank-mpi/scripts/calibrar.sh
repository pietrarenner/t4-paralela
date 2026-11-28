#!/bin/bash
# Submete a calibracao no 1o no de $NOS (o mesmo da versao sequencial).
cd "$(dirname "$0")/.."
mkdir -p results/calibracao
source scripts/ambiente.sh
source scripts/nos.sh
confere_nos
sbatch $SB_PART --nodelist="$(lista_nos 1)" scripts/calibrar.sbatch
