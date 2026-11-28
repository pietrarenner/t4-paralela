# Funcoes para fixar os nos (usado por submeter_todos.sh e calibrar.sh).
# Opcao de particao para o sbatch (vazia se PARTICAO nao foi definida)
SB_PART=${PARTICAO:+--partition=$PARTICAO}
# lista_nos K -> os K primeiros nos de $NOS, separados por virgula
lista_nos() {
  local todos
  todos=$(scontrol show hostnames "$NOS" 2>/dev/null | paste -sd, -)
  [ -n "$todos" ] || todos=$NOS
  echo "$todos" | tr ',' '\n' | head -n "$1" | paste -sd, -
}

confere_nos() {
  if [ -z "$NOS" ]; then
    echo "Defina NOS em scripts/ambiente.sh (4 nos), para todas as medicoes usarem"
    echo "sempre os mesmos nos. Nos disponiveis:"
    sinfo -N -o "%N %P %c %T" 2>/dev/null | head -40
    exit 1
  fi
  local n
  n=$(lista_nos 99 | tr ',' '\n' | grep -c .)
  if [ "$n" -lt 4 ]; then echo "NOS precisa ter 4 nos (tem $n: $NOS)"; exit 1; fi
  echo "Nos fixos: $(lista_nos 4)"
}
