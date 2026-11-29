#!/bin/bash
# Segunda serie: a mesma da submeter_todos.sh (mesmos nos, grafo, limiar e
# repeticoes), mas com a divisao por arestas. Saidas em results/arestas/.
# A versao sequencial NAO roda de novo: o T1 e o mesmo; as saidas dela e o
# vetor de referencia sao copiados de results/ para a analise ficar completa.
#   bash scripts/submeter_arestas.sh
#   (depois)  python3 scripts/analisar.py results/arestas relatorio/fig-arestas
cd "$(dirname "$0")/.."
RES=results/arestas
mkdir -p $RES
if ! ls results/seq-*.out >/dev/null 2>&1; then
  echo "Falta a serie original (results/seq-*.out): rode antes scripts/submeter_todos.sh"
  exit 1
fi
source scripts/ambiente.sh
source scripts/nos.sh
confere_nos
cp results/seq-*.out $RES/
cp results/ranks-seq.bin $RES/ 2>/dev/null || echo "AVISO: sem results/ranks-seq.bin (a comparacao vertice a vertice fica de fora)"
cp scripts/escolha.sh $RES/escolha.sh 2>/dev/null
N1=$(lista_nos 1); N2=$(lista_nos 2); N4=$(lista_nos 4)
echo "Divisao por arestas, GRAFO=$GRAFO LIMIAR=$LIMIAR"
REG=$RES/submissao-$(date +%Y%m%d-%H%M%S).txt
{
  echo "# submissao (divisao por arestas) $(date '+%F %T') por $USER; commit $(git rev-parse --short HEAD 2>/dev/null || echo '?')"
  echo "# NOS=$(lista_nos 4) PARTICAO=${PARTICAO:-padrao} GRAFO=$GRAFO LIMIAR=$LIMIAR REPS=$REPS VERIFICACOES=$VERIFICACOES"
} > "$REG"
sub() { local id; id=$(sbatch --parsable "$@") && echo "$id  sbatch $*" | tee -a "$REG"; }
mpi() {  # mpi P nos opcoes...
  local P=$1 nl=$2; shift 2
  local PP; PP=$(printf "P%02d" "$P")
  sub $SB_PART --nodelist="$nl" --job-name="t4-arestas-$PP" \
      --output="$RES/mpi-$PP-%j.out" --ntasks="$P" "$@" scripts/t4_mpi_arestas.sbatch
}
mpi 1  $N1 --nodes=1
mpi 2  $N1 --nodes=1
mpi 4  $N1 --nodes=1
mpi 8  $N1 --nodes=1
mpi 16 $N2 --nodes=2 --ntasks-per-node=8
mpi 32 $N4 --nodes=4 --ntasks-per-node=8
mpi 64 $N4 --nodes=4 --ntasks-per-node=16 --overcommit
echo "registro: $REG"
