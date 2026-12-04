#!/usr/bin/env python3
"""
VMTC report generator.

Reads the CSV files written by `vmtc experiment` and produces
  <dir>/figures/*.png   one graph per study listed in the proposal
  <dir>/dashboard.html  a self-contained page (graphs embedded) to open in a browser

usage:  python3 tools/report.py [results-dir]
needs:  python3, matplotlib (pip install matplotlib)
"""
import base64
import csv
import io
import os
import sys
from collections import defaultdict

import matplotlib
import matplotlib.ticker

matplotlib.use("Agg")
import matplotlib.pyplot as plt  # noqa: E402

# ---- theme ---------------------------------------------------------------------
BG, PANEL, TEXT, GRID = "#0b1020", "#121a33", "#e2e8f0", "#26304f"
TEAL, VIOLET, AMBER, RED, BLUE, GREEN, GREY = (
    "#2dd4bf", "#a78bfa", "#fbbf24", "#f87171", "#60a5fa", "#4ade80", "#94a3b8")
POLICY_COLOR = {"fifo": AMBER, "lru": TEAL, "clock": VIOLET, "opt": GREEN}
PATTERNS = {"fifo": "FIFO", "lru": "LRU", "clock": "Clock", "opt": "Optimal"}

plt.rcParams.update({
    "figure.facecolor": BG, "axes.facecolor": PANEL, "savefig.facecolor": BG,
    "axes.edgecolor": GRID, "axes.labelcolor": TEXT, "text.color": TEXT,
    "xtick.color": GREY, "ytick.color": GREY, "grid.color": GRID, "grid.linewidth": 0.8,
    "axes.grid": True, "axes.axisbelow": True, "font.size": 10.5, "axes.titlesize": 12.5,
    "axes.titleweight": "bold", "axes.titlecolor": TEXT, "legend.facecolor": PANEL,
    "legend.edgecolor": GRID, "legend.labelcolor": TEXT, "font.family": "DejaVu Sans",
    "axes.spines.top": False, "axes.spines.right": False,
})


def load(d, name):
    path = os.path.join(d, name + ".csv")
    if not os.path.exists(path):
        return None
    with open(path, newline="") as f:
        return list(csv.DictReader(f))


def save(fig, figdir, name):
    path = os.path.join(figdir, name + ".png")
    fig.savefig(path, dpi=150, bbox_inches="tight")
    plt.close(fig)
    print("  wrote", path)
    return path


def title(ax, text, sub=None):
    ax.set_title(text, loc="left", pad=16 if sub else 8)
    if sub:
        ax.text(0, 1.015, sub, transform=ax.transAxes, color=GREY, fontsize=9.5, va="bottom")


# ---- one function per figure ---------------------------------------------------
def fig_policies(rows, figdir):
    wls = list(dict.fromkeys(r["workload"] for r in rows))
    pols = list(dict.fromkeys(r["policy"] for r in rows))
    fig, ax = plt.subplots(figsize=(9, 4.6))
    w = 0.8 / len(pols)
    for i, p in enumerate(pols):
        vals = [100 * float(next(r["fault_rate"] for r in rows if r["workload"] == wl and r["policy"] == p)) for wl in wls]
        xs = [k + i * w - 0.4 + w / 2 for k in range(len(wls))]
        bars = ax.bar(xs, vals, w * 0.92, label=PATTERNS.get(p, p), color=POLICY_COLOR.get(p, GREY))
        for b, v in zip(bars, vals):
            ax.text(b.get_x() + b.get_width() / 2, v + 1, f"{v:.1f}", ha="center", fontsize=7.5, color=GREY)
    ax.set_xticks(range(len(wls)))
    ax.set_xticklabels(wls)
    ax.set_ylabel("page-fault rate (% of references)")
    ax.grid(axis="x", visible=False)
    ax.legend(ncol=len(pols), loc="upper right")
    title(ax, "Page-fault rate by replacement policy", "6 processes · 48 frames · global allocation · mean of several seeds")
    return save(fig, figdir, "policies")


def fig_tlb(rows, figdir):
    fig, ax = plt.subplots(figsize=(8, 4.5))
    cols = [TEAL, VIOLET, AMBER]
    for c, wl in zip(cols, dict.fromkeys(r["workload"] for r in rows)):
        pts = sorted((int(r["tlb_size"]), 100 * float(r["tlb_hit_ratio"])) for r in rows if r["workload"] == wl)
        pts = [p for p in pts if p[0] > 0]
        ax.plot([p[0] for p in pts], [p[1] for p in pts], "o-", color=c, label=wl, lw=2, ms=5)
    ax.set_xscale("log", base=2)
    ax.set_xticks([1, 2, 4, 8, 16, 32, 64, 128])
    ax.get_xaxis().set_major_formatter(matplotlib.ticker.ScalarFormatter())
    ax.set_xlabel("TLB entries")
    ax.set_ylabel("TLB hit ratio (%)")
    ax.set_ylim(0, 100)
    ax.legend(loc="lower right")
    title(ax, "TLB hit ratio versus TLB size", "fully associative, LRU, entries tagged with the process id")
    return save(fig, figdir, "tlb")


def fig_multiprog(rows, figdir):
    ns = sorted({int(r["nprocs"]) for r in rows})

    def series(ctl, key):
        return [float(next(r[key] for r in rows if int(r["nprocs"]) == n and r["control"] == ctl)) for n in ns]

    fig, axes = plt.subplots(1, 2, figsize=(12, 4.7))
    ax = axes[0]
    off, on = [100 * v for v in series("off", "cpu_util")], [100 * v for v in series("on", "cpu_util")]
    ax.plot(ns, off, "o-", color=RED, lw=2.2, ms=5, label="no thrashing control")
    ax.plot(ns, on, "o-", color=TEAL, lw=2.2, ms=5, label="working-set load control")
    peak = max(range(len(ns)), key=lambda i: off[i])
    ax.axvline(ns[peak], color=GREY, ls="--", lw=1)
    ax.annotate("thrashing begins", (ns[peak], off[peak]), xytext=(ns[peak] + 1.2, off[peak] + 4), color=AMBER,
                arrowprops=dict(arrowstyle="->", color=AMBER))
    ax.fill_between(ns, off, on, where=[b > a for a, b in zip(off, on)], color=TEAL, alpha=0.12)
    ax.set_xlabel("degree of multiprogramming (processes)")
    ax.set_ylabel("CPU utilisation (%)")
    ax.set_ylim(0, 100)
    ax.legend(loc="upper right")
    title(ax, "CPU utilisation versus degree of multiprogramming", "64 frames · every process has the same working set")

    ax = axes[1]

    def pos(key, ctl):          # a log axis cannot show zero (one process never waits for the CPU)
        pts = [(n, v) for n, v in zip(ns, series(ctl, key)) if v > 0]
        return [p[0] for p in pts], [p[1] for p in pts]

    ax.plot(*pos("avg_turnaround", "off"), "o-", color=RED, lw=2.2, ms=5, label="turnaround, no control")
    ax.plot(*pos("avg_turnaround", "on"), "o-", color=TEAL, lw=2.2, ms=5, label="turnaround, control")
    ax.plot(*pos("avg_wait", "off"), "s--", color=AMBER, lw=1.6, ms=4, label="CPU wait, no control")
    ax.plot(*pos("avg_wait", "on"), "s--", color=BLUE, lw=1.6, ms=4, label="CPU wait, control")
    ax.set_yscale("log")
    ax.set_xlabel("degree of multiprogramming (processes)")
    ax.set_ylabel("average time (ticks, log scale)")
    ax.legend(loc="upper left", fontsize=8.5)
    title(ax, "Turnaround and waiting time", "waiting = time in the ready queue")
    fig.tight_layout(w_pad=3)
    return save(fig, figdir, "multiprogramming")


def fig_alloc(rows, figdir):
    wls = list(dict.fromkeys(r["workload"] for r in rows))
    pols = list(dict.fromkeys(r["policy"] for r in rows))
    fig, axes = plt.subplots(1, 2, figsize=(12, 4.5))
    for ax, key, label, scale in ((axes[0], "fault_rate", "page-fault rate (%)", 100), (axes[1], "cpu_util", "CPU utilisation (%)", 100)):
        w = 0.8 / (2 * len(pols))
        for g, (alloc, hatch) in enumerate((("global", ""), ("local", "///"))):
            for i, p in enumerate(pols):
                vals = [scale * float(next(r[key] for r in rows if r["workload"] == wl and r["policy"] == p and r["alloc"] == alloc)) for wl in wls]
                xs = [k - 0.4 + (g * len(pols) + i) * w + w / 2 for k in range(len(wls))]
                ax.bar(xs, vals, w * 0.9, color=POLICY_COLOR.get(p, GREY), hatch=hatch, edgecolor=PANEL if not hatch else BG,
                       alpha=1.0 if g == 0 else 0.62)
        ax.set_xticks(range(len(wls)))
        ax.set_xticklabels(wls)
        ax.set_ylabel(label)
        ax.grid(axis="x", visible=False)
    handles = [plt.Rectangle((0, 0), 1, 1, color=POLICY_COLOR.get(p, GREY)) for p in pols]
    handles += [plt.Rectangle((0, 0), 1, 1, color=GREY), plt.Rectangle((0, 0), 1, 1, color=GREY, alpha=0.5, hatch="///")]
    labels = [PATTERNS.get(p, p) for p in pols] + ["global", "local (hatched)"]
    axes[1].legend(handles, labels, ncol=2, fontsize=8.5, loc="upper right")
    title(axes[0], "Global versus local frame allocation", "48 frames · 6 processes")
    title(axes[1], "Effect on CPU utilisation", "local = equal fixed share per process")
    fig.tight_layout(w_pad=3)
    return save(fig, figdir, "allocation")


def fig_belady(rows, figdir):
    fr = [int(r["frames"]) for r in rows]
    fig, ax = plt.subplots(figsize=(8, 4.6))
    for p in ("fifo", "lru", "clock", "opt"):
        if p in rows[0]:
            ax.plot(fr, [int(r[p]) for r in rows], "o-", color=POLICY_COLOR[p], lw=2.2, ms=6, label=PATTERNS[p])
    f = [int(r["fifo"]) for r in rows]
    for i in range(1, len(f)):
        if f[i] > f[i - 1]:
            ax.annotate(f"Belady's anomaly:\n{f[i - 1]} -> {f[i]} faults with more frames", (fr[i], f[i]),
                        xytext=(fr[i] + 0.6, f[i] + 1.6), color=AMBER, fontsize=9,
                        arrowprops=dict(arrowstyle="->", color=AMBER))
    ax.set_xlabel("number of frames")
    ax.set_ylabel("page faults")
    ax.set_xticks(fr)
    ax.set_ylim(0, 14)
    ax.legend(loc="upper right")
    title(ax, "Belady's anomaly", "reference string 1 2 3 4 1 2 5 1 2 3 4 5")
    return save(fig, figdir, "belady")


def smooth(v, k):
    """centred moving average (k samples) so a 500k-tick run stays readable"""
    if k <= 1:
        return v
    out = []
    for i in range(len(v)):
        lo, hi = max(0, i - k // 2), min(len(v), i + k // 2 + 1)
        out.append(sum(v[lo:hi]) / (hi - lo))
    return out


def fig_timeline(d, figdir):
    off, on = load(d, "timeline_off"), load(d, "timeline_on")
    if not off or not on:
        return None
    ev_on = load(d, "events_on") or []
    fig, axes = plt.subplots(3, 1, figsize=(11, 8.4), sharex=True)
    tmax = max(int(off[-1]["tick"]), int(on[-1]["tick"]))
    for data, color, name in ((off, RED, "no control"), (on, TEAL, "load control")):
        t = [int(r["tick"]) for r in data]
        k = max(1, len(data) // 70)
        for ax, key, scale in ((axes[0], "util", 100), (axes[1], "pff", 100)):
            raw = [scale * float(r[key]) for r in data]
            ax.plot(t, raw, color=color, lw=0.7, alpha=0.22)
            ax.plot(t, smooth(raw, k), color=color, lw=2.4, label=name)
    axes[0].set_ylabel("CPU utilisation (%)")
    axes[0].set_ylim(0, 100)
    axes[0].legend(loc="upper right", ncol=2)
    axes[1].set_ylim(0, 100)
    axes[1].axhline(5, color=AMBER, ls="--", lw=1)
    axes[1].text(tmax * 0.01, 9, "PFF high-water mark (5 faults / 100 refs)", color=AMBER, ha="left", fontsize=8.5)
    axes[1].set_ylabel("page faults / 100 refs")
    t = [int(r["tick"]) for r in on]
    axes[2].step(t, [int(r["active"]) for r in on], where="post", color=TEAL, lw=2, label="active, load control")
    axes[2].step(t, [int(r["suspended"]) for r in on], where="post", color=VIOLET, lw=2, label="suspended, load control")
    t0 = [int(r["tick"]) for r in off]
    axes[2].step(t0, [int(r["active"]) for r in off], where="post", color=RED, lw=1.8, ls="--", label="active, no control")
    axes[2].set_ylim(0, 9.5)
    for e in ev_on:
        c = RED if e["action"] == "suspend" else GREEN
        for ax in axes:
            ax.axvline(int(e["tick"]), color=c, alpha=0.22, lw=1)
    axes[2].set_ylabel("processes")
    axes[2].set_xlabel("simulated time (ticks)")
    axes[2].legend(loc="lower right", fontsize=8.5)
    title(axes[0], "Thrashing timeline: detection, control action and recovery",
          "8 processes, total working set 1.8x memory · thin lines raw samples, thick lines smoothed · "
          "red verticals = suspend, green = resume")
    fig.tight_layout(h_pad=1.2)
    return save(fig, figdir, "timeline")


def fig_pagetables(rows, figdir):
    wls = list(dict.fromkeys(r["workload"] for r in rows))
    fig, ax = plt.subplots(figsize=(8, 4.5))
    w = 0.38
    for i, (pt, c) in enumerate((("flat", AMBER), ("twolevel", TEAL))):
        vals = [int(next(r["bytes"] for r in rows if r["workload"] == wl and r["pt"] == pt)) / 1024 for wl in wls]
        bars = ax.bar([k + (i - 0.5) * w for k in range(len(wls))], vals, w * 0.92, color=c,
                      label="single-level" if pt == "flat" else "two-level")
        for b, v in zip(bars, vals):
            ax.text(b.get_x() + b.get_width() / 2, v * 1.15, f"{v:,.0f}", ha="center", fontsize=8, color=GREY)
    ax.set_yscale("log")
    ax.set_xticks(range(len(wls)))
    ax.set_xticklabels(wls)
    ax.set_ylabel("page-table memory (KiB, log scale)")
    ax.grid(axis="x", visible=False)
    ax.legend(loc="upper left")
    title(ax, "Page-table memory: single-level versus two-level",
          "two-level pays off only for large, sparsely used address spaces")
    return save(fig, figdir, "pagetables")


# ---- dashboard ---------------------------------------------------------------------
def b64(path):
    with open(path, "rb") as f:
        return base64.b64encode(f.read()).decode()


def kpis(d):
    out = []
    mp = load(d, "multiprog")
    if mp:
        ns = sorted({int(r["nprocs"]) for r in mp})
        off = {int(r["nprocs"]): float(r["cpu_util"]) for r in mp if r["control"] == "off"}
        on = {int(r["nprocs"]): float(r["cpu_util"]) for r in mp if r["control"] == "on"}
        peak_n = max(off, key=off.get)
        out.append((f"{100 * off[peak_n]:.0f}%", f"peak CPU utilisation without control (at {peak_n} processes)", TEAL))
        out.append((f"{100 * off[ns[-1]]:.0f}%", f"…collapsing to this at {ns[-1]} processes: thrashing", RED))
        out.append((f"{100 * on[ns[-1]]:.0f}%", f"with load control at {ns[-1]} processes", GREEN))
    bl = load(d, "belady")
    if bl:
        f = [int(r["fifo"]) for r in bl]
        for i in range(1, len(f)):
            if f[i] > f[i - 1]:
                out.append((f"{f[i - 1]}→{f[i]}", "FIFO faults when frames go 3→4 (Belady's anomaly)", AMBER))
                break
    pt = load(d, "pagetables")
    if pt:
        sp = {r["pt"]: int(r["bytes"]) for r in pt if r["workload"] == "sparse"}
        if "flat" in sp and "twolevel" in sp:
            out.append((f"{sp['flat'] / sp['twolevel']:.0f}×", "less page-table memory with two-level tables (sparse spaces)", VIOLET))
    return out


def policy_table(d):
    rows = load(d, "policies")
    if not rows:
        return ""
    wls = list(dict.fromkeys(r["workload"] for r in rows))
    pols = list(dict.fromkeys(r["policy"] for r in rows))
    h = "<table><tr><th>workload</th>" + "".join(f"<th>{PATTERNS.get(p, p)}</th>" for p in pols) + "</tr>"
    for wl in wls:
        vals = {p: float(next(r["fault_rate"] for r in rows if r["workload"] == wl and r["policy"] == p)) * 100 for p in pols}
        best = min(vals.values())
        h += f"<tr><td>{wl}</td>" + "".join(
            f'<td class="{"best" if abs(vals[p] - best) < 1e-9 else ""}">{vals[p]:.2f}%</td>' for p in pols) + "</tr>"
    return h + "</table>"


SECTIONS = [
    ("multiprogramming", "CPU utilisation versus degree of multiprogramming",
     "Without control the CPU is busiest with a few processes; adding more makes every process lose its working set and the system "
     "spends its time paging. With the working-set load controller the extra processes wait outside memory and utilisation stays flat."),
    ("timeline", "Thrashing timeline",
     "The monitor samples page-fault frequency and the working-set sizes. When demand exceeds memory <i>and</i> faults are frequent, the "
     "controller suspends a process (red); when the pressure is gone it resumes one (green). Hysteresis avoids oscillation."),
    ("policies", "Page replacement policies",
     "Optimal is the unreachable lower bound. LRU and Clock follow it closely on workloads with locality; FIFO is clearly worse. "
     "On loops larger than memory, LRU, FIFO and Clock all fault on every reference (sequential flooding) while Optimal does not."),
    ("belady", "Belady's anomaly", "FIFO (and its cousin Clock) can fault more with more frames. LRU and Optimal are stack algorithms and cannot."),
    ("tlb", "TLB hit ratio", "A handful of entries already captures most of the locality; returns diminish beyond the working-set size."),
    ("allocation", "Global versus local allocation",
     "Local allocation isolates processes but wastes frames when demand is unequal; global allocation lets pressure from one process hurt the others."),
    ("pagetables", "Page-table memory", "A two-level table has a fixed cost per touched 4 MiB region, so it loses on tiny spaces and wins by orders of magnitude on sparse ones."),
]


def dashboard(d, figdir, made):
    cards = "".join(
        f'<div class="card" style="--c:{c}"><div class="num">{n}</div><div class="lab">{l}</div></div>' for n, l, c in kpis(d))
    body = ""
    for key, head, text in SECTIONS:
        if key in made:
            extra = policy_table(d) if key == "policies" else ""
            body += f'<section><h2>{head}</h2><p>{text}</p><img alt="{head}" src="data:image/png;base64,{b64(made[key])}">{extra}</section>'
    html = f"""<!doctype html><html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>VMTC results</title><style>
:root{{--bg:#0b1020;--panel:#121a33;--text:#e2e8f0;--mut:#94a3b8;--line:#26304f;--teal:#2dd4bf;--violet:#a78bfa}}
*{{box-sizing:border-box}}body{{margin:0;background:var(--bg);color:var(--text);font:16px/1.6 system-ui,-apple-system,"Segoe UI",sans-serif}}
header{{padding:56px 24px 28px;max-width:1100px;margin:auto}}
h1{{font-size:clamp(28px,5vw,44px);margin:0;background:linear-gradient(90deg,var(--teal),var(--violet));-webkit-background-clip:text;background-clip:text;color:transparent;letter-spacing:-.5px}}
header p{{color:var(--mut);margin:.4em 0 0;max-width:62ch}}
main{{max-width:1100px;margin:auto;padding:0 24px 64px}}
.cards{{display:grid;grid-template-columns:repeat(auto-fit,minmax(210px,1fr));gap:14px;margin:8px 0 36px}}
.card{{background:var(--panel);border:1px solid var(--line);border-left:4px solid var(--c);border-radius:12px;padding:16px 18px}}
.num{{font-size:34px;font-weight:700;color:var(--c);line-height:1.1}}.lab{{color:var(--mut);font-size:13.5px;margin-top:6px}}
section{{background:var(--panel);border:1px solid var(--line);border-radius:16px;padding:22px 22px 18px;margin:0 0 22px}}
h2{{margin:0 0 6px;font-size:20px}}section p{{color:var(--mut);margin:0 0 14px;max-width:80ch;font-size:15px}}
img{{width:100%;height:auto;border-radius:10px;display:block}}
table{{width:100%;border-collapse:collapse;margin-top:16px;font-size:14px}}th,td{{padding:8px 10px;border-bottom:1px solid var(--line);text-align:right}}
th:first-child,td:first-child{{text-align:left}}th{{color:var(--teal);font-weight:600}}td.best{{color:#4ade80;font-weight:700}}
footer{{text-align:center;color:var(--mut);font-size:13px;padding:0 0 40px}}
</style></head><body><header><h1>VMTC · experiment results</h1>
<p>Virtual memory manager with thrashing control and the working-set model. Every figure below was produced by <code>vmtc experiment</code> and <code>tools/report.py</code>.</p></header>
<main><div class="cards">{cards}</div>{body}</main><footer>generated from results/</footer></body></html>"""
    path = os.path.join(d, "dashboard.html")
    with open(path, "w", encoding="utf-8") as f:
        f.write(html)
    print("  wrote", path)


def main():
    d = sys.argv[1] if len(sys.argv) > 1 else "results"
    if not os.path.isdir(d):
        sys.exit(f"no results directory '{d}'. Run `./bin/vmtc experiment` first (or `make report`).")
    figdir = os.path.join(d, "figures")
    os.makedirs(figdir, exist_ok=True)
    print("drawing figures")
    made = {}
    jobs = (("policies", "policies", fig_policies), ("tlb", "tlb", fig_tlb), ("multiprogramming", "multiprog", fig_multiprog),
            ("allocation", "alloc", fig_alloc), ("belady", "belady", fig_belady), ("pagetables", "pagetables", fig_pagetables))
    for key, csvname, fn in jobs:
        rows = load(d, csvname)
        if rows:
            made[key] = fn(rows, figdir)
        else:
            print(f"  skipped {key} (no {csvname}.csv)")
    p = fig_timeline(d, figdir)
    if p:
        made["timeline"] = p
    dashboard(d, figdir, made)
    print(f"open {os.path.join(d, 'dashboard.html')} in a browser")


if __name__ == "__main__":
    main()
