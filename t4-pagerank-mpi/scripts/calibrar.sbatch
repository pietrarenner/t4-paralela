#!/bin/bash
#SBATCH --job-name=t4-pr-calib
#SBATCH --nodes=1
#SBATCH --ntasks=1
#SBATCH --exclusive
#SBATCH --time=02:00:00
#SBATCH --output=results/calibracao/calibracao-%j.out
# Escolhe o tamanho do problema para que a versao SEQUENCIAL leve entre
# ALVO_MIN e ALVO_MAX segundos (padrao 30 a 60 s) no no do Atlantica.
# Grava a escolha em scripts/escolha.sh, que os outros scripts leem.
#
#   bash scripts/calibrar.sh   (submete este job no 1o no de NOS; antes de submeter_todos.sh)
#
# 1) Grafo real (GRAFO_REAL, padrao data/soc-LiveJournal1.txt), se existir:
#    aperta o limiar de 1e-10 ate 1e-15. Nao passa de 1e-15: abaixo disso a
#    variacao ja esta no nivel do arredondamento (ranks ~ 1e-7) e o numero de
#    iteracoes deixa de depender so dos dados.
# 2) Se nenhum limiar cair na faixa: grafo sintetico (grau medio 16, limiar
#    1e-12), ajustando N proporcionalmente ao tempo medido ate cair na faixa.
cd "${SLURM_SUBMIT_DIR:-$(dirname "$0")/..}"
source scripts/ambiente.sh
ALVO_MIN=${ALVO_MIN:-30}
ALVO_MAX=${ALVO_MAX:-60}
GRAFO_REAL=${GRAFO_REAL:-data/soc-LiveJournal1.txt}
LIMIARES=${LIMIARES:-"1e-10 1e-11 1e-12 1e-13 1e-14 1e-15"}
N_SINT=${N_SINT:-4000000}
GRAU_SINT=${GRAU_SINT:-16}
LIMIAR_SINT=${LIMIAR_SINT:-1e-12}
make -s pagerank_seq gen_graph

echo "# $(date) $(hostname) alvo: ${ALVO_MIN}..${ALVO_MAX} s (versao sequencial)"
echo "# nos do job: $(scontrol show hostnames "$SLURM_JOB_NODELIST" 2>/dev/null | paste -sd, -) (exclusivo)"
echo "# cpu: $(lscpu | sed -n 's/^Model name: *//p'); $(lscpu | sed -n 's/^Core(s) per socket: *//p') nucleos/soquete, $(lscpu | sed -n 's/^Socket(s): *//p') soquete(s), $(lscpu | sed -n 's/^Thread(s) per core: *//p') threads/nucleo"

campo() { sed -n "s/.* $1=\([^ ]*\).*/\1/p" <<<"$2"; }
dentro() { awk -v t="$1" -v a="$ALVO_MIN" -v b="$ALVO_MAX" 'BEGIN{exit !(t>=a && t<=b)}'; }
acima()  { awk -v t="$1" -v b="$ALVO_MAX" 'BEGIN{exit !(t>b)}'; }

# roda a versao sequencial; em $R fica a linha RESULT
roda() {
  # a 1a execucao num grafo novo grava o cache .csr; nao afeta o tempo medido
  R=$(mpirun -np 1 --bind-to core ./pagerank_seq "$1" "$2" | grep '^RESULT')
  [ -n "$R" ] || { echo "ERRO: pagerank_seq falhou em $1" >&2; exit 1; }
  T=$(campo total "$R"); IT=$(campo iters "$R"); MAXIT=$(campo maxit "$R")
  printf "%-32s limiar=%-6s iteracoes=%-4s total=%8.2f s  por iteracao=%.4f s\n" \
         "$1" "$2" "$IT" "$T" "$(awk -v t="$(campo comp "$R")" -v i="$IT" 'BEGIN{print t/i}')"
}

escolhe() {
  cat > scripts/escolha.sh <<EOS
# Gerado por scripts/calibrar.sbatch em $(date) no no $(hostname):
# versao sequencial levou $T s em $IT iteracoes (alvo ${ALVO_MIN}..${ALVO_MAX} s).
GRAFO=\${GRAFO:-$1}
LIMIAR=\${LIMIAR:-$2}
EOS
  echo "ESCOLHA: GRAFO=$1 LIMIAR=$2 (T1 = $T s, $IT iteracoes) -> scripts/escolha.sh"
  exit 0
}

# ---- 1) grafo real, variando o limiar ----
if [ -f "$GRAFO_REAL" ]; then
  for t in $LIMIARES; do
    roda "$GRAFO_REAL" "$t"
    [ "$IT" = "$MAXIT" ] && { echo "  atingiu max_iter: parada nao convergiu"; break; }
    dentro "$T" && escolhe "$GRAFO_REAL" "$t"
    acima "$T" && { echo "  passou de ${ALVO_MAX} s"; break; }
  done
  echo "nenhum limiar do grafo real caiu na faixa; tentando o grafo sintetico"
fi

# ---- 2) grafo sintetico, variando N ----
N=$N_SINT
for tentativa in 1 2 3 4 5; do
  G=data/sintetico-$((N / 1000000))M-g$GRAU_SINT.txt
  [ -f "$G" ] || { echo "gerando $G (N=$N, grau medio $GRAU_SINT)"; ./gen_graph "$N" "$GRAU_SINT" 42 > "$G"; }
  roda "$G" "$LIMIAR_SINT"
  dentro "$T" && escolhe "$G" "$LIMIAR_SINT"
  # tempo ~ proporcional a N: mira o meio da faixa, arredonda para milhoes
  N=$(awk -v n="$N" -v t="$T" -v a="$ALVO_MIN" -v b="$ALVO_MAX" \
        'BEGIN{x=n*(a+b)/2/t; x=int(x/1e6+0.5)*1e6; if(x<1e6)x=1e6; printf "%d", x}')
  echo "  proximo N = $N"
done
echo "ERRO: nao foi possivel cair na faixa; ajuste N_SINT/GRAU_SINT ou ALVO_MIN/ALVO_MAX" >&2
exit 1
