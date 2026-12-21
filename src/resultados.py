"""Verifica invariantes, genera tablas resumen y renderiza mapas/gráficas en español (Persona B).

Lee los ficheros procesados por `src/procesar_datos.py` y los CSVs exportados por
`src/main.cpp` en `results/` (y opcionalmente `results/with_planned/`).

Modos de ejecución (`--mode`):
  - all     : verifica invariantes, guarda tablas Markdown y genera todas las figuras.
  - summary : solo verifica invariantes y genera `results/summary_tables.md` (sin matplotlib).
  - figures : solo genera mapas y gráficas PNG en `results/figures/`.
"""

import argparse
import csv
import json
import math
import os
import re
import sys

REGIONS = {
    "world": (-180.0, 180.0, -65.0, 82.0),
    "europe": (-15.0, 40.0, 32.0, 72.0),
    "atlantic": (-95.0, 20.0, -45.0, 65.0),
    "mediterranean": (-10.0, 42.0, 28.0, 48.0),
    "indo-pacific": (35.0, 180.0, -48.0, 52.0),
}

REGION_LABELS = {
    "world": "Mundial",
    "europe": "Europa",
    "atlantic": "Atlántico",
    "mediterranean": "Mediterráneo",
    "indo-pacific": "Indo-Pacífico",
}

DATASET_LABELS = {
    "submarine": "Red submarina",
    "active": "Red activa",
    "with_planned": "Con planificados",
}

ALGO_LABELS = {
    "BFS": "BFS",
    "Dijkstra_O(V2)": "Dijkstra O(V²)",
    "Dijkstra_heap": "Dijkstra (heap)",
    "Kruskal": "Kruskal",
    "Prim_O(V2)": "Prim O(V²)",
    "Prim_heap": "Prim (heap)",
    "Componentes": "Componentes conexas",
    "Tarjan_AP": "Tarjan (puntos art.)",
    "Tarjan_Puentes": "Tarjan (puentes)",
}

ROUTE_SCENARIO_LABELS = {
    "bfs": "BFS (mín. saltos)",
    "dijkstra_linear": "Dijkstra O(V²)",
    "primary": "Dijkstra (ruta óptima)",
    "backup": "Ruta de respaldo (tras corte)",
}

PAIR_LABELS = {
    "Bilbao-Singapur": "Bilbao–Singapur",
    "Espana-EEUU": "España–EE. UU.",
    "Europa-Brasil": "Europa–Brasil",
    "Japon-EEUU": "Japón–EE. UU.",
    "Marsella-Sydney": "Marsella–Sídney",
}

METRIC_LABELS = {
    "km": "Distancia (km)",
    "ms": "Latencia (ms)",
}

COLOR_BG = "#f4f7fa"
COLOR_GRID = "#cbd5e1"
COLOR_COAST = "#94a3b8"
COLOR_EDGE_BASE = "#94a3b8"
COLOR_EDGE_MST = "#1d4ed8"
COLOR_EDGE_BRIDGE = "#dc2626"
COLOR_EDGE_BRIDGE_MULTI = "#f87171"
COLOR_ROUTE_PRIMARY = "#16a34a"
COLOR_ROUTE_BACKUP = "#ea580c"
COLOR_ROUTE_BFS = "#7c3aed"
COLOR_NODE = "#1e293b"

PALETTE = [
    "#2563eb",
    "#ea580c",
    "#16a34a",
    "#dc2626",
    "#7c3aed",
    "#0891b2",
    "#ca8a04",
    "#db2777",
    "#475569",
]


# ==============================================================================
# Utilidades comunes de lectura y formato
# ==============================================================================


def parse_bool(value):
    return str(value).strip().lower() in {"1", "true", "yes", "si", "sí"}


def load_csv_rows(path, required=False):
    if not os.path.isfile(path):
        if required:
            raise FileNotFoundError(f"Falta el fichero esperado: {path}")
        return None
    with open(path, "r", encoding="utf-8", newline="") as f:
        return list(csv.DictReader(f))


def load_nodes(nodes_tsv):
    nodes = {}
    with open(nodes_tsv, "r", encoding="utf-8", newline="") as f:
        reader = csv.DictReader(f, delimiter="\t")
        for row in reader:
            nid = int(row["id"])
            nodes[nid] = {
                "slug": row.get("slug", ""),
                "name": row.get("name", f"nodo_{nid}"),
                "country": row.get("country", "Desconocido"),
                "lat": float(row["lat"]),
                "lon": float(row["lon"]),
            }
    return nodes


def load_edges(edges_tsv):
    edges = []
    with open(edges_tsv, "r", encoding="utf-8", newline="") as f:
        reader = csv.DictReader(f, delimiter="\t")
        for row in reader:
            edges.append(
                {
                    "u": int(row["u"]),
                    "v": int(row["v"]),
                    "km": float(row["km"]),
                    "ms": float(row["ms"]),
                    "cable_count": int(row.get("cable_count", 1)),
                    "cables": row.get("cables", ""),
                }
            )
    return edges


def format_dataset(ds):
    return DATASET_LABELS.get(ds, ds.replace("_", " ").capitalize())


def format_algo(algo):
    return ALGO_LABELS.get(algo, algo.replace("_", " "))


def format_pair(pair, multiline=False):
    label = PAIR_LABELS.get(pair, pair.replace("_", " "))
    if multiline and "–" in label:
        parts = label.split("–", 1)
        return f"{parts[0]}–\n{parts[1]}"
    return label


def format_vuln_scenario(scen, multiline=True):
    s = scen.strip()
    if s.lower() == "baseline":
        return "Red original"
    if s.lower() == "sin puentes unicos":
        return "Sin puentes\núnicos" if multiline else "Sin puentes únicos"
    if s.lower() == "sin todos puentes":
        return "Sin todos\nlos puentes" if multiline else "Sin todos los puentes"
    m = re.match(r"sin top-(\d+)\s+ap", s, flags=re.IGNORECASE)
    if m:
        return (
            f"Sin top-{m.group(1)}\npuntos art."
            if multiline
            else f"Sin top-{m.group(1)} puntos de articulación"
        )
    return s


def format_compact_cost(val):
    if val >= 10000:
        return f"{val / 1000.0:.1f}k"
    if val >= 100:
        return f"{val:.0f}"
    return f"{val:.1f}"


def format_lon_tick(val, _pos=None):
    if abs(val) < 1e-6:
        return "0°"
    return f"{abs(val):.0f}°E" if val > 0 else f"{abs(val):.0f}°O"


def format_lat_tick(val, _pos=None):
    if abs(val) < 1e-6:
        return "0°"
    return f"{abs(val):.0f}°N" if val > 0 else f"{abs(val):.0f}°S"


# ==============================================================================
# Parte 1 — Verificación de invariantes y tablas resumen en Markdown
# ==============================================================================


def check_invariants(results_dir, planned_dir):
    checks = []

    def record(name, ok, detail=""):
        checks.append((name, ok, detail))

    mst_rows = load_csv_rows(os.path.join(results_dir, "mst_results.csv"), required=True)
    vuln_rows = load_csv_rows(os.path.join(results_dir, "vulnerability.csv"), required=True)
    bench_rows = load_csv_rows(os.path.join(results_dir, "benchmarks.csv"), required=True)
    routes_active = load_csv_rows(os.path.join(results_dir, "routes.csv"), required=True)
    routes_planned = load_csv_rows(os.path.join(planned_dir, "routes.csv"), required=False)
    bridges_active = load_csv_rows(os.path.join(results_dir, "bridges.csv"), required=False)
    aps_active = load_csv_rows(os.path.join(results_dir, "articulation_points.csv"), required=False)

    # 1. MST: Kruskal == Prim O(V^2) == Prim heap y edges_used == V - C
    by_ds_metric = {}
    for r in mst_rows:
        by_ds_metric.setdefault((r["dataset"], r["metric"]), {})[r["algorithm"]] = r

    baseline_comp = {}
    for r in vuln_rows:
        if r["scenario"] == "Baseline":
            baseline_comp[r["dataset"]] = int(r["components"])

    node_counts = {r["dataset"]: int(r["num_nodes"]) for r in bench_rows}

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
    route_sets = [("active", routes_active)]
    if routes_planned is not None:
        route_sets.append(("with_planned", routes_planned))

    for ds_name, rrows in route_sets:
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

    # 4. Integridad de exportaciones y tiempos
    if bridges_active is not None and aps_active is not None:
        record(
            "Exportaciones completas (puentes y puntos de articulación)",
            True,
            f"puentes={len(bridges_active)}, AP={len(aps_active)}",
        )
    record(
        "Tiempos no negativos en benchmarks",
        all(float(r["avg_time_ms"]) >= 0.0 for r in bench_rows),
        f"{len(bench_rows)} filas",
    )

    return checks


def build_markdown_summary(results_dir, planned_dir):
    mst_rows = load_csv_rows(os.path.join(results_dir, "mst_results.csv"), required=True)
    vuln_rows = load_csv_rows(os.path.join(results_dir, "vulnerability.csv"), required=True)
    bench_rows = load_csv_rows(os.path.join(results_dir, "benchmarks.csv"), required=True)
    routes_active = load_csv_rows(os.path.join(results_dir, "routes.csv"), required=True)
    routes_planned = load_csv_rows(os.path.join(planned_dir, "routes.csv"), required=False)

    lines = ["# Resumen de Experimentos y Benchmarks", ""]

    # Tabla 1: Rutas
    title_routes = (
        "## 1. Caminos mínimos y resiliencia (`Red activa` vs `Con planificados`)"
        if routes_planned is not None
        else "## 1. Caminos mínimos y resiliencia"
    )
    lines.extend(
        [
            title_routes,
            "",
            "| Ruta | Escenario | BFS (saltos / ms) | Dijkstra óptima (saltos / km / ms) | "
            "Respaldo (ms) | Δms |",
            "| --- | --- | --- | --- | --- | --- |",
        ]
    )

    route_sets = [("active", routes_active)]
    if routes_planned is not None:
        route_sets.append(("with_planned", routes_planned))

    for ds_name, rrows in route_sets:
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
            lines.append(
                f"| {format_pair(pair)} | {format_dataset(ds_name)} | {bfs_str} | "
                f"{pri_str} | {bak_str} | {delta_str} |"
            )

    # Tabla 2: MST / MSF
    lines.extend(
        [
            "",
            "## 2. Infraestructura mínima (MST / MSF)",
            "",
            "| Conjunto de datos | Métrica | Algoritmo | Coste total | Aristas | Conexo | Tiempo (ms) |",
            "| --- | --- | --- | --- | --- | --- | --- |",
        ]
    )
    for r in mst_rows:
        conexo = "Sí" if parse_bool(r["is_spanning"]) else "No"
        lines.append(
            f"| {format_dataset(r['dataset'])} | {r['metric']} | {format_algo(r['algorithm'])} | "
            f"{float(r['total_cost']):.2f} | {r['edges_used']} | {conexo} | "
            f"{float(r['time_ms']):.4f} |"
        )

    # Tabla 3: Vulnerabilidad
    lines.extend(
        [
            "",
            "## 3. Vulnerabilidad y fragmentación",
            "",
            "| Conjunto de datos | Escenario | Aristas eliminadas | Componentes | Comp. gigante | % total |",
            "| --- | --- | --- | --- | --- | --- |",
        ]
    )
    for r in vuln_rows:
        lines.append(
            f"| {format_dataset(r['dataset'])} | {format_vuln_scenario(r['scenario'], multiline=False)} | "
            f"{r['removed_edges']} | {r['components']} | {r['largest_component']} | "
            f"{float(r['largest_pct']):.2f}% |"
        )

    # Tabla 4: Benchmarks y aceleración
    lines.extend(["", "## 4. Benchmarks de tiempo (media de repeticiones)", ""])
    bench_map = {}
    meta_map = {}
    for r in bench_rows:
        ds = r["dataset"]
        bench_map.setdefault(ds, {})[r["algorithm"]] = float(r["avg_time_ms"])
        meta_map[ds] = (r["num_nodes"], r["num_edges"], r["reps"])

    algos = list(dict.fromkeys(r["algorithm"] for r in bench_rows))
    datasets = list(dict.fromkeys(r["dataset"] for r in bench_rows))
    header = (
        "| Algoritmo | "
        + " | ".join(
            f"{format_dataset(ds)} (V={meta_map[ds][0]}, E={meta_map[ds][1]}) ms"
            for ds in datasets
        )
        + " |"
    )
    sep = "| --- | " + " | ".join("---" for _ in datasets) + " |"
    lines.append(header)
    lines.append(sep)
    for algo in algos:
        vals = " | ".join(f"{bench_map[ds].get(algo, math.nan):.4f}" for ds in datasets)
        lines.append(f"| {format_algo(algo)} | {vals} |")

    lines.extend(
        [
            "",
            "### Aceleración: versión lineal $O(V^2)$ frente a cola de prioridad $O((V+E)\\log V)$",
            "",
        ]
    )
    for ds in datasets:
        d_lin = bench_map[ds].get("Dijkstra_O(V2)", 0.0)
        d_pq = bench_map[ds].get("Dijkstra_heap", 0.0)
        p_lin = bench_map[ds].get("Prim_O(V2)", 0.0)
        p_pq = bench_map[ds].get("Prim_heap", 0.0)
        d_sp = (d_lin / d_pq) if d_pq > 0 else 0.0
        p_sp = (p_lin / p_pq) if p_pq > 0 else 0.0
        lines.append(
            f"- **{format_dataset(ds)}:** Dijkstra (heap) **{d_sp:.1f}×** más rápida "
            f"({d_lin:.4f} ms → {d_pq:.4f} ms) | Prim (heap) **{p_sp:.1f}×** más rápida "
            f"({p_lin:.4f} ms → {p_pq:.4f} ms)"
        )

    lines.append("")
    return "\n".join(lines)


def run_summary(results_dir, planned_dir, out_md):
    checks = check_invariants(results_dir, planned_dir)
    failed = [c for c in checks if not c[1]]

    print("=== Verificación automática de invariantes ===")
    for name, ok, detail in checks:
        status = "OK  " if ok else "FAIL"
        suffix = f" ({detail})" if detail else ""
        print(f"  [{status}] {name}{suffix}")

    if failed:
        print(f"\nERROR: fallaron {len(failed)} comprobaciones.", file=sys.stderr)
        return False

    md = build_markdown_summary(results_dir, planned_dir)
    os.makedirs(os.path.dirname(out_md) or ".", exist_ok=True)
    with open(out_md, "w", encoding="utf-8") as f:
        f.write(md)

    print(f"\nTodas las comprobaciones ({len(checks)}/{len(checks)}) pasaron.")
    print(f"Tablas guardadas en '{out_md}'.\n")
    return True


# ==============================================================================
# Parte 2 — Visualización en español sin recortes (matplotlib)
# ==============================================================================


def configure_matplotlib_style():
    import matplotlib.pyplot as plt

    plt.rcParams.update(
        {
            "font.family": "DejaVu Sans",
            "font.size": 9.5,
            "axes.titlesize": 11.5,
            "axes.titleweight": "bold",
            "axes.labelsize": 9.5,
            "xtick.labelsize": 8.8,
            "ytick.labelsize": 8.8,
            "legend.fontsize": 8.8,
            "axes.edgecolor": "#cbd5e1",
            "axes.linewidth": 0.8,
            "savefig.facecolor": "white",
        }
    )


def style_chart_axis(ax):
    ax.spines["top"].set_visible(False)
    ax.spines["right"].set_visible(False)
    ax.grid(axis="y", linestyle="--", linewidth=0.6, color=COLOR_GRID, alpha=0.8)
    ax.set_axisbelow(True)


def save_figure(fig, out_path):
    import matplotlib.pyplot as plt

    fig.savefig(out_path, dpi=220, bbox_inches="tight", pad_inches=0.25)
    plt.close(fig)


def split_antimeridian_segments(lat1, lon1, lat2, lon2):
    dlon = lon2 - lon1
    if abs(dlon) <= 180.0:
        return [((lon1, lon2), (lat1, lat2))]

    if lon1 > lon2:
        lon2_adj = lon2 + 360.0
        t = (180.0 - lon1) / (lon2_adj - lon1)
        lat_cross = lat1 + t * (lat2 - lat1)
        return [
            ((lon1, 180.0), (lat1, lat_cross)),
            ((-180.0, lon2), (lat_cross, lat2)),
        ]

    lon1_adj = lon1 + 360.0
    t = (180.0 - lon2) / (lon1_adj - lon2)
    lat_cross = lat2 + t * (lat1 - lat2)
    return [
        ((lon1, -180.0), (lat1, lat_cross)),
        ((180.0, lon2), (lat_cross, lat2)),
    ]


def segment_in_region(lat1, lon1, lat2, lon2, bbox):
    lon_min, lon_max, lat_min, lat_max = bbox
    if (lat1 < lat_min and lat2 < lat_min) or (lat1 > lat_max and lat2 > lat_max):
        return False
    if abs(lon2 - lon1) > 180.0:
        return True
    return not ((lon1 < lon_min and lon2 < lon_min) or (lon1 > lon_max and lon2 > lon_max))


def iter_geojson_lines(geojson_path):
    with open(geojson_path, "r", encoding="utf-8") as f:
        data = json.load(f)

    for feat in data.get("features", []):
        geom = feat.get("geometry") or {}
        gtype = geom.get("type")
        coords = geom.get("coordinates") or []
        if gtype == "LineString":
            yield coords
        elif gtype == "MultiLineString":
            for line in coords:
                yield line
        elif gtype == "Polygon":
            for ring in coords:
                yield ring
        elif gtype == "MultiPolygon":
            for poly in coords:
                for ring in poly:
                    yield ring


def plot_edge_collection(ax, pairs, nodes, bbox, color, linewidth, alpha, zorder, label=None):
    from matplotlib.collections import LineCollection

    segments = []
    for u, v in pairs:
        if u not in nodes or v not in nodes:
            continue
        lat1, lon1 = nodes[u]["lat"], nodes[u]["lon"]
        lat2, lon2 = nodes[v]["lat"], nodes[v]["lon"]
        if not segment_in_region(lat1, lon1, lat2, lon2, bbox):
            continue
        for (x1, x2), (y1, y2) in split_antimeridian_segments(lat1, lon1, lat2, lon2):
            segments.append([(x1, y1), (x2, y2)])

    if not segments:
        return 0

    lc = LineCollection(segments, colors=color, linewidths=linewidth, alpha=alpha, zorder=zorder)
    ax.add_collection(lc)
    if label:
        ax.plot(
            [],
            [],
            color=color,
            linewidth=max(2.0, linewidth),
            alpha=min(1.0, alpha + 0.15),
            label=label,
        )
    return len(segments)


def generate_map(nodes, edges, results_dir, out_path, region="world", coastlines=None, pair_filter=None):
    import matplotlib.pyplot as plt
    from matplotlib.ticker import FuncFormatter

    bbox = REGIONS[region]
    lon_min, lon_max, lat_min, lat_max = bbox
    figsize = (14.5, 7.6) if region == "world" else (11.5, 7.8)
    fig, ax = plt.subplots(figsize=figsize, constrained_layout=True)
    ax.set_facecolor(COLOR_BG)

    if coastlines and os.path.isfile(coastlines):
        from matplotlib.collections import LineCollection

        coast_segs = []
        for line in iter_geojson_lines(coastlines):
            if len(line) >= 2:
                coast_segs.append([(pt[0], pt[1]) for pt in line])
        if coast_segs:
            ax.add_collection(
                LineCollection(coast_segs, colors=COLOR_COAST, linewidths=0.7, alpha=0.85, zorder=1)
            )

    base_pairs = [(e["u"], e["v"]) for e in edges]
    plot_edge_collection(
        ax, base_pairs, nodes, bbox, COLOR_EDGE_BASE, 0.55, 0.45, zorder=2, label="Red de cables"
    )

    mst_rows = load_csv_rows(os.path.join(results_dir, "mst_edges.csv"))
    if mst_rows:
        mst_pairs = [(int(r["u"]), int(r["v"])) for r in mst_rows]
        plot_edge_collection(
            ax, mst_pairs, nodes, bbox, COLOR_EDGE_MST, 1.0, 0.72, zorder=3, label="Esqueleto MST"
        )

    bridge_rows = load_csv_rows(os.path.join(results_dir, "bridges.csv"))
    if bridge_rows:
        single_pairs, multi_pairs = [], []
        for r in bridge_rows:
            pair = (int(r["u"]), int(r["v"]))
            is_single = (
                parse_bool(r["is_single_cable"])
                if "is_single_cable" in r
                else int(r.get("cable_count", 1)) == 1
            )
            if is_single:
                single_pairs.append(pair)
            else:
                multi_pairs.append(pair)

        if multi_pairs:
            plot_edge_collection(
                ax,
                multi_pairs,
                nodes,
                bbox,
                COLOR_EDGE_BRIDGE_MULTI,
                1.35,
                0.78,
                zorder=4,
                label=f"Puente topológico con cable paralelo ({len(multi_pairs)})",
            )
        if single_pairs:
            plot_edge_collection(
                ax,
                single_pairs,
                nodes,
                bbox,
                COLOR_EDGE_BRIDGE,
                1.75,
                0.92,
                zorder=5,
                label=f"Puente crítico único ({len(single_pairs)})",
            )

    route_rows = load_csv_rows(os.path.join(results_dir, "route_edges.csv"))
    if route_rows:
        if pair_filter is None:
            pair_filter = route_rows[0].get("pair_label", "")
        by_role = {"primary": [], "backup": [], "bfs": []}
        for r in route_rows:
            if pair_filter and r.get("pair_label", "") != pair_filter:
                continue
            role = r.get("role", "primary").strip().lower()
            by_role.setdefault(role, []).append((int(r["u"]), int(r["v"])))

        pair_pretty = format_pair(pair_filter) if pair_filter else ""
        suffix = f" ({pair_pretty})" if pair_pretty else ""
        if by_role.get("bfs"):
            plot_edge_collection(
                ax, by_role["bfs"], nodes, bbox, COLOR_ROUTE_BFS, 2.0, 0.85, zorder=6, label=f"Ruta BFS{suffix}"
            )
        if by_role.get("backup"):
            plot_edge_collection(
                ax,
                by_role["backup"],
                nodes,
                bbox,
                COLOR_ROUTE_BACKUP,
                2.2,
                0.9,
                zorder=7,
                label=f"Ruta de respaldo{suffix}",
            )
        if by_role.get("primary"):
            plot_edge_collection(
                ax,
                by_role["primary"],
                nodes,
                bbox,
                COLOR_ROUTE_PRIMARY,
                2.6,
                0.95,
                zorder=8,
                label=f"Ruta óptima{suffix}",
            )

    ap_rows = load_csv_rows(os.path.join(results_dir, "articulation_points.csv"))
    if ap_rows:
        ap_x, ap_y = [], []
        for r in ap_rows[:15]:
            nid = int(r["node_id"])
            if nid not in nodes:
                continue
            lat, lon = nodes[nid]["lat"], nodes[nid]["lon"]
            if lon_min <= lon <= lon_max and lat_min <= lat <= lat_max:
                ap_x.append(lon)
                ap_y.append(lat)
        if ap_x:
            ax.scatter(
                ap_x,
                ap_y,
                s=36 if region == "world" else 60,
                marker="D",
                color="#f59e0b",
                edgecolors="#7c2d12",
                linewidths=0.7,
                alpha=0.95,
                zorder=10,
                label=f"Top puntos de articulación ({len(ap_x)})",
            )

    xs = [n["lon"] for n in nodes.values() if lon_min <= n["lon"] <= lon_max and lat_min <= n["lat"] <= lat_max]
    ys = [n["lat"] for n in nodes.values() if lon_min <= n["lon"] <= lon_max and lat_min <= n["lat"] <= lat_max]
    ax.scatter(
        xs,
        ys,
        s=5.0 if region == "world" else 15.0,
        color=COLOR_NODE,
        alpha=0.68,
        linewidths=0,
        zorder=9,
        label="Estaciones costeras",
    )

    ax.set_xlim(lon_min, lon_max)
    ax.set_ylim(lat_min, lat_max)
    ax.set_aspect(1.0 / math.cos(math.radians(0.5 * (lat_min + lat_max))) if region != "world" else "equal")
    ax.xaxis.set_major_formatter(FuncFormatter(format_lon_tick))
    ax.yaxis.set_major_formatter(FuncFormatter(format_lat_tick))
    ax.grid(True, linestyle="--", linewidth=0.5, color=COLOR_GRID, alpha=0.8)
    ax.set_xlabel("Longitud", labelpad=8)
    ax.set_ylabel("Latitud", labelpad=8)

    region_es = REGION_LABELS.get(region, region.title())
    ax.set_title(
        f"Red de cables submarinos ({region_es}) — Esqueleto MST, puentes críticos y rutas",
        fontsize=13,
        pad=12,
    )
    ax.legend(
        loc="upper center",
        bbox_to_anchor=(0.5, -0.11),
        ncol=3,
        frameon=True,
        facecolor="white",
        edgecolor="#cbd5e1",
        fontsize=8.5,
    )

    save_figure(fig, out_path)
    return True


def generate_mst_comparison(results_dir, out_path):
    import matplotlib.pyplot as plt

    rows = load_csv_rows(os.path.join(results_dir, "mst_results.csv"))
    if not rows:
        return False

    metrics_avail = list(dict.fromkeys(r.get("metric", "km") for r in rows))
    chosen_metric = "km" if "km" in metrics_avail else metrics_avail[0]
    filtered = [r for r in rows if r.get("metric", "km") == chosen_metric]

    datasets = list(dict.fromkeys(r["dataset"] for r in filtered))
    algos = list(dict.fromkeys(r["algorithm"] for r in filtered))
    data = {
        (r["dataset"], r["algorithm"]): (float(r["total_cost"]), float(r["time_ms"]))
        for r in filtered
    }

    x = list(range(len(datasets)))
    width = 0.72 / max(1, len(algos))

    fig, (ax_cost, ax_time) = plt.subplots(
        1, 2, figsize=(max(11.0, 3.6 * len(datasets) + 4.5), 5.0), constrained_layout=True
    )

    max_cost = 0.0
    max_time = 0.0
    for idx, algo in enumerate(algos):
        offset = (idx - (len(algos) - 1) / 2.0) * width
        pos = [xi + offset for xi in x]
        costs = [data.get((ds, algo), (0.0, 0.0))[0] for ds in datasets]
        times = [data.get((ds, algo), (0.0, 0.0))[1] for ds in datasets]
        max_cost = max(max_cost, max(costs, default=0.0))
        max_time = max(max_time, max(times, default=0.0))

        color = PALETTE[idx % len(PALETTE)]
        label = format_algo(algo)
        bars_c = ax_cost.bar(pos, costs, width=width, label=label, color=color, alpha=0.9)
        bars_t = ax_time.bar(pos, times, width=width, label=label, color=color, alpha=0.9)

        ax_cost.bar_label(bars_c, labels=[format_compact_cost(v) for v in costs], padding=4, fontsize=8.0)
        ax_time.bar_label(bars_t, labels=[f"{v:.3f}" for v in times], padding=4, fontsize=8.0)

    metric_es = METRIC_LABELS.get(chosen_metric, chosen_metric)
    x_labels = [format_dataset(ds) for ds in datasets]

    ax_cost.set_title(f"Coste total del MST / MSF ({chosen_metric})", pad=10)
    ax_cost.set_ylabel(f"Coste acumulado — {metric_es}", labelpad=8)
    ax_cost.set_ylim(0, max_cost * 1.24 if max_cost > 0 else 1.0)

    ax_time.set_title("Tiempo medio de ejecución", pad=10)
    ax_time.set_ylabel("Tiempo (ms)", labelpad=8)
    ax_time.set_ylim(0, max_time * 1.24 if max_time > 0 else 1.0)

    for ax in (ax_cost, ax_time):
        ax.set_xticks(x)
        ax.set_xticklabels(x_labels)
        style_chart_axis(ax)

    handles, labels = ax_cost.get_legend_handles_labels()
    fig.legend(
        handles,
        labels,
        loc="upper center",
        bbox_to_anchor=(0.5, -0.02),
        ncol=len(algos),
        frameon=False,
    )

    save_figure(fig, out_path)
    return True


def generate_routes_comparison(results_dir, out_path):
    import matplotlib.pyplot as plt

    rows = load_csv_rows(os.path.join(results_dir, "routes.csv"))
    if not rows:
        return False

    pairs = list(dict.fromkeys(r["pair_label"] for r in rows))
    raw_scenarios = list(dict.fromkeys(r["scenario"] for r in rows))

    if "primary" in raw_scenarios and "dijkstra_linear" in raw_scenarios:
        scenarios = [s for s in raw_scenarios if s != "dijkstra_linear"]
        subtitle_note = "Nota: Dijkstra O(V²) y Dijkstra (heap) producen exactamente la misma ruta óptima."
    else:
        scenarios = raw_scenarios
        subtitle_note = ""

    data = {(r["pair_label"], r["scenario"]): r for r in rows}

    x = list(range(len(pairs)))
    width = 0.78 / max(1, len(scenarios))
    scen_colors = {
        "bfs": COLOR_ROUTE_BFS,
        "primary": COLOR_ROUTE_PRIMARY,
        "backup": COLOR_ROUTE_BACKUP,
        "dijkstra_linear": COLOR_EDGE_MST,
    }

    fig, (ax_ms, ax_hops) = plt.subplots(
        1, 2, figsize=(max(12.5, 2.3 * len(pairs) + 3.0), 5.4), constrained_layout=True
    )

    max_ms = 0.0
    max_hops = 0
    for idx, scen in enumerate(scenarios):
        offset = (idx - (len(scenarios) - 1) / 2.0) * width
        pos = [xi + offset for xi in x]
        latencies, hops = [], []
        ms_labels, hop_labels = [], []

        for p in pairs:
            r = data.get((p, scen))
            if r and parse_bool(r.get("reachable", "true")):
                val_ms = float(r["total_ms"])
                val_h = int(r["hops"])
                latencies.append(val_ms)
                hops.append(val_h)
                ms_labels.append(f"{val_ms:.1f}")
                hop_labels.append(f"{val_h}")
            else:
                latencies.append(0.0)
                hops.append(0)
                ms_labels.append("Corte")
                hop_labels.append("Corte")

        max_ms = max(max_ms, max(latencies, default=0.0))
        max_hops = max(max_hops, max(hops, default=0))

        color = scen_colors.get(scen, PALETTE[idx % len(PALETTE)])
        label = ROUTE_SCENARIO_LABELS.get(scen, scen)
        b_ms = ax_ms.bar(pos, latencies, width=width, label=label, color=color, alpha=0.9)
        b_h = ax_hops.bar(pos, hops, width=width, label=label, color=color, alpha=0.9)
        ax_ms.bar_label(b_ms, labels=ms_labels, padding=3, fontsize=7.8)
        ax_hops.bar_label(b_h, labels=hop_labels, padding=3, fontsize=8.0)

    x_labels = [format_pair(p, multiline=True) for p in pairs]

    ax_ms.set_title("Latencia estimada por ruta", pad=10)
    ax_ms.set_ylabel("Latencia (ms)", labelpad=8)
    ax_ms.set_ylim(0, max_ms * 1.24 if max_ms > 0 else 1.0)

    ax_hops.set_title("Número de saltos por ruta", pad=10)
    ax_hops.set_ylabel("Saltos", labelpad=8)
    ax_hops.set_ylim(0, max_hops * 1.24 if max_hops > 0 else 1.0)

    for ax in (ax_ms, ax_hops):
        ax.set_xticks(x)
        ax.set_xticklabels(x_labels, fontsize=8.5)
        style_chart_axis(ax)

    if subtitle_note:
        fig.suptitle(subtitle_note, fontsize=8.8, color="#475569", y=1.03)

    handles, labels = ax_ms.get_legend_handles_labels()
    fig.legend(
        handles,
        labels,
        loc="upper center",
        bbox_to_anchor=(0.5, -0.02),
        ncol=len(scenarios),
        frameon=False,
    )

    save_figure(fig, out_path)
    return True


def generate_vulnerability_chart(results_dir, out_path):
    import matplotlib.pyplot as plt

    rows = load_csv_rows(os.path.join(results_dir, "vulnerability.csv"))
    if not rows:
        return False

    datasets = list(dict.fromkeys(r["dataset"] for r in rows))
    scenarios = list(dict.fromkeys(r["scenario"] for r in rows))
    data = {(r["dataset"], r["scenario"]): r for r in rows}

    x = list(range(len(scenarios)))
    width = 0.74 / max(1, len(datasets))

    fig, (ax_c, ax_l) = plt.subplots(
        1, 2, figsize=(max(12.2, 2.2 * len(scenarios) + 3.0), 5.2), constrained_layout=True
    )

    max_comp = 0
    for idx, ds in enumerate(datasets):
        offset = (idx - (len(datasets) - 1) / 2.0) * width
        pos = [xi + offset for xi in x]

        comps, pcts, pct_labels = [], [], []
        for sc in scenarios:
            r = data.get((ds, sc))
            if r:
                c_val = int(r["components"])
                l_val = int(r["largest_component"])
                p_val = float(r.get("largest_pct", 0.0))
                comps.append(c_val)
                pcts.append(p_val)
                pct_labels.append(f"{l_val}\n({p_val:.1f}%)" if len(datasets) == 1 else f"{p_val:.1f}%")
            else:
                comps.append(0)
                pcts.append(0.0)
                pct_labels.append("—")

        max_comp = max(max_comp, max(comps, default=0))
        color = PALETTE[idx % len(PALETTE)]
        label = format_dataset(ds)

        b1 = ax_c.bar(pos, comps, width=width, label=label, color=color, alpha=0.9)
        b2 = ax_l.bar(pos, pcts, width=width, label=label, color=color, alpha=0.9)
        ax_c.bar_label(b1, fmt="%d", padding=3, fontsize=8.0)
        ax_l.bar_label(b2, labels=pct_labels, padding=3, fontsize=7.6)

    x_labels = [format_vuln_scenario(sc, multiline=True) for sc in scenarios]

    ax_c.set_title("Fragmentación de la red", pad=10)
    ax_c.set_ylabel("Número de componentes conexas", labelpad=8)
    ax_c.set_ylim(0, max_comp * 1.24 if max_comp > 0 else 1.0)

    ax_l.set_title("Tamaño relativo de la componente gigante", pad=10)
    ax_l.set_ylabel("% de nodos en la componente gigante", labelpad=8)
    ax_l.set_ylim(0, 122 if len(datasets) == 1 else 116)

    for ax in (ax_c, ax_l):
        ax.set_xticks(x)
        ax.set_xticklabels(x_labels, fontsize=8.5)
        style_chart_axis(ax)

    if len(datasets) > 1:
        handles, labels = ax_c.get_legend_handles_labels()
        fig.legend(
            handles,
            labels,
            loc="upper center",
            bbox_to_anchor=(0.5, -0.02),
            ncol=min(4, len(datasets)),
            frameon=False,
        )

    save_figure(fig, out_path)
    return True


def generate_benchmarks_chart(results_dir, out_path):
    import matplotlib.pyplot as plt

    rows = load_csv_rows(os.path.join(results_dir, "benchmarks.csv"))
    if not rows:
        return False

    datasets = list(dict.fromkeys(r["dataset"] for r in rows))
    algos = list(dict.fromkeys(r["algorithm"] for r in rows))
    data = {(r["dataset"], r["algorithm"]): float(r["avg_time_ms"]) for r in rows}
    meta = {r["dataset"]: (r["num_nodes"], r["num_edges"]) for r in rows}

    x = list(range(len(datasets)))
    width = 0.82 / max(1, len(algos))

    all_pos = [v for v in data.values() if v > 0]
    use_log = bool(all_pos) and (max(all_pos) / min(all_pos) >= 20.0)

    fig, ax = plt.subplots(
        figsize=(max(11.5, 4.4 * len(datasets) + 2.5), 5.8), constrained_layout=True
    )

    rotate_labels = 90 if len(algos) > 5 else 0
    for idx, algo in enumerate(algos):
        offset = (idx - (len(algos) - 1) / 2.0) * width
        pos = [xi + offset for xi in x]
        vals = [data.get((ds, algo), 0.0) for ds in datasets]
        plot_vals = [
            v if v > 0 else (min(all_pos) * 0.5 if use_log else 0.0) for v in vals
        ]
        labels = [f"{v:.3f}" if v > 0 else "0" for v in vals]

        bars = ax.bar(
            pos,
            plot_vals,
            width=width,
            label=format_algo(algo),
            color=PALETTE[idx % len(PALETTE)],
            alpha=0.9,
        )
        ax.bar_label(bars, labels=labels, padding=4, fontsize=7.3, rotation=rotate_labels)

    if use_log:
        ax.set_yscale("log")
        ax.set_ylim(bottom=min(all_pos) * 0.45, top=max(all_pos) * 10.0)
    elif all_pos:
        ax.set_ylim(0, max(all_pos) * 1.32)

    x_labels = [
        f"{format_dataset(ds)}\n(V={meta[ds][0]}, E={meta[ds][1]})" for ds in datasets
    ]
    ax.set_xticks(x)
    ax.set_xticklabels(x_labels, fontsize=9.2)
    ax.set_ylabel(
        "Tiempo medio de ejecución (ms, escala logarítmica)"
        if use_log
        else "Tiempo medio de ejecución (ms)",
        labelpad=8,
    )
    ax.set_title("Comparativa de rendimiento entre algoritmos y conjuntos de datos", pad=12)
    style_chart_axis(ax)
    if use_log:
        ax.grid(axis="y", which="both", linestyle="--", linewidth=0.55, color=COLOR_GRID, alpha=0.65)

    ax.legend(
        loc="upper center",
        bbox_to_anchor=(0.5, -0.15),
        ncol=min(5, math.ceil(len(algos) / 2)),
        frameon=False,
    )

    save_figure(fig, out_path)
    return True


def run_figures(args):
    try:
        import matplotlib  # noqa: F401
    except ImportError:
        print(
            "Error: falta 'matplotlib'. Instálalo con `pip install matplotlib` "
            "y vuelve a ejecutar el script.",
            file=sys.stderr,
        )
        return False

    configure_matplotlib_style()
    os.makedirs(args.out_dir, exist_ok=True)
    generated, skipped = [], []

    nodes_path = args.nodes
    edges_path = args.edges
    if not os.path.isfile(nodes_path) and os.path.isfile("data/processed/submarine_nodes.tsv"):
        nodes_path = "data/processed/submarine_nodes.tsv"
    if not os.path.isfile(edges_path) and os.path.isfile("data/processed/submarine_edges.tsv"):
        edges_path = "data/processed/submarine_edges.tsv"

    if args.only in {"all", "map"}:
        if os.path.isfile(nodes_path) and os.path.isfile(edges_path):
            nodes = load_nodes(nodes_path)
            edges = load_edges(edges_path)
            for region in args.regions:
                map_path = os.path.join(args.out_dir, f"mapa_{region}.png")
                generate_map(
                    nodes,
                    edges,
                    args.results_dir,
                    map_path,
                    region=region,
                    coastlines=args.coastlines,
                    pair_filter=args.pair_label,
                )
                generated.append(map_path)
        else:
            skipped.append(f"mapa ({args.regions}) — faltan {nodes_path} o {edges_path}")

    tasks = [
        ("mst", "comparativa_mst.png", "mst_results.csv", generate_mst_comparison),
        ("routes", "comparativa_rutas.png", "routes.csv", generate_routes_comparison),
        (
            "vulnerability",
            "fragmentacion_vulnerabilidad.png",
            "vulnerability.csv",
            generate_vulnerability_chart,
        ),
        (
            "benchmarks",
            "rendimiento_algoritmos.png",
            "benchmarks.csv",
            generate_benchmarks_chart,
        ),
    ]
    for key, filename, expected_csv, fn in tasks:
        if args.only not in {"all", key}:
            continue
        out_path = os.path.join(args.out_dir, filename)
        if fn(args.results_dir, out_path):
            generated.append(out_path)
        else:
            skipped.append(f"{filename} (no existe {os.path.join(args.results_dir, expected_csv)})")

    if generated:
        print("Figuras generadas:")
        for p in generated:
            print(f"  + {p}")
    if skipped:
        print("Figuras omitidas:")
        for s in skipped:
            print(f"  - {s}")
    return True


def main():
    parser = argparse.ArgumentParser(
        description="Verifica invariantes, genera tablas Markdown y crea mapas/gráficas en español."
    )
    parser.add_argument(
        "--mode",
        choices=["all", "summary", "figures"],
        default="all",
        help="Qué ejecutar: all (resumen + figuras), summary o figures (por defecto: all).",
    )
    parser.add_argument("--results-dir", default="results", help="Directorio de CSVs.")
    parser.add_argument("--planned-dir", default="results/with_planned", help="Directorio de CSVs con planificados.")
    parser.add_argument("--out-md", default="results/summary_tables.md", help="Ruta del resumen Markdown.")
    parser.add_argument(
        "--nodes",
        default="data/processed/active/submarine_nodes.tsv",
        help="Ruta a submarine_nodes.tsv.",
    )
    parser.add_argument(
        "--edges",
        default="data/processed/active/submarine_edges.tsv",
        help="Ruta a submarine_edges.tsv.",
    )
    parser.add_argument("--out-dir", default="results/figures", help="Directorio de salida para PNG.")
    parser.add_argument(
        "--regions",
        nargs="+",
        choices=sorted(REGIONS.keys()),
        default=["world"],
        help="Regiones de mapa a generar (ej.: --regions world europe).",
    )
    parser.add_argument("--coastlines", default=None, help="GeoJSON opcional de costas.")
    parser.add_argument("--pair-label", default=None, help="Par origen-destino a destacar en el mapa.")
    parser.add_argument(
        "--only",
        choices=["all", "map", "mst", "routes", "vulnerability", "benchmarks"],
        default="all",
        help="En modo figures/all, limitar a una figura concreta.",
    )
    args = parser.parse_args()

    ok = True
    if args.mode in {"all", "summary"}:
        ok = run_summary(args.results_dir, args.planned_dir, args.out_md) and ok
    if args.mode in {"all", "figures"}:
        ok = run_figures(args) and ok

    if not ok:
        sys.exit(1)


if __name__ == "__main__":
    main()
