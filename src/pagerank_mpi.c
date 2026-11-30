/*
 * pagerank_mpi.c - PageRank com MPI no modelo de fases paralelas.
 *
 * Baseado em pagerank_serial.c de Nikos Katirtzis (2014),
 *   https://github.com/nikos912000/parallel-pagerank
 * (o mesmo modelo e criterio de parada da versao sequencial pagerank_seq.c).
 *
 * Distribuicao: cada processo e dono de um bloco contiguo de vertices
 * [lo, hi) e guarda so as arestas que CHEGAM nesses vertices (linhas da
 * transposta em CSR). Para calcular o novo rank dos seus vertices ele precisa
 * da contribuicao x[u] = p[u]/outdeg[u] de TODOS os vertices u, por isso a
 * troca e "com todos".
 *
 * Cada iteracao tem as tres fases:
 *   1. calculo local : novo p[v] dos vertices do bloco, maior variacao local,
 *                      massa local dos vertices sem saida e x[v] do bloco;
 *   2. verificacao   : MPI_Allreduce(MAX) da maior variacao (ou, com -v bcast,
 *                      P broadcasts, um por processo); todos param juntos
 *                      quando a maior variacao global < limiar;
 *   3. troca         : MPI_Allgatherv das contribuicoes x do bloco (vetor
 *                      completo em todos) e MPI_Allreduce(SUM) da massa sem
 *                      saida, em ponto fixo (soma_fixa.h) para dar o mesmo
 *                      resultado, bit a bit, que a versao sequencial.
 *
 * Uso: mpirun -np P ./pagerank_mpi grafo.txt [-t limiar] [-d fator]
 *        [-i max_iter] [-v allreduce|bcast] [-b nos|arestas] [-x completa|seletiva|por-no] [-o ranks.bin]
 * (-o: o processo 0 junta e grava o vetor final, para comparar com a versao
 *  sequencial; feito depois da medicao)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <unistd.h>
#include <mpi.h>
#include "graph.h"
#include "soma_fixa.h"
#include "troca.h"

enum { VERIF_ALLREDUCE, VERIF_BCAST };

/* fronteiras dos blocos: lo[r] = primeiro vertice do processo r */
static void partition(const Graph *g, int P, int by_edges, int *lo)
{
    lo[0] = 0; lo[P] = g->n;
    if (!by_edges) {                       /* N/P vertices por processo   */
        for (int r = 1; r < P; r++) lo[r] = (int)((long)g->n * r / P);
        return;
    }
    /* ~ (N + M)/P de trabalho por processo (vertices + arestas) */
    double total = (double)g->n + g->m;
    int v = 0;
    for (int r = 1; r < P; r++) {
        double alvo = total * r / P;
        while (v < g->n && (double)v + g->row[v] < alvo) v++;
        lo[r] = v;
    }
}

int main(int argc, char **argv)
{
    MPI_Init(&argc, &argv);
    int rank, P;
    MPI_Comm_rank(MPI_COMM_WORLD, &rank);
    MPI_Comm_size(MPI_COMM_WORLD, &P);

    double threshold = 1e-10, d = 0.85;
    int max_iter = 1000, verif = VERIF_ALLREDUCE, by_edges = 0, opt;
    const char *saida = NULL;
    Troca troca = {.modo = COMPLETA};
    while ((opt = getopt(argc, argv, "t:d:i:v:b:o:x:")) != -1) {
        switch (opt) {
        case 't': threshold = atof(optarg); break;
        case 'd': d = atof(optarg); break;
        case 'i': max_iter = atoi(optarg); break;
        case 'v': verif = strcmp(optarg, "bcast") ? VERIF_ALLREDUCE : VERIF_BCAST; break;
        case 'b': by_edges = optarg[0] == 'a' || optarg[0] == 'e'; break;
        case 'x':
                if (!strcmp(optarg, "completa")) troca.modo = COMPLETA;
                else if (!strcmp(optarg, "seletiva")) troca.modo = SELETIVA;
                else if (!strcmp(optarg, "por-no")) troca.modo = POR_NO;
                else {
                    if (!rank) fprintf(stderr, "troca invalida: %s (completa, seletiva ou por-no)\n", optarg);
                    MPI_Abort(MPI_COMM_WORLD, 1);
                }
                break;
            case 'o': saida = optarg; break;
        default:
            if (!rank) fprintf(stderr, "uso: %s grafo.txt [-t limiar] [-d fator] "
                               "[-i max_iter] [-v allreduce|bcast] [-b nos|arestas] [-x completa|seletiva|por-no] [-o ranks.bin]\n", argv[0]);
            MPI_Abort(MPI_COMM_WORLD, 1);
        }
    }
    if (optind >= argc) {
        if (!rank) fprintf(stderr, "falta o arquivo do grafo\n");
        MPI_Abort(MPI_COMM_WORLD, 1);
    }

    /* ------------------------------------------------------------------
     * Leitura e distribuicao (fora da medicao, como no codigo original):
     * o processo 0 le o arquivo e envia a cada processo o seu bloco.
     * ------------------------------------------------------------------ */
    double t_load = MPI_Wtime();
    Graph g = {0};
    int *lo = xmalloc((P + 1) * sizeof(int));
    int n;
    if (rank == 0) {
        if (graph_read(argv[optind], &g)) MPI_Abort(MPI_COMM_WORLD, 1);
        partition(&g, P, by_edges, lo);
    }
    MPI_Bcast(&g.n, 1, MPI_INT, 0, MPI_COMM_WORLD);
    MPI_Bcast(&g.m, 1, MPI_LONG, 0, MPI_COMM_WORLD);
    MPI_Bcast(lo, P + 1, MPI_INT, 0, MPI_COMM_WORLD);
    n = g.n;
    const int my_lo = lo[rank], my_n = lo[rank + 1] - lo[rank];

    long *row = xmalloc((my_n + 1) * sizeof(long));   /* CSR local, base 0 */
    int  *deg = xmalloc(my_n * sizeof(int));          /* outdeg do bloco   */
    int  *col = NULL;
    long  my_m;
    if (rank == 0) {
        for (int r = P - 1; r >= 0; r--) {
            int a = lo[r], cnt = lo[r + 1] - lo[r];
            long e0 = g.row[a], e1 = g.row[a + cnt], ne = e1 - e0;
            long *rr = xmalloc((cnt + 1) * sizeof(long));
            for (int i = 0; i <= cnt; i++) rr[i] = g.row[a + i] - e0;
            if (r == 0) {
                memcpy(row, rr, (cnt + 1) * sizeof(long));
                memcpy(deg, g.outdeg + a, cnt * sizeof(int));
                my_m = ne;
                col = xmalloc(ne * sizeof(int));
                memcpy(col, g.col + e0, ne * sizeof(int));
            } else {
                MPI_Send(rr, cnt + 1, MPI_LONG, r, 0, MPI_COMM_WORLD);
                MPI_Send(g.outdeg + a, cnt, MPI_INT, r, 1, MPI_COMM_WORLD);
                /* arestas em pedacos de ate 2^30 (contagem do MPI e int) */
                for (long off = 0; off < ne; off += 1L << 30) {
                    long c = ne - off < (1L << 30) ? ne - off : (1L << 30);
                    MPI_Send(g.col + e0 + off, (int)c, MPI_INT, r, 2, MPI_COMM_WORLD);
                }
            }
            free(rr);
        }
        graph_free(&g);
    } else {
        MPI_Recv(row, my_n + 1, MPI_LONG, 0, 0, MPI_COMM_WORLD, MPI_STATUS_IGNORE);
        MPI_Recv(deg, my_n, MPI_INT, 0, 1, MPI_COMM_WORLD, MPI_STATUS_IGNORE);
        my_m = row[my_n];
        col = xmalloc(my_m * sizeof(int));
        for (long off = 0; off < my_m; off += 1L << 30) {
            long c = my_m - off < (1L << 30) ? my_m - off : (1L << 30);
            MPI_Recv(col + off, (int)c, MPI_INT, 0, 2, MPI_COMM_WORLD, MPI_STATUS_IGNORE);
        }
    }
    MPI_Barrier(MPI_COMM_WORLD);
    t_load = MPI_Wtime() - t_load;

    /* contagens e deslocamentos do Allgatherv */
    int *counts = xmalloc(P * sizeof(int)), *displs = xmalloc(P * sizeof(int));
    for (int r = 0; r < P; r++) { counts[r] = lo[r + 1] - lo[r]; displs[r] = lo[r]; }

    /* ------------------------------------------------------------------
     * Inicializacao: p = 1/N, x = p/outdeg, massa sem saida
     * ------------------------------------------------------------------ */
    MPI_Barrier(MPI_COMM_WORLD);
    double t_start = MPI_Wtime();
    double *p  = xmalloc(my_n * sizeof(double));   /* ranks do bloco          */
    double *xl = xmalloc(my_n * sizeof(double));   /* contribuicoes do bloco  */
    unsigned char *usado = marcar_remotos(n, col, my_m, my_lo, lo[rank+1], &troca.remotos);
    if (troca.modo == SELETIVA)
        preparar_seletiva(&troca, P, rank, lo, col, my_m, usado);
    else if (troca.modo == POR_NO)
        preparar_por_no(&troca, P, rank, lo, col, my_m);
    else
        troca.x = xmalloc((size_t)n * sizeof(double));
    free(usado);
    const double *x = troca.x;
    long long dl = 0, dfix;                        /* massa sem saida (ponto fixo) */
    for (int i = 0; i < my_n; i++) {
        p[i] = 1.0 / n;
        xl[i] = deg[i] ? p[i] / deg[i] : 0.0;
        if (!deg[i]) dl += fixo(p[i], ESCALA_RANK);
    }
    trocar_contribuicoes(&troca, xl, my_n, counts, displs);
    MPI_Allreduce(&dl, &dfix, 1, MPI_LONG_LONG, MPI_SUM, MPI_COMM_WORLD);
    double dsum = real(dfix, ESCALA_RANK);
    const double tele = (1.0 - d) / n;
    double t_init = MPI_Wtime() - t_start;

    double t_comp = 0, t_verif = 0, t_exch = 0, t0;
    double *errs = verif == VERIF_BCAST ? xmalloc(P * sizeof(double)) : NULL;
    double t_vetor = 0, t_massa = 0;
    int iterations = 0;
    double max_error, gerr;

    while (1) {
        /* ---------- fase 1: calculo local ---------- */
        t0 = MPI_Wtime();
        max_error = 0; dl = 0;
        double base = d * dsum / n + tele;
        for (int i = 0; i < my_n; i++) {
            double s = 0;
            for (long e = row[i]; e < row[i + 1]; e++) s += x[col[e]];
            double pn = d * s + base;
            double err = fabs(pn - p[i]);
            if (err > max_error) max_error = err;
            p[i] = pn;
            if (deg[i]) xl[i] = pn / deg[i];
            else { xl[i] = 0.0; dl += fixo(pn, ESCALA_RANK); }
        }
        iterations++;
        t_comp += MPI_Wtime() - t0;

        /* ---------- fase 2: verificacao da parada (todos juntos) ---------- */
        t0 = MPI_Wtime();
        if (verif == VERIF_ALLREDUCE) {
            MPI_Allreduce(&max_error, &gerr, 1, MPI_DOUBLE, MPI_MAX, MPI_COMM_WORLD);
        } else {                               /* P broadcasts, um por processo */
            for (int r = 0; r < P; r++) {
                errs[r] = max_error;
                MPI_Bcast(&errs[r], 1, MPI_DOUBLE, r, MPI_COMM_WORLD);
            }
            gerr = 0;
            for (int r = 0; r < P; r++) if (errs[r] > gerr) gerr = errs[r];
        }
        int stop = gerr < threshold || iterations >= max_iter;
        t_verif += MPI_Wtime() - t0;
        if (stop) break;

        /* ---------- fase 3: troca com todos ---------- */
        t0 = MPI_Wtime();
        trocar_contribuicoes(&troca, xl, my_n, counts, displs);
        double apos_vetor = MPI_Wtime();
        MPI_Allreduce(&dl, &dfix, 1, MPI_LONG_LONG, MPI_SUM, MPI_COMM_WORLD);
        dsum = real(dfix, ESCALA_RANK);
        double fim_troca = MPI_Wtime();
        t_vetor += apos_vetor - t0;
        t_massa += fim_troca - apos_vetor;
        t_exch += fim_troca - t0;
    }

    /* ---- resumo do resultado: soma e maior rank (reducoes) ---- */
    t0 = MPI_Wtime();
    long long lsum[2] = { 0, 0 };       /* soma e checksum, em ponto fixo */
    struct { double val; int idx; } lbest = { -1.0, 0 }, gbest;
    for (int i = 0; i < my_n; i++) {
        lsum[0] += fixo(p[i], ESCALA_RANK);
        lsum[1] += fixo(p[i] * peso(my_lo + i), ESCALA_CHK);
        if (p[i] > lbest.val) { lbest.val = p[i]; lbest.idx = my_lo + i; }
    }
    long long gs[2];
    MPI_Reduce(lsum, gs, 2, MPI_LONG_LONG, MPI_SUM, 0, MPI_COMM_WORLD);
    double gsum = real(gs[0], ESCALA_RANK), gchk = real(gs[1], ESCALA_CHK);
    MPI_Reduce(&lbest, &gbest, 1, MPI_DOUBLE_INT, MPI_MAXLOC, 0, MPI_COMM_WORLD);
    double t_final = MPI_Wtime() - t0;
    double total = MPI_Wtime() - t_start, gtotal;
    MPI_Reduce(&total, &gtotal, 1, MPI_DOUBLE, MPI_MAX, 0, MPI_COMM_WORLD);

    /* ---- estatisticas por fase entre os processos: media, min, max ---- */
    double loc[5] = { t_comp, t_verif, t_exch, t_init, t_final }, smn[5], smx[5], ssum[5];
    MPI_Reduce(loc, ssum, 5, MPI_DOUBLE, MPI_SUM, 0, MPI_COMM_WORLD);
    MPI_Reduce(loc, smn, 5, MPI_DOUBLE, MPI_MIN, 0, MPI_COMM_WORLD);
    MPI_Reduce(loc, smx, 5, MPI_DOUBLE, MPI_MAX, 0, MPI_COMM_WORLD);
    double partes[2] = {t_vetor, t_massa}, soma_partes[2];
    MPI_Reduce(partes, soma_partes, 2, MPI_DOUBLE, MPI_SUM, 0, MPI_COMM_WORLD);
    int *remotos = rank == 0 ? xmalloc(P * sizeof(int)) : NULL;
    MPI_Gather(&troca.remotos, 1, MPI_INT, remotos, 1, MPI_INT, 0, MPI_COMM_WORLD);
    long mmin, mmax;
    MPI_Reduce(&my_m, &mmin, 1, MPI_LONG, MPI_MIN, 0, MPI_COMM_WORLD);
    MPI_Reduce(&my_m, &mmax, 1, MPI_LONG, MPI_MAX, 0, MPI_COMM_WORLD);

    /* em que nos rodou: nome de cada processo -> "no1:8,no2:8" (ordem de rank) */
    char meu_no[MPI_MAX_PROCESSOR_NAME] = "";
    int len_no;
    MPI_Get_processor_name(meu_no, &len_no);
    char *nomes = rank == 0 ? xmalloc((size_t)P * MPI_MAX_PROCESSOR_NAME) : NULL;
    MPI_Gather(meu_no, MPI_MAX_PROCESSOR_NAME, MPI_CHAR, nomes, MPI_MAX_PROCESSOR_NAME,
               MPI_CHAR, 0, MPI_COMM_WORLD);

    if (rank == 0) {
        char nos[4096] = "";
        int nnos = 0;
        for (int r = 0; r < P; r++) {
            const char *nm = nomes + (size_t)r * MPI_MAX_PROCESSOR_NAME;
            int visto = 0, cnt = 0;
            for (int q = 0; q < r; q++) if (!strcmp(nm, nomes + (size_t)q * MPI_MAX_PROCESSOR_NAME)) visto = 1;
            if (visto) continue;
            for (int q = r; q < P; q++) if (!strcmp(nm, nomes + (size_t)q * MPI_MAX_PROCESSOR_NAME)) cnt++;
            size_t l = strlen(nos);
            snprintf(nos + l, sizeof nos - l, "%s%s:%d", nnos ? "," : "", nm, cnt);
            nnos++;
        }
        printf("Nos: %d (%s)\n", nnos, nos);
        printf("Grafo: %d vertices, %ld arestas; P=%d; arestas por processo: %ld..%ld "
               "(leitura+distribuicao %.2f s)\n", n, g.m, P, mmin, mmax, t_load);
        long long total_remotos = 0;
        printf("Indices remotos distintos por processo (ordem dos ranks):");
        for (int r = 0; r < P; r++) {
            printf(" %d", remotos[r]);
            total_remotos += remotos[r];
        }
        printf("\n");
        printf("Iteracoes: %d\n", iterations);
        printf("Residuo final (max |dp|): %.6e\n", gerr);
        printf("Soma dos ranks: %.12f\n", gsum);
        printf("Maior rank: vertice %d = %.12e\n", gbest.idx, gbest.val);
        printf("Checksum ponderado: %.15e (inteiro %lld)\n", gchk, gs[1]);
        printf("Tempo total: %.6f s\n", gtotal);
        printf("  %-12s %10s %10s %10s\n", "fase", "media", "min", "max");
        const char *nome[5] = { "calculo", "verificacao", "troca", "inicio", "final" };
        for (int k = 0; k < 5; k++)
            printf("  %-12s %10.6f %10.6f %10.6f\n", nome[k], ssum[k] / P, smn[k], smx[k]);
        printf("RESULT version=mpi P=%d verif=%s part=%s n=%d m=%ld limiar=%.3e iters=%d resid=%.6e sum=%.12f chk=%.15e chkint=%lld top=%d "
               "topval=%.12e total=%.6f comp_avg=%.6f comp_min=%.6f comp_max=%.6f "
               "verif_avg=%.6f verif_min=%.6f verif_max=%.6f exch_avg=%.6f exch_min=%.6f "
               "exch_max=%.6f init_avg=%.6f final_avg=%.6f load=%.3f troca=%s vetor_avg=%.6f massa_avg=%.6f remotos_total=%lld nnos=%d nos=%s\n",
               P, verif == VERIF_BCAST ? "bcast" : "allreduce", by_edges ? "arestas" : "nos",
               n, g.m, threshold, iterations, gerr, gsum, gchk, gs[1], gbest.idx, gbest.val, gtotal,
               ssum[0] / P, smn[0], smx[0], ssum[1] / P, smn[1], smx[1],
               ssum[2] / P, smn[2], smx[2], ssum[3] / P, ssum[4] / P, t_load, modos_troca[troca.modo],
               soma_partes[0] / P, soma_partes[1] / P, total_remotos, nnos, nos);
    }

    /* Vetor de saida privado na raiz; o vetor de trabalho pode ser compacto ou compartilhado. */
    if (saida) {
        double *final = rank == 0 ? xmalloc((size_t)n * sizeof(double)) : NULL;
        MPI_Gatherv(p, my_n, MPI_DOUBLE, final, counts, displs, MPI_DOUBLE, 0, MPI_COMM_WORLD);
        if (rank == 0) {
            FILE *fo = fopen(saida, "wb");
            if (!fo || fwrite(final, sizeof(double), n, fo) != (size_t)n) fprintf(stderr, "erro gravando %s\n", saida);
            if (fo) fclose(fo);
            free(final);
        }
    }

    free(p); free(xl); liberar_troca(&troca); free(remotos); free(row); free(deg); free(col);
    free(lo); free(counts); free(displs); free(errs); free(nomes);
    MPI_Finalize();
    return 0;
}
