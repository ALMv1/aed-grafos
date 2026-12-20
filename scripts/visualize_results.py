"""Genera mapas y gráficas de resultados para el análisis de cables submarinos (Persona B).

Lee los ficheros procesados por `scripts/build_submarine_graph.py` y los CSVs
exportados por `main.cpp` en `results/`. Cada figura se omite limpiamente si
su CSV de entrada todavía no existe, permitiendo usar el script de forma incremental.

Esquemas CSV esperados en `--results-dir` (por defecto `results/`):
  - mst_results.csv:
      dataset,algorithm,metric,total_cost,edges_used,is_spanning,time_ms
  - mst_edges.csv (opcional, para dibujar el esqueleto MST sobre el mapa):
      u,v
  - bridges.csv (opcional, para resaltar puentes de Tarjan sobre el mapa):
      edge_id,u,v,km,ms,cable_count,is_single_cable
  - articulation_points.csv (opcional, para destacar puntos de articulación):
      node_id,slug,name,country,degree
  - routes.csv (comparativa BFS vs Dijkstra y ruta principal vs respaldo):
      pair_label,scenario,algorithm,hops,total_km,total_ms,reachable,time_ms
  - route_edges.csv (opcional, para dibujar rutas sobre el mapa):
      pair_label,role,u,v   (role: primary | backup | bfs)
  - vulnerability.csv (fragmentación al eliminar puentes o enlaces):
      dataset,scenario,removed_edges,components,largest_component,largest_pct
  - benchmarks.csv (comparativa de tiempos entre datasets y algoritmos):
      dataset,algorithm,num_nodes,num_edges,reps,avg_time_ms

Dependencia única para renderizar imágenes: `matplotlib`.
"""

import argparse
import csv
import json
import math
import os
import sys

REGIONS = {
    "world": (-180.0, 180.0, -65.0, 82.0),
    "europe": (-15.0, 40.0, 32.0, 72.0),
    "atlantic": (-95.0, 20.0, -45.0, 65.0),
    "mediterranean": (-10.0, 42.0, 28.0, 48.0),
    "indo-pacific": (35.0, 180.0, -48.0, 52.0),
}

COLOR_BG = "#f4f7fa"
COLOR_GRID = "#d0dbe5"
COLOR_COAST = "#9ab0c4"
COLOR_EDGE_BASE = "#9aa5b1"
COLOR_EDGE_MST = "#1f77b4"
COLOR_EDGE_BRIDGE = "#d62728"
COLOR_ROUTE_PRIMARY = "#2ca02c"
COLOR_ROUTE_BACKUP = "#ff7f0e"
COLOR_ROUTE_BFS = "#9467bd"
COLOR_NODE = "#243b53"


def parse_bool(value):
    """Convierte cadenas típicas de CSV ('1', 'true', 'yes') a booleano."""
    return str(value).strip().lower() in {"1", "true", "yes", "si", "sí"}


def load_nodes(nodes_tsv):
    """Carga submarine_nodes.tsv -> dict[id] = {name, country, lat, lon}."""
    nodes = {}
    with open(nodes_tsv, "r", encoding="utf-8", newline="") as f:
        reader = csv.DictReader(f, delimiter="\t")
        for row in reader:
            nid = int(row["id"])
            nodes[nid] = {
                "slug": row.get("slug", ""),
                "name": row.get("name", f"node_{nid}"),
                "country": row.get("country", "Unknown"),
                "lat": float(row["lat"]),
                "lon": float(row["lon"]),
            }
    return nodes


def load_edges(edges_tsv):
    """Carga submarine_edges.tsv -> list[dict]."""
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


def load_csv_rows(path):
    """Carga un CSV como lista de diccionarios; devuelve None si no existe."""
    if not os.path.isfile(path):
        return None
    with open(path, "r", encoding="utf-8", newline="") as f:
        return list(csv.DictReader(f))


def split_antimeridian_segments(lat1, lon1, lat2, lon2):
    """Divide un segmento que cruza el antimeridiano (±180°) en dos tramos limpios."""
    dlon = lon2 - lon1
    if abs(dlon) <= 180.0:
        return [((lon1, lon2), (lat1, lat2))]

    # Normalizar para interpolar el cruce exacto por ±180°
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
    """Comprueba de forma rápida si al menos un extremo o el tramo intersecta la región."""
    lon_min, lon_max, lat_min, lat_max = bbox
    if (lat1 < lat_min and lat2 < lat_min) or (lat1 > lat_max and lat2 > lat_max):
        return False
    if abs(lon2 - lon1) > 180.0:
        return True
    return not ((lon1 < lon_min and lon2 < lon_min) or (lon1 > lon_max and lon2 > lon_max))


def iter_geojson_lines(geojson_path):
    """Itera sobre coordenadas LineString/Polygon de un GeoJSON opcional de costas."""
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
    """Dibuja una colección de aristas (u, v) respetando el cruce del antimeridiano."""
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
        ax.plot([], [], color=color, linewidth=max(1.8, linewidth), alpha=min(1.0, alpha + 0.15), label=label)
    return len(segments)


def generate_map(nodes, edges, results_dir, out_path, region="world", coastlines=None, pair_filter=None):
    """Genera el mapa de red submarina con cables, MST, puentes críticos y rutas."""
    import matplotlib.pyplot as plt

    bbox = REGIONS[region]
    lon_min, lon_max, lat_min, lat_max = bbox
    fig, ax = plt.subplots(figsize=(14, 7.2) if region == "world" else (11, 7.5), dpi=180)
    fig.patch.set_facecolor("white")
    ax.set_facecolor(COLOR_BG)

    if coastlines and os.path.isfile(coastlines):
        from matplotlib.collections import LineCollection

        coast_segs = []
        for line in iter_geojson_lines(coastlines):
            if len(line) < 2:
                continue
            coast_segs.append([(pt[0], pt[1]) for pt in line])
        if coast_segs:
            ax.add_collection(
                LineCollection(coast_segs, colors=COLOR_COAST, linewidths=0.7, alpha=0.85, zorder=1)
            )

    # Red base
    base_pairs = [(e["u"], e["v"]) for e in edges]
    plot_edge_collection(
        ax, base_pairs, nodes, bbox, COLOR_EDGE_BASE, 0.55, 0.45, zorder=2, label="Red de cables"
    )

    # Esqueleto MST opcional
    mst_rows = load_csv_rows(os.path.join(results_dir, "mst_edges.csv"))
    if mst_rows:
        mst_pairs = [(int(r["u"]), int(r["v"])) for r in mst_rows]
        plot_edge_collection(
            ax, mst_pairs, nodes, bbox, COLOR_EDGE_MST, 1.0, 0.72, zorder=3, label="Esqueleto MST"
        )

    # Puentes críticos de Tarjan
    bridge_rows = load_csv_rows(os.path.join(results_dir, "bridges.csv"))
    if bridge_rows:
        single_pairs = []
        multi_pairs = []
        for r in bridge_rows:
            pair = (int(r["u"]), int(r["v"]))
            is_single = parse_bool(r["is_single_cable"]) if "is_single_cable" in r else int(r.get("cable_count", 1)) == 1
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
                "#ff9896",
                1.35,
                0.75,
                zorder=4,
                label=f"Puente topológico (cable paralelo, {len(multi_pairs)})",
            )
        if single_pairs:
            plot_edge_collection(
                ax,
                single_pairs,
                nodes,
                bbox,
                COLOR_EDGE_BRIDGE,
                1.7,
                0.92,
                zorder=5,
                label=f"Puente crítico único ({len(single_pairs)})",
            )

    # Rutas principal / respaldo / BFS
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

        suffix = f" ({pair_filter})" if pair_filter else ""
        if by_role.get("bfs"):
            plot_edge_collection(
                ax, by_role["bfs"], nodes, bbox, COLOR_ROUTE_BFS, 2.0, 0.85, zorder=6, label=f"Ruta BFS{suffix}"
            )
        if by_role.get("backup"):
            plot_edge_collection(
                ax, by_role["backup"], nodes, bbox, COLOR_ROUTE_BACKUP, 2.2, 0.9, zorder=7, label=f"Ruta respaldo{suffix}"
            )
        if by_role.get("primary"):
            plot_edge_collection(
                ax, by_role["primary"], nodes, bbox, COLOR_ROUTE_PRIMARY, 2.6, 0.95, zorder=8, label=f"Ruta óptima{suffix}"
            )

    # Puntos de articulación (top 15 por grado) si existe articulation_points.csv
    ap_rows = load_csv_rows(os.path.join(results_dir, "articulation_points.csv"))
    if ap_rows:
        top_ap = ap_rows[:15]
        ap_x = []
        ap_y = []
        for r in top_ap:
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
                s=34 if region == "world" else 56,
                marker="D",
                color="#f59e0b",
                edgecolors="#7c2d12",
                linewidths=0.6,
                alpha=0.92,
                zorder=10,
                label=f"Top puntos de articulación ({len(ap_x)})",
            )

    # Estaciones costeras
    xs = [n["lon"] for n in nodes.values() if lon_min <= n["lon"] <= lon_max and lat_min <= n["lat"] <= lat_max]
    ys = [n["lat"] for n in nodes.values() if lon_min <= n["lon"] <= lon_max and lat_min <= n["lat"] <= lat_max]
    ax.scatter(xs, ys, s=4.5 if region == "world" else 14.0, color=COLOR_NODE, alpha=0.65, linewidths=0, zorder=9)

    ax.set_xlim(lon_min, lon_max)
    ax.set_ylim(lat_min, lat_max)
    ax.set_aspect(1.0 / math.cos(math.radians(0.5 * (lat_min + lat_max))) if region != "world" else "equal")
    ax.grid(True, linestyle="--", linewidth=0.5, color=COLOR_GRID, alpha=0.8)
    ax.set_xlabel("Longitud (°)")
    ax.set_ylabel("Latitud (°)")
    title_region = region.replace("-", " ").title()
    ax.set_title(f"Red de cables submarinos ({title_region}) — Puentes críticos y rutas", fontsize=13, fontweight="bold")
    ax.legend(loc="lower left", frameon=True, facecolor="white", framealpha=0.92, fontsize=8.5)

    fig.tight_layout()
    fig.savefig(out_path, bbox_inches="tight")
    plt.close(fig)
    return True


def generate_mst_comparison(results_dir, out_path):
    """Compara coste total y tiempo de ejecución entre Kruskal y Prim."""
    import matplotlib.pyplot as plt

    rows = load_csv_rows(os.path.join(results_dir, "mst_results.csv"))
    if not rows:
        return False

    groups = {}
    for r in rows:
        key = (r["dataset"], r.get("metric", "km"))
        groups.setdefault(key, {})[r["algorithm"]] = (float(r["total_cost"]), float(r["time_ms"]))

    labels = [f"{ds}\n({metric})" for ds, metric in groups]
    algos = sorted({r["algorithm"] for r in rows})
    x = list(range(len(labels)))
    width = 0.36 if len(algos) <= 2 else 0.8 / max(1, len(algos))

    fig, (ax_cost, ax_time) = plt.subplots(1, 2, figsize=(11.5, 4.6), dpi=160)
    palette = ["#1f77b4", "#ff7f0e", "#2ca02c", "#9467bd"]

    for idx, algo in enumerate(algos):
        offset = (idx - (len(algos) - 1) / 2.0) * width
        costs = [groups[k].get(algo, (0.0, 0.0))[0] for k in groups]
        times = [groups[k].get(algo, (0.0, 0.0))[1] for k in groups]
        pos = [xi + offset for xi in x]
        color = palette[idx % len(palette)]
        bars_c = ax_cost.bar(pos, costs, width=width, label=algo, color=color, alpha=0.88)
        bars_t = ax_time.bar(pos, times, width=width, label=algo, color=color, alpha=0.88)
        ax_cost.bar_label(bars_c, fmt="%.0f", padding=2, fontsize=7.5)
        ax_time.bar_label(bars_t, fmt="%.3f", padding=2, fontsize=7.5)

    for ax, title, ylabel in [
        (ax_cost, "Coste total del MST/MSF", "Coste acumulado"),
        (ax_time, "Tiempo de ejecución MST", "Tiempo (ms)"),
    ]:
        ax.set_xticks(x)
        ax.set_xticklabels(labels, fontsize=9)
        ax.set_ylabel(ylabel)
        ax.set_title(title, fontweight="bold")
        ax.grid(axis="y", linestyle="--", alpha=0.5)
        ax.legend()

    fig.tight_layout()
    fig.savefig(out_path, bbox_inches="tight")
    plt.close(fig)
    return True


def generate_routes_comparison(results_dir, out_path):
    """Compara saltos y latencia (ms) entre BFS, Dijkstra y ruta de respaldo."""
    import matplotlib.pyplot as plt

    rows = load_csv_rows(os.path.join(results_dir, "routes.csv"))
    if not rows:
        return False

    pairs = list(dict.fromkeys(r["pair_label"] for r in rows))
    scenarios = list(dict.fromkeys(r["scenario"] for r in rows))
    data = {(r["pair_label"], r["scenario"]): r for r in rows}

    x = list(range(len(pairs)))
    width = 0.8 / max(1, len(scenarios))
    palette = ["#2ca02c", "#ff7f0e", "#9467bd", "#1f77b4", "#d62728"]

    fig, (ax_ms, ax_hops) = plt.subplots(1, 2, figsize=(12, 4.8), dpi=160)
    for idx, scen in enumerate(scenarios):
        offset = (idx - (len(scenarios) - 1) / 2.0) * width
        pos = [xi + offset for xi in x]
        latencies = []
        hops = []
        ms_labels = []
        hop_labels = []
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
        color = palette[idx % len(palette)]
        b_ms = ax_ms.bar(pos, latencies, width=width, label=scen, color=color, alpha=0.88)
        b_h = ax_hops.bar(pos, hops, width=width, label=scen, color=color, alpha=0.88)
        ax_ms.bar_label(b_ms, labels=ms_labels, padding=2, fontsize=7.0)
        ax_hops.bar_label(b_h, labels=hop_labels, padding=2, fontsize=7.0)

    for ax, title, ylabel in [
        (ax_ms, "Latencia estimada por ruta", "Latencia (ms)"),
        (ax_hops, "Número de saltos por ruta", "Saltos"),
    ]:
        ax.set_xticks(x)
        ax.set_xticklabels(pairs, rotation=15, ha="right", fontsize=8.5)
        ax.set_ylabel(ylabel)
        ax.set_title(title, fontweight="bold")
        ax.grid(axis="y", linestyle="--", alpha=0.5)
        ax.legend(fontsize=8.5)

    fig.tight_layout()
    fig.savefig(out_path, bbox_inches="tight")
    plt.close(fig)
    return True


def generate_vulnerability_chart(results_dir, out_path):
    """Muestra la fragmentación de la red (componentes y componente gigante)."""
    import matplotlib.pyplot as plt

    rows = load_csv_rows(os.path.join(results_dir, "vulnerability.csv"))
    if not rows:
        return False

    labels = [f"{r['dataset']}\n{r['scenario']}" for r in rows]
    components = [int(r["components"]) for r in rows]
    largest = [int(r["largest_component"]) for r in rows]
    x = list(range(len(labels)))

    fig, (ax_c, ax_l) = plt.subplots(1, 2, figsize=(11.5, 4.6), dpi=160)
    b1 = ax_c.bar(x, components, color="#d62728", alpha=0.85)
    b2 = ax_l.bar(x, largest, color="#1f77b4", alpha=0.85)
    ax_c.bar_label(b1, fmt="%d", padding=2, fontsize=8)
    ax_l.bar_label(b2, fmt="%d", padding=2, fontsize=8)

    ax_c.set_xticks(x)
    ax_c.set_xticklabels(labels, rotation=15, ha="right", fontsize=8.5)
    ax_c.set_ylabel("Número de componentes conexas")
    ax_c.set_title("Fragmentación de la red", fontweight="bold")
    ax_c.grid(axis="y", linestyle="--", alpha=0.5)

    ax_l.set_xticks(x)
    ax_l.set_xticklabels(labels, rotation=15, ha="right", fontsize=8.5)
    ax_l.set_ylabel("Nodos en componente gigante")
    ax_l.set_title("Tamaño de la componente gigante", fontweight="bold")
    ax_l.grid(axis="y", linestyle="--", alpha=0.5)

    fig.tight_layout()
    fig.savefig(out_path, bbox_inches="tight")
    plt.close(fig)
    return True


def generate_benchmarks_chart(results_dir, out_path):
    """Compara tiempos medios de ejecución entre distintos algoritmos y datasets."""
    import matplotlib.pyplot as plt

    rows = load_csv_rows(os.path.join(results_dir, "benchmarks.csv"))
    if not rows:
        return False

    datasets = list(dict.fromkeys(r["dataset"] for r in rows))
    algos = list(dict.fromkeys(r["algorithm"] for r in rows))
    data = {(r["dataset"], r["algorithm"]): float(r["avg_time_ms"]) for r in rows}

    x = list(range(len(datasets)))
    width = 0.8 / max(1, len(algos))
    palette = [
        "#1f77b4", "#ff7f0e", "#2ca02c", "#d62728", "#9467bd",
        "#8c564b", "#e377c2", "#7f7f7f", "#17becf",
    ]

    all_vals = [v for v in data.values() if v > 0]
    use_log = bool(all_vals) and (max(all_vals) / min(all_vals) >= 20.0)

    fig, ax = plt.subplots(figsize=(11.5, 5.0), dpi=160)
    for idx, algo in enumerate(algos):
        offset = (idx - (len(algos) - 1) / 2.0) * width
        pos = [xi + offset for xi in x]
        vals = [data.get((ds, algo), 0.0) for ds in datasets]
        plot_vals = [v if v > 0 else (min(all_vals) * 0.5 if use_log else 0.0) for v in vals]
        labels = [f"{v:.3f}" if v > 0 else "0" for v in vals]
        bars = ax.bar(pos, plot_vals, width=width, label=algo, color=palette[idx % len(palette)], alpha=0.88)
        ax.bar_label(bars, labels=labels, padding=2, fontsize=7.0, rotation=45 if len(algos) > 6 else 0)

    if use_log:
        ax.set_yscale("log")
        ax.set_ylim(bottom=min(all_vals) * 0.4, top=max(all_vals) * 3.0)

    ax.set_xticks(x)
    ax.set_xticklabels(datasets, fontsize=9)
    ax.set_ylabel("Tiempo medio (ms, escala log)" if use_log else "Tiempo medio (ms)")
    ax.set_title("Comparativa de rendimiento entre algoritmos y datasets", fontweight="bold")
    ax.grid(axis="y", which="both" if use_log else "major", linestyle="--", alpha=0.45)
    ax.legend(ncol=3, fontsize=8.0)

    fig.tight_layout()
    fig.savefig(out_path, bbox_inches="tight")
    plt.close(fig)
    return True


def main():
    parser = argparse.ArgumentParser(
        description="Genera mapas y gráficas de resultados para la red de cables submarinos."
    )
    parser.add_argument(
        "--nodes",
        default="data/processed/submarine_nodes.tsv",
        help="Ruta a submarine_nodes.tsv (por defecto: data/processed/submarine_nodes.tsv)",
    )
    parser.add_argument(
        "--edges",
        default="data/processed/submarine_edges.tsv",
        help="Ruta a submarine_edges.tsv (por defecto: data/processed/submarine_edges.tsv)",
    )
    parser.add_argument(
        "--results-dir",
        default="results",
        help="Directorio con los CSVs de resultados (por defecto: results)",
    )
    parser.add_argument(
        "--out-dir",
        default="results/figures",
        help="Directorio de salida para las figuras PNG (por defecto: results/figures)",
    )
    parser.add_argument(
        "--region",
        choices=sorted(REGIONS.keys()),
        default="world",
        help="Región para el mapa (por defecto: world)",
    )
    parser.add_argument(
        "--coastlines",
        default=None,
        help="Ruta opcional a un GeoJSON de costas (ej. ne_110m_coastline.geojson).",
    )
    parser.add_argument(
        "--pair-label",
        default=None,
        help="Etiqueta de par origen-destino a dibujar en el mapa (de route_edges.csv).",
    )
    parser.add_argument(
        "--only",
        choices=["all", "map", "mst", "routes", "vulnerability", "benchmarks"],
        default="all",
        help="Generar solo una figura concreta (por defecto: all).",
    )
    args = parser.parse_args()

    try:
        import matplotlib  # noqa: F401
    except ImportError:
        print(
            "Error: falta 'matplotlib'. Instálalo (p. ej. `pip install matplotlib` "
            "o en un entorno virtual) y vuelve a ejecutar el script.",
            file=sys.stderr,
        )
        sys.exit(1)

    os.makedirs(args.out_dir, exist_ok=True)
    generated = []
    skipped = []

    if args.only in {"all", "map"}:
        if os.path.isfile(args.nodes) and os.path.isfile(args.edges):
            nodes = load_nodes(args.nodes)
            edges = load_edges(args.edges)
            map_path = os.path.join(args.out_dir, f"map_{args.region}.png")
            generate_map(
                nodes,
                edges,
                args.results_dir,
                map_path,
                region=args.region,
                coastlines=args.coastlines,
                pair_filter=args.pair_label,
            )
            generated.append(map_path)
        else:
            skipped.append(f"map_{args.region}.png (faltan {args.nodes} o {args.edges})")

    tasks = [
        ("mst", "mst_comparison.png", "mst_results.csv", generate_mst_comparison),
        ("routes", "routes_comparison.png", "routes.csv", generate_routes_comparison),
        ("vulnerability", "vulnerability_fragmentation.png", "vulnerability.csv", generate_vulnerability_chart),
        ("benchmarks", "runtime_benchmarks.png", "benchmarks.csv", generate_benchmarks_chart),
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


if __name__ == "__main__":
    main()
