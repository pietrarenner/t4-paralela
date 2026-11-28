
# Configuracao comum dos scripts. EDITE AS 3 LINHAS MARCADAS COM <<<.

# Modulo de MPI do Atlantica (veja "module avail"; ex.: openmpi/4.1.5).
# Deixe vazio se mpicc e mpirun ja estiverem no PATH.
MODULO_MPI=${MODULO_MPI:-}                                            # <<<
[ -n "$MODULO_MPI" ] && module load $MODULO_MPI

# Particao do Slurm (veja "sinfo"); vazio = particao padrao.
PARTICAO=${PARTICAO:-}                                                # <<<

# Nos fixos para TODAS as medicoes (4 nos, nesta ordem). A calibracao, a versao
# sequencial e P = 1..8 usam o 1o; P = 16 usa os 2 primeiros; P = 32 e 64, os 4.
# Veja os nomes com:  sinfo -N -o "%N %P %c %T"   (escolha 4 nos iguais e livres)
# Ex.: NOS="atl01,atl02,atl03,atl04"  (ou a forma compacta do Slurm: "atl[01-04]")
NOS=${NOS:-atlantica12,atlantica13,atlantica14,atlantica15}                                                          # <<<

# GRAFO e LIMIAR: NAO EDITE. Quem escolhe e a calibracao (calibrar.sh), que
# grava scripts/escolha.sh; esse arquivo e lido aqui e tem prioridade.
# LIMIAR e o criterio de parada do PageRank: para quando a maior variacao de
# um rank entre duas iteracoes, max |p_t1 - p_t0|, fica abaixo dele.
[ -f scripts/escolha.sh ] && source scripts/escolha.sh
# Valores abaixo: so usados se a calibracao ainda nao rodou.
GRAFO=${GRAFO:-data/soc-LiveJournal1.txt}
LIMIAR=${LIMIAR:-1e-12}

# Repeticoes de cada medicao (os graficos usam a mediana): a versao
# sequencial e cada P rodam REPS vezes.
REPS=${REPS:-10}
# Coletiva da verificacao da parada: "allreduce" (um unico MPI_Allreduce, a
# usada no trabalho). Opcional: "allreduce bcast" roda tambem a versao com
# P broadcasts, so para comparar o custo (dobra o tempo de cada job MPI).
VERIFICACOES=${VERIFICACOES:-allreduce}
