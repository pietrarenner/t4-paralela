/*
 * graph.h - leitura de grafo no formato SNAP ("origem<TAB>destino" por linha,
 * linhas iniciadas por '#' sao comentarios) e montagem da matriz de adjacencia
 * transposta em CSR (para cada vertice v, a lista de quem aponta para v).
 *
 * Adaptado da funcao Read_from_txt_file() de
 *   Nikos Katirtzis, "parallel-pagerank" (pagerank_serial.c), 2014
 *   https://github.com/nikos912000/parallel-pagerank
 * Mudancas: N e descoberto a partir do arquivo (o original recebia N por
 * argumento), leitura com parser proprio (mais rapido que sscanf), e as arestas
 * sao guardadas por destino (CSR) em vez de listas por origem com realloc a
 * cada aresta, para que cada processo calcule apenas os vertices que possui
 * ("pull" em vez de "push").
 * Na primeira leitura, a CSR e gravada em "<arquivo>.csr" (binario); as
 * leituras seguintes usam esse cache, o que evita interpretar o texto de novo
 * em cada uma das execucoes da serie de medicoes.
 */
#ifndef GRAPH_H
#define GRAPH_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <sys/stat.h>
#include <unistd.h>

typedef struct {
    int   n;        /* numero de vertices (maior id + 1)               */
    long  m;        /* numero de arestas                                */
    long *row;      /* row[v]..row[v+1]-1: arestas que chegam em v      */
    int  *col;      /* col[e]: vertice de origem da aresta e            */
    int  *outdeg;   /* grau de saida de cada vertice                    */
} Graph;

static void *xmalloc(size_t sz)
{
    void *p = malloc(sz ? sz : 1);
    if (!p) { fprintf(stderr, "sem memoria (%zu bytes)\n", sz); exit(1); }
    return p;
}

/* le um inteiro nao negativo a partir de *s; devolve -1 se nao houver */
static long next_int(char **s)
{
    char *p = *s;
    while (*p && !isdigit((unsigned char)*p)) {
        if (*p == '\n') { *s = p; return -1; }
        p++;
    }
    if (!*p) { *s = p; return -1; }
    long v = 0;
    while (isdigit((unsigned char)*p)) v = v * 10 + (*p++ - '0');
    *s = p;
    return v;
}

#define CSR_MAGIC 0x5052435352ULL   /* "PRCSR" */

/* tenta ler o cache binario; devolve 0 se conseguiu */
static int graph_read_cache(const char *filename, Graph *g)
{
    char cname[4096];
    struct stat st_txt, st_bin;
    snprintf(cname, sizeof cname, "%s.csr", filename);
    if (stat(filename, &st_txt) || stat(cname, &st_bin)) return -1;
    if (st_bin.st_mtime < st_txt.st_mtime) return -1;      /* cache velho */
    FILE *f = fopen(cname, "rb");
    if (!f) return -1;
    unsigned long long magic; int n; long m;
    if (fread(&magic, sizeof magic, 1, f) != 1 || magic != CSR_MAGIC ||
        fread(&n, sizeof n, 1, f) != 1 || fread(&m, sizeof m, 1, f) != 1) { fclose(f); return -1; }
    g->n = n; g->m = m;
    g->row = xmalloc((n + 1) * sizeof(long));
    g->col = xmalloc(m * sizeof(int));
    g->outdeg = xmalloc(n * sizeof(int));
    int ok = fread(g->row, sizeof(long), n + 1, f) == (size_t)(n + 1) &&
             fread(g->col, sizeof(int), m, f) == (size_t)m &&
             fread(g->outdeg, sizeof(int), n, f) == (size_t)n;
    fclose(f);
    if (!ok) { free(g->row); free(g->col); free(g->outdeg); return -1; }
    return 0;
}

/* grava o cache num arquivo temporario e renomeia (jobs simultaneos nao
 * enxergam um cache pela metade) */
static void graph_write_cache(const char *filename, const Graph *g)
{
    char cname[4096], tmp[4200];
    snprintf(cname, sizeof cname, "%s.csr", filename);
    snprintf(tmp, sizeof tmp, "%s.tmp%ld", cname, (long)getpid());
    FILE *f = fopen(tmp, "wb");
    if (!f) return;
    unsigned long long magic = CSR_MAGIC;
    int ok = fwrite(&magic, sizeof magic, 1, f) == 1 &&
             fwrite(&g->n, sizeof g->n, 1, f) == 1 && fwrite(&g->m, sizeof g->m, 1, f) == 1 &&
             fwrite(g->row, sizeof(long), g->n + 1, f) == (size_t)(g->n + 1) &&
             fwrite(g->col, sizeof(int), g->m, f) == (size_t)g->m &&
             fwrite(g->outdeg, sizeof(int), g->n, f) == (size_t)g->n;
    if (fclose(f) || !ok) { remove(tmp); return; }
    rename(tmp, cname);
}

static int graph_read(const char *filename, Graph *g)
{
    if (graph_read_cache(filename, g) == 0) return 0;
    FILE *f = fopen(filename, "r");
    if (!f) { fprintf(stderr, "Erro abrindo o arquivo %s\n", filename); return -1; }

    long cap = 1 << 20, m = 0;
    int *src = xmalloc(cap * sizeof(int)), *dst = xmalloc(cap * sizeof(int));
    int maxid = -1;
    char line[1024];

    while (fgets(line, sizeof line, f)) {
        if (line[0] == '#') continue;              /* comentario (como no original) */
        char *p = line;
        long a = next_int(&p), b = next_int(&p);
        if (a < 0 || b < 0) continue;
        if (m == cap) {
            cap *= 2;
            src = realloc(src, cap * sizeof(int));
            dst = realloc(dst, cap * sizeof(int));
            if (!src || !dst) { fprintf(stderr, "sem memoria\n"); exit(1); }
        }
        src[m] = (int)a; dst[m] = (int)b; m++;
        if (a > maxid) maxid = (int)a;
        if (b > maxid) maxid = (int)b;
    }
    fclose(f);

    int n = maxid + 1;
    g->n = n; g->m = m;
    g->row = xmalloc((n + 1) * sizeof(long));
    g->col = xmalloc(m * sizeof(int));
    g->outdeg = xmalloc(n * sizeof(int));
    memset(g->row, 0, (n + 1) * sizeof(long));
    memset(g->outdeg, 0, n * sizeof(int));

    /* ordenacao por contagem pelo destino -> CSR da transposta */
    for (long e = 0; e < m; e++) { g->row[dst[e] + 1]++; g->outdeg[src[e]]++; }
    for (int v = 0; v < n; v++) g->row[v + 1] += g->row[v];
    long *pos = xmalloc(n * sizeof(long));
    memcpy(pos, g->row, n * sizeof(long));
    for (long e = 0; e < m; e++) g->col[pos[dst[e]]++] = src[e];

    free(pos); free(src); free(dst);
    graph_write_cache(filename, g);
    return 0;
}

static void graph_free(Graph *g)
{
    free(g->row); free(g->col); free(g->outdeg);
}

#endif
