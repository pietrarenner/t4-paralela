#!/bin/bash
# Compila e baixa o grafo (rodar uma vez, no no de login).
#   bash scripts/preparar.sh            -> soc-LiveJournal1 (4,8 M vertices, 69 M arestas)
#   bash scripts/preparar.sh web-Google -> web-Google (0,9 M vertices, 5,1 M arestas)
#   bash scripts/preparar.sh sintetico  -> grafo sintetico de 4 M vertices (sem internet)
set -e
cd "$(dirname "$0")/.."
source scripts/ambiente.sh
make
mkdir -p data results
case "${1:-soc-LiveJournal1}" in
  sintetico)
    ./gen_graph 4000000 16 42 > data/sintetico-4M.txt
    echo "gerado: data/sintetico-4M.txt" ;;
  *)
    nome=${1:-soc-LiveJournal1}
    if [ ! -f data/$nome.txt ]; then
      if wget -q -O data/$nome.txt.gz https://snap.stanford.edu/data/$nome.txt.gz \
         && gunzip -f data/$nome.txt.gz; then
        echo "grafo baixado: data/$nome.txt"
      else
        rm -f data/$nome.txt.gz data/$nome.txt
        echo "AVISO: nao foi possivel baixar $nome (sem internet?)."
        echo "       Tudo bem: a calibracao vai usar um grafo sintetico."
      fi
    else
      echo "grafo ja existe: data/$nome.txt"
    fi ;;
esac
