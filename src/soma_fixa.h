/*
 * soma_fixa.h - somas globais independentes da ordem (e portanto de P).
 *
 * Soma de ponto flutuante nao e associativa: somar as parciais de cada
 * processo (MPI_Allreduce) da um resultado diferente, no ultimo bit, da soma
 * em ordem da versao sequencial. Para que as duas versoes deem resultados
 * IDENTICOS bit a bit, as somas globais (massa dos vertices sem saida, soma
 * dos ranks e checksum) sao feitas em ponto fixo, com inteiros de 64 bits:
 * cada parcela e arredondada para um multiplo de 2^-ESCALA e somada como
 * inteiro, e soma de inteiros e associativa.
 *   - ranks: 0 <= p <= 1 e a soma <= 1, entao a escala 2^62 nao estoura
 *     (erro <= 2^-63 por parcela, ~1e-19, muito abaixo do limiar da parada);
 *   - checksum: parcelas p*(v mod 1009 + 1) <= 1009, soma <= 1009 < 2^10,
 *     escala 2^52.
 */
#ifndef SOMA_FIXA_H
#define SOMA_FIXA_H
#include <math.h>

#define ESCALA_RANK 0x1p62      /* 2^62 */
#define ESCALA_CHK  0x1p52      /* 2^52 */

static inline long long fixo(double v, double escala) { return llround(v * escala); }
static inline double    real(long long f, double escala) { return (double)f / escala; }
static inline double    peso(long v) { return (double)(v % 1009 + 1); }

#endif
