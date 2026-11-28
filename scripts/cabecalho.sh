# Cabecalho de cada saida do Slurm: tudo o que identifica a medicao
# (job, nos, CPU, MPI, compilador, versao do codigo, problema e opcoes).
echo "# job $SLURM_JOB_ID ($SLURM_JOB_NAME) inicio $(date '+%F %T')"
echo "# slurm: nos=$SLURM_NNODES tarefas=$SLURM_NTASKS por_no=${SLURM_NTASKS_PER_NODE:-?} particao=${SLURM_JOB_PARTITION:-?} exclusivo=sim"
echo "# nos do job: $(scontrol show hostnames "$SLURM_JOB_NODELIST" 2>/dev/null | paste -sd, -)"
echo "# cpu: $(lscpu | sed -n 's/^Model name: *//p'); $(lscpu | sed -n 's/^Core(s) per socket: *//p') nucleos/soquete, $(lscpu | sed -n 's/^Socket(s): *//p') soquete(s), $(lscpu | sed -n 's/^Thread(s) per core: *//p') threads/nucleo"
echo "# mpi: $(mpirun --version 2>&1 | head -1)"
echo "# compilador: $(mpicc --version 2>&1 | head -1)"
echo "# codigo: commit $(git rev-parse --short HEAD 2>/dev/null || echo '?')$(git diff --quiet HEAD -- src 2>/dev/null || echo ' (src com alteracoes nao commitadas)')"
echo "# problema: grafo=$GRAFO limiar=$LIMIAR reps=$REPS"
