#!/usr/bin/env python3
"""Compara, vertice a vertice, o vetor final de ranks da versao sequencial com
os das execucoes MPI (arquivos binarios de N doubles gravados com
`pagerank_seq ... ranks.bin` e `pagerank_mpi ... -o ranks.bin`).

Uso: python3 scripts/comparar.py results/ranks-seq.bin results/ranks-P*.bin
"""
import sys, os
from array import array


def ler(caminho):
    a = array("d")
    with open(caminho, "rb") as f:
        a.frombytes(f.read())
    return a


def top(a, k=100):
    return sorted(range(len(a)), key=lambda i: -a[i])[:k]


def comparar(ref, outro):
    """devolve (iguais_bit_a_bit, max|dp|, max|dp|/p, mesma ordem dos 100 maiores)"""
    if len(ref) != len(outro):
        return None
    iguais = 0
    dmax = rmax = 0.0
    for x, y in zip(ref, outro):
        d = abs(x - y)
        if d == 0.0:
            iguais += 1
        else:
            if d > dmax: dmax = d
            if x and d / abs(x) > rmax: rmax = d / abs(x)
    return iguais, dmax, rmax


def main(arqs):
    ref = ler(arqs[0])
    t_ref = top(ref)
    linhas = [f"Referencia: {arqs[0]} ({len(ref)} vertices)",
              f"{'arquivo':<28} {'bit a bit iguais':>18} {'max |dp|':>10} {'max |dp|/p':>11} {'top-100':>8}"]
    res = []
    for c in arqs[1:]:
        o = ler(c)
        r = comparar(ref, o)
        if r is None:
            linhas.append(f"{os.path.basename(c):<28} tamanho diferente!")
            res.append((c, None)); continue
        iguais, dmax, rmax = r
        mesmo_top = top(o) == t_ref
        linhas.append(f"{os.path.basename(c):<28} {iguais:>10}/{len(ref):<7} {dmax:>10.2e} "
                      f"{rmax:>11.2e} {'igual' if mesmo_top else 'DIFERE':>8}")
        res.append((c, (iguais, len(ref), dmax, rmax, mesmo_top)))
    return linhas, res


if __name__ == "__main__":
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    linhas, _ = main(sys.argv[1:])
    print("\n".join(linhas))
