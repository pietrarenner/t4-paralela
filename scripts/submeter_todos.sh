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
# registro da submissao: quando, o que e com quais job ids
REG=results/submissao-$(date +%Y%m%d-%H%M%S).txt
{
  echo "# submissao $(date '+%F %T') por $USER; commit $(git rev-parse --short HEAD 2>/dev/null || echo '?')"
  echo "# NOS=$(lista_nos 4) PARTICAO=${PARTICAO:-padrao} GRAFO=$GRAFO LIMIAR=$LIMIAR REPS=$REPS VERIFICACOES=$VERIFICACOES"
  echo "# escolha.sh:"; sed 's/^/#   /' scripts/escolha.sh 2>/dev/null
} > "$REG"
cp scripts/escolha.sh results/escolha.sh 2>/dev/null
sub() { local id; id=$(sbatch --parsable "$@") && echo "$id  sbatch $*" | tee -a "$REG"; }
# P com 2 digitos no nome (P01..P64) para os arquivos ficarem em ordem
mpi() {  # mpi P nos opcoes...
  local P=$1 nl=$2; shift 2
  local PP; PP=$(printf "P%02d" "$P")
  sub $SB_PART --nodelist="$nl" --job-name="t4-mpi-$PP" \
      --output="results/mpi-$PP-%j.out" --ntasks="$P" "$@" scripts/t4_mpi.sbatch
}
sub $SB_PART --nodelist=$N1 --job-name=t4-seq --output="results/seq-P01-%j.out" scripts/t4_seq.sbatch
mpi 1  $N1 --nodes=1
mpi 2  $N1 --nodes=1
mpi 4  $N1 --nodes=1
mpi 8  $N1 --nodes=1
mpi 16 $N2 --nodes=2 --ntasks-per-node=8
mpi 32 $N4 --nodes=4 --ntasks-per-node=8
mpi 64 $N4 --nodes=4 --ntasks-per-node=16 --overcommit
echo "registro: $REG"
