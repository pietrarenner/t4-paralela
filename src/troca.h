/* Troca de contribuicoes entre iteracoes. Incluido por pagerank_mpi.c. */
#ifndef TROCA_H
#define TROCA_H
#include <limits.h>

typedef enum { COMPLETA, SELETIVA, POR_NO } ModoTroca;
static const char *const modos_troca[] = {"completa", "seletiva", "por-no"};

typedef struct {
    int *pedidos, *inicio_pedidos, *envios, *inicio_envios;
    int *indices_envio, total_envios;
    double *valores_envio;
} PlanoSeletivo;

typedef struct {
    MPI_Comm local, lideres;
    MPI_Win janela;
    int lider, n_nos, inicio_local;
    int *tamanhos, *inicios;
} PlanoPorNo;

typedef struct {
    ModoTroca modo;
    double *x; /* indices de col[] ja correspondem a este vetor */
    int remotos;
    PlanoSeletivo seletiva;
    PlanoPorNo no;
} Troca;

/* Um bit por vertice seria suficiente; um byte permite acesso direto. */
static unsigned char *marcar_remotos(int n, const int *col, long m,
                                     int primeiro, int fim, int *total)
{
    unsigned char *usado = xmalloc((size_t)n);
    memset(usado, 0, (size_t)n);
    *total = 0;
    for (long e = 0; e < m; e++) {
        int v = col[e];
        if ((v < primeiro || v >= fim) && !usado[v]) {
            usado[v] = 1;
            (*total)++;
        }
    }
    return usado;
}

static void preparar_seletiva(Troca *t, int P, int rank, const int *lo,
                              int *col, long m, const unsigned char *usado)
{
    int n = lo[P], primeiro = lo[rank], locais = lo[rank + 1] - primeiro;
    PlanoSeletivo *s = &t->seletiva;
    s->pedidos = xmalloc(P * sizeof(int));
    s->inicio_pedidos = xmalloc(P * sizeof(int));
    s->envios = xmalloc(P * sizeof(int));
    s->inicio_envios = xmalloc(P * sizeof(int));
    int *mapa = xmalloc((size_t)n * sizeof(int));
    int *ids = xmalloc((size_t)t->remotos * sizeof(int));
    int k = 0;
    for (int r = 0; r < P; r++) {
        s->inicio_pedidos[r] = k;
        for (int v = lo[r]; v < lo[r + 1]; v++) {
            if (r == rank) {
                mapa[v] = v - primeiro;
            } else if (usado[v]) {
                mapa[v] = locais + k;
                ids[k++] = v - lo[r]; /* indice local no processo de origem */
            }
        }
        s->pedidos[r] = k - s->inicio_pedidos[r];
    }
    for (long e = 0; e < m; e++) col[e] = mapa[col[e]];
    free(mapa);
    MPI_Alltoall(s->pedidos, 1, MPI_INT, s->envios, 1, MPI_INT, MPI_COMM_WORLD);
    for (int r = 0; r < P; r++) {
        s->inicio_envios[r] = s->total_envios;
        if (s->envios[r] > INT_MAX - s->total_envios) {
            fprintf(stderr, "plano de envio excede o limite de MPI_Alltoallv\n");
            MPI_Abort(MPI_COMM_WORLD, 2);
        }
        s->total_envios += s->envios[r];
    }
    s->indices_envio = xmalloc((size_t)s->total_envios * sizeof(int));
    MPI_Alltoallv(ids, s->pedidos, s->inicio_pedidos, MPI_INT,
                  s->indices_envio, s->envios, s->inicio_envios, MPI_INT, MPI_COMM_WORLD);
    free(ids);
    s->valores_envio = xmalloc((size_t)s->total_envios * sizeof(double));
    t->x = xmalloc((size_t)(locais + t->remotos) * sizeof(double));
}

static void preparar_por_no(Troca *t, int P, int rank, const int *lo, int *col, long m)
{
    PlanoPorNo *h = &t->no;
    MPI_Comm_split_type(MPI_COMM_WORLD, MPI_COMM_TYPE_SHARED, rank, MPI_INFO_NULL, &h->local);
    int local_rank;
    MPI_Comm_rank(h->local, &local_rank);
    h->lider = local_rank == 0;
    MPI_Comm_split(MPI_COMM_WORLD, h->lider ? 0 : MPI_UNDEFINED, rank, &h->lideres);
    int grupo = 0;
    if (h->lider) {
        MPI_Comm_rank(h->lideres, &grupo);
        MPI_Comm_size(h->lideres, &h->n_nos);
    }
    MPI_Bcast(&grupo, 1, MPI_INT, 0, h->local);
    MPI_Bcast(&h->n_nos, 1, MPI_INT, 0, h->local);
    int *grupos = xmalloc(P * sizeof(int));
    MPI_Allgather(&grupo, 1, MPI_INT, grupos, 1, MPI_INT, MPI_COMM_WORLD);

    /* Blocos contiguos por no mesmo se os ranks globais forem intercalados. */
    h->tamanhos = xmalloc(h->n_nos * sizeof(int));
    h->inicios = xmalloc(h->n_nos * sizeof(int));
    int *cursor = xmalloc(h->n_nos * sizeof(int));
    memset(h->tamanhos, 0, h->n_nos * sizeof(int));
    for (int r = 0; r < P; r++) h->tamanhos[grupos[r]] += lo[r+1] - lo[r];
    int base = 0;
    for (int i = 0; i < h->n_nos; i++) {
        cursor[i] = h->inicios[i] = base;
        base += h->tamanhos[i];
    }
    int *inicio_rank = xmalloc(P * sizeof(int));
    int reordenado = 0;
    for (int r = 0; r < P; r++) {
        inicio_rank[r] = cursor[grupos[r]];
        cursor[grupos[r]] += lo[r+1] - lo[r];
        if (inicio_rank[r] != lo[r]) reordenado = 1;
    }
    h->inicio_local = inicio_rank[rank];
    if (reordenado) {
        int *mapa = xmalloc((size_t)lo[P] * sizeof(int));
        for (int r = 0; r < P; r++)
            for (int v = lo[r]; v < lo[r+1]; v++)
                mapa[v] = inicio_rank[r] + (v - lo[r]);
        for (long e = 0; e < m; e++) col[e] = mapa[col[e]];
        free(mapa);
    }
    free(inicio_rank); free(cursor); free(grupos);

    MPI_Aint bytes = h->lider ? (MPI_Aint)lo[P] * sizeof(double) : 0;
    void *base_local;
    MPI_Win_allocate_shared(bytes, sizeof(double), MPI_INFO_NULL, h->local, &base_local, &h->janela);
    int unidade;
    MPI_Win_shared_query(h->janela, 0, &bytes, &unidade, &t->x);
    MPI_Win_lock_all(0, h->janela);
}

static void trocar_contribuicoes(Troca *t, const double *xl, int locais,
                                 const int *counts, const int *displs)
{
    if (t->modo == COMPLETA) {
        MPI_Allgatherv(xl, locais, MPI_DOUBLE, t->x, counts, displs, MPI_DOUBLE, MPI_COMM_WORLD);
    } else if (t->modo == SELETIVA) {
        PlanoSeletivo *s = &t->seletiva;
        memcpy(t->x, xl, (size_t)locais * sizeof(double));
        for (int i = 0; i < s->total_envios; i++)
            s->valores_envio[i] = xl[s->indices_envio[i]];
        MPI_Alltoallv(s->valores_envio, s->envios, s->inicio_envios, MPI_DOUBLE,
                      t->x + locais, s->pedidos, s->inicio_pedidos, MPI_DOUBLE, MPI_COMM_WORLD);
    } else {
        PlanoPorNo *h = &t->no;
        /* Todos terminaram de ler x antes da decisao global de continuar. */
        memcpy(t->x + h->inicio_local, xl, (size_t)locais * sizeof(double));
        MPI_Win_sync(h->janela);
        MPI_Barrier(h->local);
        if (h->lider && h->n_nos > 1) {
            MPI_Win_sync(h->janela);
            MPI_Allgatherv(MPI_IN_PLACE, 0, MPI_DOUBLE, t->x, h->tamanhos,
                           h->inicios, MPI_DOUBLE, h->lideres);
            MPI_Win_sync(h->janela);
        }
        MPI_Barrier(h->local);
        MPI_Win_sync(h->janela);
    }
}

static void liberar_troca(Troca *t)
{
    if (t->modo == POR_NO) {
        PlanoPorNo *h = &t->no;
        MPI_Win_unlock_all(h->janela);
        MPI_Win_free(&h->janela);
        if (h->lider) MPI_Comm_free(&h->lideres);
        MPI_Comm_free(&h->local);
        free(h->tamanhos); free(h->inicios);
    } else {
        free(t->x);
        PlanoSeletivo *s = &t->seletiva;
        free(s->pedidos); free(s->inicio_pedidos); free(s->envios); free(s->inicio_envios);
        free(s->indices_envio); free(s->valores_envio);
    }
}
#endif
