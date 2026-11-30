#!/usr/bin/env python3
"""Le as linhas RESULT das saidas do Slurm e gera tabelas e graficos.

Uso: python3 scripts/analisar.py [pasta_com_saidas=results] [pasta_destino=relatorio/fig]
Usa a mediana das repeticoes de cada configuracao.
"""
import glob, os, re, sys, statistics as st
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

src = sys.argv[1] if len(sys.argv) > 1 else "results"
dst = sys.argv[2] if len(sys.argv) > 2 else "relatorio/fig"
os.makedirs(dst, exist_ok=True)

runs = []
for f in sorted(glob.glob(os.path.join(src, "*.out"))):
    if os.path.basename(f).startswith("calibracao"):
        continue                      # calibracao usa outros grafos/limiares
    for line in open(f, errors="replace"):
        if line.startswith("RESULT "):
            d = dict(kv.split("=", 1) for kv in line.split()[1:])
            for k, v in d.items():
                try: d[k] = float(v) if re.search(r"[.e]", v) else int(v)
                except ValueError: pass
            runs.append(d)

seq = [r for r in runs if r["version"] == "seq"]
if not seq:
    sys.exit("nenhuma execucao sequencial encontrada em " + src)

# so entram execucoes com o mesmo problema (grafo e limiar) da serie: o mais
# frequente entre as sequenciais. Saidas antigas de outro problema sao avisadas.
from collections import Counter
prob = lambda r: (r["n"], r["m"], r.get("limiar"))
alvo = Counter(prob(r) for r in seq).most_common(1)[0][0]
fora = [r for r in runs if prob(r) != alvo]
if fora:
    print(f"ATENCAO: {len(fora)} execucao(oes) de outro problema ignoradas "
          f"(serie: n={alvo[0]} m={alvo[1]} limiar={alvo[2]}): "
          + ", ".join(sorted({f"{r['version']} P={r['P']} n={r['n']} limiar={r.get('limiar')}" for r in fora})))
runs = [r for r in runs if prob(r) == alvo]
seq = [r for r in runs if r["version"] == "seq"]
T1 = st.median(r["total"] for r in seq)
s = st.median(r["s"] for r in seq)
ref = seq[0]

def med(rs, k): return st.median(r[k] for r in rs)

out = []
def p(*a):
    print(*a); out.append(" ".join(str(x) for x in a))

p(f"Problema: n={alvo[0]} vertices, m={alvo[1]} arestas, limiar={alvo[2]}")
p(f"Sequencial: T1 = {T1:.4f} s, s = {s:.5f}, iteracoes = {ref['iters']}, "
  f"soma = {ref['sum']:.12f}, maior = {ref['top']} ({ref['topval']:.12e})")

# ---- equivalencia com a versao sequencial ----
# (1) resumo impresso por TODAS as execucoes: iteracoes, maior rank, checksum
chk_ref = ref.get("chk")
p("\nEquivalencia (todas as execucoes) contra a sequencial:")
p(f"  sequencial: iteracoes={ref['iters']} maior={ref['top']} checksum={ref.get('chkint')} (= {chk_ref:.15e})")
eq_rows = []
for key in sorted({(r["P"], r.get("verif", "")) for r in runs if r["version"] == "mpi"}):
    g = [r for r in runs if r["version"] == "mpi" and (r["P"], r.get("verif", "")) == key]
    its = sorted({r["iters"] for r in g}); tops = sorted({r["top"] for r in g})
    dchk = max(abs(r["chk"] - chk_ref) / abs(chk_ref) for r in g) if chk_ref else float("nan")
    chk_igual = all(r.get("chkint") == ref.get("chkint") for r in g)
    ok_r = its == [ref["iters"]] and tops == [ref["top"]] and chk_igual
    eq_rows.append(dict(P=key[0], verif=key[1], n=len(g), iters=its, top=tops, dchk=dchk,
                        chk_igual=chk_igual, ok=ok_r))
    p(f"  P={key[0]:>2} {key[1]:<9} ({len(g)} exec.): iteracoes={its} maior={tops} "
      f"checksum {'identico' if chk_igual else f'difere ({dchk:.1e})'} -> {'OK' if ok_r else 'DIFERENTE'}")
ok = all(r["ok"] for r in eq_rows)
p("Equivalencia pelo resumo:", "OK" if ok else "DIFERENTE")

# (2) vetor inteiro, vertice a vertice (arquivos ranks-*.bin, se existirem)
vet = {}
ref_bin = os.path.join(src, "ranks-seq.bin")
outros = sorted(glob.glob(os.path.join(src, "ranks-P*.bin")),
                key=lambda c: int(re.search(r"P(\d+)", c).group(1)))
if os.path.exists(ref_bin) and outros:
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import comparar
    linhas, res = comparar.main([ref_bin] + outros)
    p("\nComparacao do vetor inteiro com o da versao sequencial:")
    for l in linhas: p("  " + l)
    for c, r in res:
        m = re.search(r"P(\d+)-(\w+)\.bin", c)
        if m and r: vet[(int(m.group(1)), m.group(2))] = r

# ---- nos usados em cada configuracao ----
def nos_de(r):
    return tuple(sorted(x.rsplit(":", 1)[0] for x in str(r.get("nos", "?:0")).split(",")))
p("\nNos usados (todas as repeticoes):")
cfg_nos = {}
seq_nos = {nos_de(r) for r in seq}
p(f"  seq            : {', '.join(','.join(n) for n in sorted(seq_nos))}")
for P in sorted({r["P"] for r in runs if r["version"] == "mpi"}):
    g = [r for r in runs if r["version"] == "mpi" and r["P"] == P]
    ns = {nos_de(r) for r in g}
    ppn = sorted({r.get("nos") for r in g})
    cfg_nos[P] = ns
    p(f"  P={P:>2} ({len(g):>2} exec.): {' | '.join(ppn)}")
avisos = []
if len(seq_nos) > 1: avisos.append("a versao sequencial rodou em mais de um no")
for P, ns in cfg_nos.items():
    if len(ns) > 1: avisos.append(f"P={P} rodou em conjuntos de nos diferentes entre repeticoes")
um_no = set().union(*(set(n) for n in seq_nos), *(set(n) for P, ns in cfg_nos.items() if P <= 8 for n in ns))
if len(um_no) > 1: avisos.append(f"seq e P<=8 nao rodaram todos no mesmo no: {sorted(um_no)}")
todos = set().union(*(set(n) for ns in cfg_nos.values() for n in ns), *(set(n) for n in seq_nos))
if len(todos) > 4: avisos.append(f"a serie usou mais de 4 nos: {sorted(todos)}")
p("Nos fixos:", "OK (" + ", ".join(sorted(todos)) + ")" if not avisos else "ATENCAO: " + "; ".join(avisos))

modos_troca = {r.get("troca", "completa") for r in runs if r["version"] == "mpi"}
if len(modos_troca) > 1:
    sys.exit("Ha modos de troca diferentes nesta pasta. Analise cada modo em sua propria pasta.")
if modos_troca:
    p("Troca de contribuicoes:", next(iter(modos_troca)))

tabs = {}
for verif in ("allreduce", "bcast"):
    rs = [r for r in runs if r["version"] == "mpi" and r.get("verif") == verif]
    Ps = sorted({r["P"] for r in rs})
    rows = []
    for P in Ps:
        g = [r for r in rs if r["P"] == P]
        Tp = med(g, "total")
        rows.append(dict(P=P, n=len(g), T=Tp, S=T1 / Tp, E=T1 / Tp / P,
                         A=1 / (s + (1 - s) / P),
                         comp=med(g, "comp_avg"), comp_max=med(g, "comp_max"),
                         verif=med(g, "verif_avg"), verif_min=med(g, "verif_min"),
                         exch=med(g, "exch_avg"), init=med(g, "init_avg"),
                         final=med(g, "final_avg")))
    tabs[verif] = rows
    if not rows: continue
    p(f"\nVerificacao com {verif}")
    p(f"{'P':>3} {'T(s)':>9} {'S':>6} {'E':>5} {'Amdahl':>7} {'calc':>8} {'verif':>8} "
      f"{'v.min':>8} {'espera':>8} {'troca':>8}")
    for r in rows:
        p(f"{r['P']:>3} {r['T']:>9.4f} {r['S']:>6.2f} {r['E']:>5.2f} {r['A']:>7.2f} "
          f"{r['comp']:>8.4f} {r['verif']:>8.4f} {r['verif_min']:>8.4f} "
          f"{r['verif'] - r['verif_min']:>8.4f} {r['exch']:>8.4f}")
    medidas = [r for r in rs if "vetor_avg" in r and "massa_avg" in r]
    if medidas:
        p("Troca detalhada: tempos acumulados no laco, media entre ranks e mediana das repeticoes instrumentadas.")
        p(" P  repeticoes  vetor(s)   massa(s)   indices remotos distintos por rank (media)")
        for P in sorted({r["P"] for r in medidas}):
            g = [r for r in medidas if r["P"] == P]
            p(f"{P:>2} {len(g):>10} {med(g, 'vetor_avg'):>9.5f} {med(g, 'massa_avg'):>10.5f}"
              f" {med(g, 'remotos_total') / P:>16.1f}")

open(os.path.join(dst, "tabela.txt"), "w").write("\n".join(out) + "\n")
# copia junto das saidas do Slurm, para o resultado ficar no repositorio com os dados
if os.path.isdir(src):
    open(os.path.join(src, "analise.txt"), "w").write("\n".join(out) + "\n")

rows = tabs["allreduce"]
if not rows: sys.exit(0)
Ps = [r["P"] for r in rows]

# tabela LaTeX
with open(os.path.join(dst, "tabela.tex"), "w") as f:
    f.write("\\begin{tabular}{rrrrrrrrr}\n\\toprule\n"
            "$P$ & $T_P$ (s) & $S$ & $E$ & Amdahl & c\\'alculo & verif. & verif. m\\'in. & troca \\\\\n\\midrule\n")
    for r in rows:
        f.write(f"{r['P']} & {r['T']:.3f} & {r['S']:.2f} & {r['E']:.2f} & {r['A']:.1f} & "
                f"{r['comp']:.3f} & {r['verif']:.4f} & {r['verif_min']:.4f} & {r['exch']:.3f} \\\\\n")
    f.write("\\bottomrule\n\\end{tabular}\n")
    # equivalencia (Allreduce)
    f.write("\n\\medskip\n% equivalencia com a versao sequencial\n")
    f.write("\\begin{tabular}{rrrrrr}\n\\toprule\n$P$ & iter. & maior rank & checksum (inteiro) & "
            "ranks bit a bit iguais & m\\'ax. $|\\Delta p|$ \\\\\n\\midrule\n")
    f.write(f"seq. & {ref['iters']} & {ref['top']} & {ref.get('chkint')} & -- & -- \\\\\n")
    for e in eq_rows:
        if e["verif"] != "allreduce": continue
        v = vet.get((e["P"], "allreduce"))
        bit = f"{v[0]/v[1]*100:.1f}\\%" if v else "--"
        dm = f"{v[2]:.1e}" if v else "--"
        f.write(f"{e['P']} & {','.join(map(str, e['iters']))} & {','.join(map(str, e['top']))} & "
                f"{'igual' if e['chk_igual'] else 'DIFERENTE'} & {bit} & {dm} \\\\\n")
    f.write("\\bottomrule\n\\end{tabular}\n")
    # nos usados e Allreduce x bcasts, lado a lado
    f.write("\n\\medskip\n\\noindent\\begin{minipage}[t]{0.55\\linewidth}\\centering\\small\n")
    f.write("% nos usados\n\\begin{tabular}{rl}\n\\toprule\n$P$ & n\\'os (processos por n\\'o) \\\\\n\\midrule\n")
    f.write("seq. & " + ", ".join(sorted({str(r.get("nos")) for r in seq})).replace("_", "\\_") + " \\\\\n")
    for P in sorted(cfg_nos):
        txt = " / ".join(sorted({str(r.get("nos")) for r in runs if r["version"] == "mpi" and r["P"] == P}))
        f.write(f"{P} & " + txt.replace("_", "\\_").replace(",", ", ") + " \\\\\n")
    f.write("\\bottomrule\n\\end{tabular}\n\\end{minipage}\\hfill\n")
    f.write("\\begin{minipage}[t]{0.43\\linewidth}\\centering\\small\n")
    b = {r["P"]: r for r in tabs["bcast"]}
    if b:
        f.write("% verificacao: Allreduce x P broadcasts (tempo medio por processo, s)\n")
        f.write("\\begin{tabular}{rrrrr}\n\\toprule\n$P$ & Allreduce & m\\'in. & $P$ bcasts & m\\'in. \\\\\n\\midrule\n")
        for r in rows:
            if r["P"] in b:
                f.write(f"{r['P']} & {r['verif']:.4f} & {r['verif_min']:.4f} & "
                        f"{b[r['P']]['verif']:.4f} & {b[r['P']]['verif_min']:.4f} \\\\\n")
        f.write("\\bottomrule\n\\end{tabular}\n")
    f.write("\\end{minipage}\n")

# sem execucoes com P broadcasts: a tabela de nos fica sozinha e centralizada
_tex = os.path.join(dst, "tabela.tex")
_t = open(_tex).read()
_vazio = "\\end{minipage}\\hfill\n\\begin{minipage}[t]{0.43\\linewidth}\\centering\\small\n\\end{minipage}\n"
if _vazio in _t:
    _t = _t.replace(_vazio, "").replace(
        "\\noindent\\begin{minipage}[t]{0.55\\linewidth}\\centering\\small\n", "{\\small\n")
    _t = _t.rstrip("\n") + "\n}\n"
    open(_tex, "w").write(_t)

plt.rcParams.update({"font.size": 9})
# speed-up
fig, ax = plt.subplots(figsize=(3.4, 2.6))
ax.plot(Ps, Ps, "--", color="0.5", label="ideal ($S=P$)")
ax.plot(Ps, [r["A"] for r in rows], "-", color="tab:orange", label=f"Amdahl ($s={s:.4f}$)")
ax.plot(Ps, [r["S"] for r in rows], "o-", color="tab:blue", label="medido")
ax.set_xscale("log", base=2); ax.set_yscale("log", base=2)
ax.set_xticks(Ps); ax.set_xticklabels(Ps); ax.set_yticks(Ps); ax.set_yticklabels(Ps)
ax.set_xlabel("processos (P)"); ax.set_ylabel("speed-up")
ax.grid(alpha=.3); ax.legend(fontsize=7)
fig.tight_layout(); fig.savefig(os.path.join(dst, "speedup.pdf")); fig.savefig(os.path.join(dst, "speedup.png"), dpi=200)

# eficiencia
fig, ax = plt.subplots(figsize=(3.4, 2.2))
ax.plot(Ps, [r["E"] for r in rows], "o-", color="tab:blue", label="medida")
ax.plot(Ps, [r["A"] / r["P"] for r in rows], "-", color="tab:orange", label="Amdahl")
ax.set_xscale("log", base=2); ax.set_xticks(Ps); ax.set_xticklabels(Ps)
ax.set_ylim(0, 1.1); ax.set_xlabel("processos (P)"); ax.set_ylabel("eficiência")
ax.grid(alpha=.3); ax.legend(fontsize=7)
fig.tight_layout(); fig.savefig(os.path.join(dst, "eficiencia.pdf")); fig.savefig(os.path.join(dst, "eficiencia.png"), dpi=200)

# fases (barras empilhadas, media entre processos)
fig, ax = plt.subplots(figsize=(3.4, 2.6))
x = range(len(Ps))
comp = [r["comp"] for r in rows]
vmin = [r["verif_min"] for r in rows]
vesp = [r["verif"] - r["verif_min"] for r in rows]
exch = [r["exch"] for r in rows]
ax.bar(x, comp, color="tab:blue", label="cálculo local")
b1 = comp
ax.bar(x, vmin, bottom=b1, color="tab:orange", label="verificação (mín. = custo)")
b2 = [a + b for a, b in zip(b1, vmin)]
ax.bar(x, vesp, bottom=b2, color="tab:orange", alpha=.45, hatch="///", label="verificação: espera")
b3 = [a + b for a, b in zip(b2, vesp)]
ax.bar(x, exch, bottom=b3, color="tab:green", label="troca")
ax.set_xticks(list(x)); ax.set_xticklabels(Ps)
ax.set_xlabel("processos (P)"); ax.set_ylabel("tempo (s)")
ax.legend(fontsize=6.5); ax.grid(alpha=.3, axis="y")
fig.tight_layout(); fig.savefig(os.path.join(dst, "fases.pdf")); fig.savefig(os.path.join(dst, "fases.png"), dpi=200)

# fases em fracao do tempo (mais legivel que a escala log)
fig, ax = plt.subplots(figsize=(3.4, 2.4))
tot = [a + b + c + d for a, b, c, d in zip(comp, vmin, vesp, exch)]
fr = lambda v: [a / t * 100 for a, t in zip(v, tot)]
bot = [0] * len(Ps)
for v, c, lab, kw in ((comp, "tab:blue", "cálculo local", {}),
                      (vmin, "tab:orange", "verificação (custo)", {}),
                      (vesp, "tab:orange", "verificação (espera)", {"alpha": .45, "hatch": "///"}),
                      (exch, "tab:green", "troca", {})):
    ax.bar(x, fr(v), bottom=bot, color=c, label=lab, **kw)
    bot = [a + b for a, b in zip(bot, fr(v))]
ax.set_xticks(list(x)); ax.set_xticklabels(Ps); ax.set_ylim(0, 100)
ax.set_xlabel("processos (P)"); ax.set_ylabel("% do tempo das fases")
ax.legend(fontsize=6.5, loc="lower left"); fig.tight_layout()
fig.savefig(os.path.join(dst, "fases_pct.pdf")); fig.savefig(os.path.join(dst, "fases_pct.png"), dpi=200)
print("\ngraficos e tabelas em", dst)
