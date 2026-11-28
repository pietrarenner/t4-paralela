/*
 * gen_graph.c - gera um grafo dirigido sintetico, deterministico, no formato
 * SNAP ("origem<TAB>destino"), para testes sem baixar um conjunto real.
 * Grau de saida exponencial (com vertices sem saida) e grau de entrada
 * concentrado em poucos vertices (cauda pesada), como em grafos da web.
 *
 * Uso: ./gen_graph N grau_medio semente > grafo.txt
 */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <math.h>

static uint64_t st;
static double urand(void)                  /* xorshift64*, em (0,1) */
{
    st ^= st >> 12; st ^= st << 25; st ^= st >> 27;
    return ((st * 2685821657736338717ULL) >> 11) * (1.0 / 9007199254740992.0) + 1e-300;
}

int main(int argc, char **argv)
{
    if (argc < 4) { fprintf(stderr, "uso: %s N grau_medio semente\n", argv[0]); return 1; }
    long n = atol(argv[1]);
    double avg = atof(argv[2]);
    st = 88172645463325252ULL ^ (uint64_t)atoll(argv[3]);
    long a = 2654435761L % n;                  /* permutacao v -> (a*v + 7) mod n */
    while (a > 1) { long x = a, y = n; while (y) { long t = x % y; x = y; y = t; } if (x == 1) break; a++; }
    printf("# grafo sintetico N=%ld grau_medio=%g semente=%s\n", n, avg, argv[3]);
    for (long u = 0; u < n; u++) {
        long k = (long)floor(-avg * log(urand()) + 0.5) - 1;  /* ~exp, alguns com 0 */
        for (long j = 0; j < k; j++) {
            long r = (long)(n * pow(urand(), 3.0));            /* cauda pesada */
            if (r >= n) r = n - 1;
            long v = (a * r + 7) % n;
            if (v != u) printf("%ld\t%ld\n", u, v);
        }
    }
    return 0;
}
