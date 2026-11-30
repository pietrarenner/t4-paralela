#!/bin/bash
# Segunda serie: a mesma da submeter_todos.sh (mesmos nos, grafo, limiar e
# repeticoes), mas com a divisao por arestas. Saidas em results/arestas/.
# A versao sequencial NAO roda de novo: o T1 e o mesmo; as saidas dela e o
# vetor de referencia sao copiados de results/ para a analise ficar completa.
#   bash scripts/submeter_arestas.sh
#   (depois)  python3 scripts/analisar.py results/arestas relatorio/fig-arestas
cd "$(dirname "$0")/.."
# Sem TROCA e sem argumentos: mesmo diretorio e serie do roteiro original.
set -e
case "${TROCA:-}" in
  ""|completa|seletiva|por-no) ;;
  *) echo "TROCA deve ser completa, seletiva ou por-no" >&2; exit 2 ;;
esac
if (( $# == 0 )); then set -- 1 2 4 8 16 32 64; fi
for P in "$@"; do
  case "$P" in
    1|2|4|8|16|32|64) ;;
    *) echo "P invalido: $P" >&2; exit 2 ;;
  esac
done
RES="results/arestas${TROCA:+-$TROCA}"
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
if [[ -f scripts/escolha.sh ]]; then cp scripts/escolha.sh "$RES/escolha.sh"; fi
N1=$(lista_nos 1); N2=$(lista_nos 2); N4=$(lista_nos 4)
echo "Divisao por arestas, GRAFO=$GRAFO LIMIAR=$LIMIAR"
REG=$(mktemp "$RES/submissao-$(date +%Y%m%d-%H%M%S)-XXXXXX.txt")
{
  echo "# submissao (divisao por arestas) $(date '+%F %T') por $USER; commit $(git rev-parse --short HEAD 2>/dev/null || echo '?')"
  echo "# NOS=$(lista_nos 4) PARTICAO=${PARTICAO:-padrao} TROCA=${TROCA:-completa} GRAFO=$GRAFO LIMIAR=$LIMIAR REPS=$REPS VERIFICACOES=$VERIFICACOES"
} > "$REG"
sub() { local id; id=$(sbatch --parsable "$@") && echo "$id  sbatch $*" | tee -a "$REG"; }
mpi() {  # mpi P nos opcoes...
  local P=$1 nl=$2; shift 2
  local PP; PP=$(printf "P%02d" "$P")
  sub $SB_PART --nodelist="$nl" --job-name="t4-arestas-$PP" \
      --output="$RES/mpi-$PP-%j.out" --ntasks="$P" "$@" scripts/t4_mpi_arestas.sbatch
}
for P in "$@"; do
  case "$P" in
    1|2|4|8) mpi "$P" "$N1" --nodes=1 ;;
    16) mpi "$P" "$N2" --nodes=2 --ntasks-per-node=8 ;;
    32) mpi "$P" "$N4" --nodes=4 --ntasks-per-node=8 ;;
    64) mpi "$P" "$N4" --nodes=4 --ntasks-per-node=16 --overcommit ;;
  esac
done
echo "registro: $REG"
