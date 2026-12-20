"""Verifica invariantes y genera tablas resumen de todos los experimentos (solo stdlib).

Lee los CSVs exportados por `make experiments` en `results/` y `results/with_planned/`,
comprueba la consistencia matemática de los algoritmos y muestra tablas Markdown listas
para la memoria PDF (guardándolas también en `results/summary_tables.md`).
"""

import argparse
import csv
import math
import os
import sys


def read_csv(path):
    if not os.path.isfile(path):
        raise FileNotFoundError(f"Falta el fichero esperado: {path}")
    with open(path, "r", encoding="utf-8", newline="") as f:
        return list(csv.DictReader(f))


def parse_bool(val):
    return str(val).strip().lower() in {"1", "true", "yes", "si", "sí"}


def check_invariants(results_dir, planned_dir):
    checks = []

    def record(name, ok, detail=""):
        checks.append((name, ok, detail))

    mst_rows = read_csv(os.path.join(results_dir, "mst_results.csv"))
    vuln_rows = read_csv(os.path.join(results_dir, "vulnerability.csv"))
    bench_rows = read_csv(os.path.join(results_dir, "benchmarks.csv"))
    routes_active = read_csv(os.path.join(results_dir, "routes.csv"))
    routes_planned = read_csv(os.path.join(planned_dir, "routes.csv"))
    bridges_active = read_csv(os.path.join(results_dir, "bridges.csv"))
    aps_active = read_csv(os.path.join(results_dir, "articulation_points.csv"))

    # 1. MST: Kruskal == Prim O(V^2) == Prim heap y edges_used == V - C
    by_ds_metric = {}
    for r in mst_rows:
        by_ds_metric.setdefault((r["dataset"], r["metric"]), {})[r["algorithm"]] = r

    baseline_comp = {}
    for r in vuln_rows:
        if r["scenario"] == "Baseline":
            baseline_comp[r["dataset"]] = int(r["components"])

    node_counts = {}
    for r in bench_rows:
        node_counts[r["dataset"]] = int(r["num_nodes"])

    for (ds, metric), algos in sorted(by_ds_metric.items()):
        costs = [float(algos[a]["total_cost"]) for a in ("Kruskal", "Prim_O(V2)", "Prim_heap")]
        edges = [int(algos[a]["edges_used"]) for a in ("Kruskal", "Prim_O(V2)", "Prim_heap")]
        same_cost = max(costs) - min(costs) < 1e-3
        expected_edges = node_counts[ds] - baseline_comp[ds]
        record(
            f"MST [{ds}, {metric}]: coinciden los 3 algoritmos",
            same_cost,
            f"costes={costs}",
        )
        record(
            f"MST [{ds}, {metric}]: aristas == V - C",
            all(e == expected_edges for e in edges),
            f"usadas={edges}, esperado={expected_edges}",
        )

    # 2. Rutas: Dijkstra_O(V2) == Dijkstra_heap en todas las rutas alcanzables
    for ds_name, rrows in (("active", routes_active), ("with_planned", routes_planned)):
        by_pair = {}
        for r in rrows:
            by_pair.setdefault(r["pair_label"], {})[r["scenario"]] = r
        ok_all = True
        bad_detail = []
        for pair, scen in sorted(by_pair.items()):
            dl = scen.get("dijkstra_linear")
            dp = scen.get("primary")
            if not dl or not dp:
                ok_all = False
                bad_detail.append(f"{pair}: faltan filas")
                continue
            r1 = parse_bool(dl["reachable"])
            r2 = parse_bool(dp["reachable"])
            if r1 != r2 or (r1 and abs(float(dl["total_ms"]) - float(dp["total_ms"])) >= 1e-3):
                ok_all = False
                bad_detail.append(f"{pair}: {dl['total_ms']} vs {dp['total_ms']}")
        record(
            f"Rutas [{ds_name}]: Dijkstra O(V^2) == Dijkstra heap",
            ok_all,
            "; ".join(bad_detail) if bad_detail else f"{len(by_pair)} pares OK",
        )

    # 3. Vulnerabilidad: quitar k puentes aumenta en exactamente k las componentes conexas
    vuln_map = {(r["dataset"], r["scenario"]): r for r in vuln_rows}
    for ds in sorted(baseline_comp):
        base = baseline_comp[ds]
        for scen in ("Sin puentes unicos", "Sin todos puentes"):
            row = vuln_map.get((ds, scen))
            if not row:
                continue
            rem = int(row["removed_edges"])
            comp = int(row["components"])
            record(
                f"Puentes [{ds}, {scen}]: C_final == C_base + puentes",
                comp == base + rem,
                f"{comp} vs {base}+{rem}",
            )

    # 4. Archivos no vacíos
    record(
        "Exportaciones active completas (puentes y AP)",
        len(bridges_active) > 0 and len(aps_active) > 0,
        f"puentes={len(bridges_active)}, AP={len(aps_active)}",
    )
    record(
        "Tiempos no negativos en benchmarks",
        all(float(r["avg_time_ms"]) >= 0.0 for r in bench_rows),
        f"{len(bench_rows)} filas",
    )

    return checks


def build_markdown_summary(results_dir, planned_dir):
    mst_rows = read_csv(os.path.join(results_dir, "mst_results.csv"))
    vuln_rows = read_csv(os.path.join(results_dir, "vulnerability.csv"))
    bench_rows = read_csv(os.path.join(results_dir, "benchmarks.csv"))
    routes_active = read_csv(os.path.join(results_dir, "routes.csv"))
    routes_planned = read_csv(os.path.join(planned_dir, "routes.csv"))

    lines = []
    lines.append("# Resumen de Experimentos y Benchmarks")
    lines.append("")

    # Tabla 1: Rutas active vs with_planned
    lines.append("## 1. Caminos mínimos y resiliencia (`active` vs `with_planned`)")
    lines.append("")
    lines.append(
        "| Ruta | Escenario | BFS (saltos / ms) | Dijkstra óptima (saltos / km / ms) | "
        "Respaldo (ms) | Δms |"
    )
    lines.append("| --- | --- | --- | --- | --- | --- |")

    for ds_name, rrows in (("active", routes_active), ("with_planned", routes_planned)):
        by_pair = {}
        for r in rrows:
            by_pair.setdefault(r["pair_label"], {})[r["scenario"]] = r
        for pair in dict.fromkeys(r["pair_label"] for r in rrows):
            bfs = by_pair[pair]["bfs"]
            pri = by_pair[pair]["primary"]
            bak = by_pair[pair]["backup"]
            bfs_str = f"{bfs['hops']} / {float(bfs['total_ms']):.3f}"
            pri_str = (
                f"{pri['hops']} / {float(pri['total_km']):.2f} / "
                f"{float(pri['total_ms']):.3f}"
            )
            if parse_bool(bak["reachable"]):
                delta = float(bak["total_ms"]) - float(pri["total_ms"])
                bak_str = f"{float(bak['total_ms']):.3f}"
                delta_str = f"+{delta:.3f}"
            else:
                bak_str = "DESCONECTADO"
                delta_str = "∞"
            lines.append(f"| {pair} | `{ds_name}` | {bfs_str} | {pri_str} | {bak_str} | {delta_str} |")

    lines.append("")
    # Tabla 2: MST / MSF
    lines.append("## 2. Infraestructura mínima (MST / MSF)")
    lines.append("")
    lines.append("| Dataset | Métrica | Algoritmo | Coste total | Aristas | Conexo | Tiempo (ms) |")
    lines.append("| --- | --- | --- | --- | --- | --- | --- |")
    for r in mst_rows:
        conexo = "Sí" if parse_bool(r["is_spanning"]) else "No"
        lines.append(
            f"| `{r['dataset']}` | {r['metric']} | {r['algorithm']} | "
            f"{float(r['total_cost']):.2f} | {r['edges_used']} | {conexo} | "
            f"{float(r['time_ms']):.4f} |"
        )

    lines.append("")
    # Tabla 3: Vulnerabilidad
    lines.append("## 3. Vulnerabilidad y fragmentación")
    lines.append("")
    lines.append("| Dataset | Escenario | Aristas eliminadas | Componentes | Comp. gigante | % total |")
    lines.append("| --- | --- | --- | --- | --- | --- |")
    for r in vuln_rows:
        lines.append(
            f"| `{r['dataset']}` | {r['scenario']} | {r['removed_edges']} | "
            f"{r['components']} | {r['largest_component']} | {float(r['largest_pct']):.2f}% |"
        )

    lines.append("")
    # Tabla 4: Benchmarks y speedups
    lines.append("## 4. Benchmarks de tiempo (media de repeticiones)")
    lines.append("")
    bench_map = {}
    meta_map = {}
    for r in bench_rows:
        ds = r["dataset"]
        bench_map.setdefault(ds, {})[r["algorithm"]] = float(r["avg_time_ms"])
        meta_map[ds] = (r["num_nodes"], r["num_edges"], r["reps"])

    algos = list(dict.fromkeys(r["algorithm"] for r in bench_rows))
    datasets = list(dict.fromkeys(r["dataset"] for r in bench_rows))
    header = "| Algoritmo | " + " | ".join(
        f"`{ds}` (V={meta_map[ds][0]}, E={meta_map[ds][1]}) ms" for ds in datasets
    ) + " |"
    sep = "| --- | " + " | ".join("---" for _ in datasets) + " |"
    lines.append(header)
    lines.append(sep)
    for algo in algos:
        vals = " | ".join(f"{bench_map[ds].get(algo, math.nan):.4f}" for ds in datasets)
        lines.append(f"| {algo} | {vals} |")

    lines.append("")
    lines.append("### Speedups: versión lineal $O(V^2)$ vs. cola de prioridad $O((V+E)\\log V)$")
    lines.append("")
    for ds in datasets:
        d_lin = bench_map[ds].get("Dijkstra_O(V2)", 0.0)
        d_pq = bench_map[ds].get("Dijkstra_heap", 0.0)
        p_lin = bench_map[ds].get("Prim_O(V2)", 0.0)
        p_pq = bench_map[ds].get("Prim_heap", 0.0)
        d_sp = (d_lin / d_pq) if d_pq > 0 else 0.0
        p_sp = (p_lin / p_pq) if p_pq > 0 else 0.0
        lines.append(
            f"- **`{ds}`:** Dijkstra heap **{d_sp:.1f}×** más rápida "
            f"({d_lin:.4f} ms → {d_pq:.4f} ms) | Prim heap **{p_sp:.1f}×** más rápida "
            f"({p_lin:.4f} ms → {p_pq:.4f} ms)"
        )

    lines.append("")
    return "\n".join(lines)


def main():
    parser = argparse.ArgumentParser(
        description="Verifica invariantes y genera tablas resumen de experimentos."
    )
    parser.add_argument("--results-dir", default="results")
    parser.add_argument("--planned-dir", default="results/with_planned")
    parser.add_argument("--out-md", default="results/summary_tables.md")
    args = parser.parse_args()

    checks = check_invariants(args.results_dir, args.planned_dir)
    failed = [c for c in checks if not c[1]]

    print("=== Verificación automática de invariantes ===")
    for name, ok, detail in checks:
        status = "OK  " if ok else "FAIL"
        suffix = f" ({detail})" if detail else ""
        print(f"  [{status}] {name}{suffix}")

    if failed:
        print(f"\nERROR: fallaron {len(failed)} comprobaciones.", file=sys.stderr)
        sys.exit(1)

    md = build_markdown_summary(args.results_dir, args.planned_dir)
    os.makedirs(os.path.dirname(args.out_md) or ".", exist_ok=True)
    with open(args.out_md, "w", encoding="utf-8") as f:
        f.write(md)

    print(f"\nTodas las comprobaciones ({len(checks)}/{len(checks)}) pasaron.")
    print(f"Tablas guardadas en '{args.out_md}'.\n")
    print(md)


if __name__ == "__main__":
    main()
