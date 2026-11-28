/*
 * pagerank_seq.c - PageRank sequencial (iteracao de potencia).
 *
 * Baseado em pagerank_serial.c de Nikos Katirtzis (2014),
 *   https://github.com/nikos912000/parallel-pagerank
 * que por sua vez segue a implementacao em MATLAB de Cleve Moler.
 *
 * Mantido do original: o modelo (fator d, teletransporte uniforme E = 1/N,
 * massa dos vertices sem saida espalhada para todos), o criterio de parada
 * (maior variacao |p_t1 - p_t0| menor que o limiar) e os argumentos.
 * Mudancas: formulacao "pull" sobre a transposta em CSR (mesma conta que a
 * versao MPI faz, na mesma ordem), cronometragem separada do que a versao
 * paralela divide entre processos e do que nao divide (fracao sequencial s
 * para a lei de Amdahl), e impressao de um resumo verificavel do resultado.
 *
 * Uso: mpirun -np 1 ./pagerank_seq grafo.txt [limiar] [d] [max_iter] [ranks.bin]
 * (ranks.bin: grava o vetor final, N doubles, para comparar com a versao MPI)
 */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <mpi.h>
#include "graph.h"
#include "soma_fixa.h"

/* Mesmo relogio da versao MPI (MPI_Wtime), para que T1 e a fracao s sejam
 * medidos exatamente como os tempos da versao paralela. O programa nao se
 * comunica: MPI_Init so e chamado para poder usar MPI_Wtime. */
static double wtime(void) { return MPI_Wtime(); }

int main(int argc, char **argv)
{
    MPI_Init(&argc, &argv);
    if (argc < 2) {
        fprintf(stderr, "uso: %s grafo.txt [limiar=1e-10] [d=0.85] [max_iter=1000] [ranks.bin]\n", argv[0]);
        MPI_Finalize();
        return 1;
    }
    double threshold = argc > 2 ? atof(argv[2]) : 1e-10;
    double d         = argc > 3 ? atof(argv[3]) : 0.85;
    int    max_iter  = argc > 4 ? atoi(argv[4]) : 1000;
    const char *saida = argc > 5 ? argv[5] : NULL;

    double t_load = wtime();
    Graph g;
    if (graph_read(argv[1], &g)) return 1;
    t_load = wtime() - t_load;
    int n = g.n;
    printf("Grafo: %d vertices, %ld arestas (leitura %.2f s)\n", n, g.m, t_load);

    double t_start = wtime(), t_seq = 0, t_par = 0, t0;

    /* ---- inicializacao (parte sequencial) ---- */
    t0 = wtime();
    double *p   = xmalloc(n * sizeof(double));  /* p_t0 / p_t1 do vertice      */
    double *x   = xmalloc(n * sizeof(double));  /* contribuicao p[u]/outdeg[u] */
    double *xn  = xmalloc(n * sizeof(double));  /* contribuicao da proxima it. */
    long long dfix = 0;                         /* massa sem saida (ponto fixo) */
    for (int v = 0; v < n; v++) {
        p[v] = 1.0 / n;
        x[v] = g.outdeg[v] ? p[v] / g.outdeg[v] : 0.0;
        if (!g.outdeg[v]) dfix += fixo(p[v], ESCALA_RANK);
    }
    double dsum = real(dfix, ESCALA_RANK);
    const double tele = (1.0 - d) / n;
    t_seq += wtime() - t0;

    int iterations = 0;
    double max_error;
    while (1) {
        /* ---- calculo (o que a versao MPI divide em blocos de vertices) ---- */
        t0 = wtime();
        max_error = 0;
        long long dnew = 0;
        double base = d * dsum / n + tele;
        for (int v = 0; v < n; v++) {
            double s = 0;
            for (long e = g.row[v]; e < g.row[v + 1]; e++) s += x[g.col[e]];
            double pn = d * s + base;
            double err = fabs(pn - p[v]);
            if (err > max_error) max_error = err;
            p[v] = pn;
            if (g.outdeg[v]) xn[v] = pn / g.outdeg[v];
            else { xn[v] = 0.0; dnew += fixo(pn, ESCALA_RANK); }
        }
        iterations++;
        t_par += wtime() - t0;

        /* ---- parada e troca (na versao MPI: Allreduce e Allgatherv) ---- */
        t0 = wtime();
        if (max_error < threshold || iterations >= max_iter) { t_seq += wtime() - t0; break; }
        double *tmp = x; x = xn; xn = tmp;
        dsum = real(dnew, ESCALA_RANK);
        t_seq += wtime() - t0;
    }

    /* ---- resumo do resultado (parte sequencial) ---- */
    t0 = wtime();
    /* checksum ponderado: muda se qualquer rank mudar ou trocar de vertice */
    long long sfix = 0, cfix = 0;
    double best = -1; int top = 0;
    for (int v = 0; v < n; v++) {
        sfix += fixo(p[v], ESCALA_RANK);
        cfix += fixo(p[v] * peso(v), ESCALA_CHK);
        if (p[v] > best) { best = p[v]; top = v; }
    }
    double sum = real(sfix, ESCALA_RANK), chk = real(cfix, ESCALA_CHK);
    t_seq += wtime() - t0;
    double total = wtime() - t_start;

    char no[MPI_MAX_PROCESSOR_NAME] = "";
    int len_no;
    MPI_Get_processor_name(no, &len_no);
    printf("No: %s\n", no);
    printf("Iteracoes: %d\n", iterations);
    printf("Residuo final (max |dp|): %.6e\n", max_error);
    printf("Soma dos ranks: %.12f\n", sum);
    printf("Maior rank: vertice %d = %.12e\n", top, best);
    printf("Checksum ponderado: %.15e (inteiro %lld)\n", chk, cfix);
    printf("Tempo total: %.6f s (calculo %.6f s, resto %.6f s)\n", total, t_par, t_seq);
    printf("Tempo por iteracao: %.6f s\n", t_par / iterations);
    printf("Fracao sequencial s = %.6f\n", t_seq / total);
    printf("RESULT version=seq P=1 n=%d m=%ld limiar=%.3e iters=%d resid=%.6e sum=%.12f chk=%.15e chkint=%lld top=%d topval=%.12e "
           "total=%.6f comp=%.6f seqpart=%.6f s=%.6f load=%.3f maxit=%d nnos=1 nos=%s:1\n",
           n, g.m, threshold, iterations, max_error, sum, chk, cfix, top, best, total, t_par, t_seq, t_seq / total, t_load, max_iter, no);

    /* vetor final para a comparacao com a versao MPI (fora da medicao) */
    if (saida) {
        FILE *fo = fopen(saida, "wb");
        if (!fo || fwrite(p, sizeof(double), n, fo) != (size_t)n) fprintf(stderr, "erro gravando %s\n", saida);
        if (fo) fclose(fo);
    }

    free(p); free(x); free(xn); graph_free(&g);
    MPI_Finalize();
    return 0;
}
