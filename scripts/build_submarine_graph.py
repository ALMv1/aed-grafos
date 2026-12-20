import argparse
from collections import deque
from concurrent.futures import ThreadPoolExecutor, as_completed
import glob
import json
import math
import os
import re
import sys
import time
import urllib.error
import urllib.request

BASE_API_URL = "https://www.submarinecablemap.com/api/v3"
DEFAULT_API_V3_DIR = "data/raw/telegeography/api/v3"
DEFAULT_OUT_DIR = "data/processed"
USER_AGENT = "AED-Grafos-SubmarineCableExtractor/1.0 (educational research)"


def fetch_json_to_file(url, dest_path, timeout=20, retries=2):
    """Descarga un JSON desde `url` y lo guarda en `dest_path`."""
    os.makedirs(os.path.dirname(dest_path), exist_ok=True)
    req = urllib.request.Request(url, headers={"User-Agent": USER_AGENT})
    last_err = None
    for attempt in range(retries + 1):
        try:
            with urllib.request.urlopen(req, timeout=timeout) as resp:
                data = resp.read()
            # Validar que la respuesta es JSON antes de escribirla en disco
            parsed = json.loads(data.decode("utf-8"))
            tmp_path = f"{dest_path}.tmp"
            with open(tmp_path, "w", encoding="utf-8") as f:
                json.dump(parsed, f, ensure_ascii=False)
            os.replace(tmp_path, dest_path)
            return parsed
        except (urllib.error.URLError, TimeoutError, json.JSONDecodeError, OSError) as exc:
            last_err = exc
            if attempt < retries:
                time.sleep(0.5 * (attempt + 1))
    raise RuntimeError(f"Error descargando {url}: {last_err}")


def download_telegeography_data(api_dir, force=False, workers=8):
    """Descarga landing points y cables desde la API pública v3 de TeleGeography."""
    lp_path = os.path.join(api_dir, "landing-point", "landing-point-geo.json")
    all_path = os.path.join(api_dir, "cable", "all.json")
    cable_dir = os.path.join(api_dir, "cable")

    if force or not os.path.isfile(lp_path):
        print("Descargando landing-point-geo.json...")
        fetch_json_to_file(f"{BASE_API_URL}/landing-point/landing-point-geo.json", lp_path)

    if force or not os.path.isfile(all_path):
        print("Descargando índice de cables (all.json)...")
        all_cables = fetch_json_to_file(f"{BASE_API_URL}/cable/all.json", all_path)
    else:
        with open(all_path, "r", encoding="utf-8") as f:
            all_cables = json.load(f)

    to_fetch = []
    for entry in all_cables:
        cid = entry.get("id")
        if not cid:
            continue
        dest = os.path.join(cable_dir, f"{cid}.json")
        if force or not os.path.isfile(dest):
            to_fetch.append((cid, dest))

    if not to_fetch:
        print(f"Caché completa en '{api_dir}' ({len(all_cables)} cables listados).")
        return []

    print(f"Descargando {len(to_fetch)} de {len(all_cables)} cables (workers={workers})...")
    failed = []
    done = 0
    with ThreadPoolExecutor(max_workers=workers) as pool:
        futures = {
            pool.submit(fetch_json_to_file, f"{BASE_API_URL}/cable/{cid}.json", dest): cid
            for cid, dest in to_fetch
        }
        for fut in as_completed(futures):
            cid = futures[fut]
            done += 1
            try:
                fut.result()
            except Exception as exc:  # noqa: BLE001
                failed.append((cid, str(exc)))
            if done % 100 == 0 or done == len(to_fetch):
                print(f"  Progreso: {done}/{len(to_fetch)}")

    if failed:
        print(f"Aviso: fallaron {len(failed)} descargas de cables:", file=sys.stderr)
        for cid, msg in failed[:10]:
            print(f"  - {cid}: {msg}", file=sys.stderr)
        if len(failed) > 10:
            print(f"  ... y {len(failed) - 10} más.", file=sys.stderr)
    return failed


def haversine_km(lat1, lon1, lat2, lon2):
    """Calcula la distancia ortodrómica (km) entre dos coordenadas geográficas."""
    r = 6371.0
    phi1, phi2 = math.radians(lat1), math.radians(lat2)
    dphi = math.radians(lat2 - lat1)
    dlambda = math.radians(lon2 - lon1)
    a = (
        math.sin(dphi / 2) ** 2
        + math.cos(phi1) * math.cos(phi2) * math.sin(dlambda / 2) ** 2
    )
    return 2 * r * math.asin(min(1.0, math.sqrt(a)))


def parse_length_km(length_str):
    """Extrae la longitud numérica en km de cadenas como '1,234 km'."""
    if not length_str:
        return None
    m = re.search(r"([\d,]+(?:\.\d+)?)\s*km", str(length_str), re.IGNORECASE)
    if not m:
        return None
    return float(m.group(1).replace(",", ""))


def local_mst_edges(points_ids, nodes):
    """Devuelve las aristas (u_sid, v_sid, dist_km) de un MST local usando Haversine."""
    candidates = []
    n = len(points_ids)
    for i in range(n):
        u = points_ids[i]
        lat1, lon1 = nodes[u]["lat"], nodes[u]["lon"]
        for j in range(i + 1, n):
            v = points_ids[j]
            lat2, lon2 = nodes[v]["lat"], nodes[v]["lon"]
            candidates.append((haversine_km(lat1, lon1, lat2, lon2), u, v))
    candidates.sort()

    parent = {pid: pid for pid in points_ids}

    def find(x):
        while parent[x] != x:
            parent[x] = parent[parent[x]]
            x = parent[x]
        return x

    chosen = []
    for d, u, v in candidates:
        ru, rv = find(u), find(v)
        if ru != rv:
            parent[ru] = rv
            chosen.append((u, v, d))
            if len(chosen) == n - 1:
                break
    return chosen


def load_landing_points(lp_path):
    """Carga el GeoJSON de estaciones costeras (orden GeoJSON: [lon, lat])."""
    with open(lp_path, "r", encoding="utf-8") as f:
        geo = json.load(f)

    nodes = {}
    skipped_tbd = 0
    for feat in geo.get("features", []):
        props = feat.get("properties") or {}
        geom = feat.get("geometry") or {}
        coords = geom.get("coordinates")
        lp_id = props.get("id")
        if props.get("is_tbd"):
            skipped_tbd += 1
            continue
        if not lp_id or not coords or len(coords) < 2:
            continue

        lon, lat = coords[0], coords[1]
        name = props.get("name", lp_id)
        country = name.split(",")[-1].strip() if "," in name else "Unknown"
        nodes[lp_id] = {
            "name": name,
            "country": country,
            "lat": float(lat),
            "lon": float(lon),
        }
    return nodes, skipped_tbd


def build_graph(api_dir, include_planned=False):
    """Construye el grafo simple no dirigido colapsando cables paralelos."""
    lp_path = os.path.join(api_dir, "landing-point", "landing-point-geo.json")
    cable_dir = os.path.join(api_dir, "cable")

    if not os.path.isfile(lp_path) or not os.path.isdir(cable_dir):
        raise FileNotFoundError(
            f"No se encontraron los datos de TeleGeography en '{api_dir}'.\n"
            "Ejecuta el script sin --no-download para descargarlos desde la API pública."
        )

    nodes, skipped_lp_tbd = load_landing_points(lp_path)
    # (min_sid, max_sid) -> {"km": float, "cables": list[str]}
    edge_map = {}
    skipped_planned = 0
    skipped_incomplete = 0
    used_cables = 0
    two_point_reported_len = 0

    skip_files = {"all.json", "cable-geo.json"}
    for path in sorted(glob.glob(os.path.join(cable_dir, "*.json"))):
        if os.path.basename(path) in skip_files:
            continue

        with open(path, "r", encoding="utf-8") as f:
            cable = json.load(f)

        if not isinstance(cable, dict) or "landing_points" not in cable:
            continue
        if not include_planned and cable.get("is_planned", False):
            skipped_planned += 1
            continue

        cable_name = cable.get("name", os.path.basename(path))
        raw_lps = cable.get("landing_points") or []

        valid_ids = []
        for lp in raw_lps:
            lp_id = lp.get("id")
            if lp.get("is_tbd") or not lp_id or lp_id not in nodes:
                continue
            if lp.get("country"):
                nodes[lp_id]["country"] = lp["country"]
            valid_ids.append(lp_id)

        # Deduplicar manteniendo orden (evita bucles dentro de un mismo cable)
        valid_ids = list(dict.fromkeys(valid_ids))
        if len(valid_ids) < 2:
            skipped_incomplete += 1
            continue

        used_cables += 1
        if len(valid_ids) == 2:
            u, v = valid_ids
            dist_km = haversine_km(
                nodes[u]["lat"], nodes[u]["lon"], nodes[v]["lat"], nodes[v]["lon"]
            )
            # Solo usamos la longitud real si el cable entero tiene exactamente esos 2 puntos
            if len(raw_lps) == 2:
                reported = parse_length_km(cable.get("length"))
                if reported is not None and reported >= dist_km:
                    dist_km = reported
                    two_point_reported_len += 1
            segments = [(u, v, dist_km)]
        else:
            segments = local_mst_edges(valid_ids, nodes)

        for u, v, d in segments:
            key = (u, v) if u < v else (v, u)
            if key not in edge_map:
                edge_map[key] = {"km": d, "cables": [cable_name]}
            else:
                if d < edge_map[key]["km"]:
                    edge_map[key]["km"] = d
                if cable_name not in edge_map[key]["cables"]:
                    edge_map[key]["cables"].append(cable_name)

    stats = {
        "total_landing_points": len(nodes),
        "skipped_lp_tbd": skipped_lp_tbd,
        "used_cables": used_cables,
        "skipped_planned": skipped_planned,
        "skipped_incomplete": skipped_incomplete,
        "two_point_reported_len": two_point_reported_len,
    }
    return nodes, edge_map, stats


def compute_basic_graph_stats(num_nodes, edges):
    """Calcula grado medio y tamaños de componentes conexas para validar luego en C++."""
    adj = [[] for _ in range(num_nodes)]
    for u, v in edges:
        adj[u].append(v)
        adj[v].append(u)

    visited = [False] * num_nodes
    comp_sizes = []
    for start in range(num_nodes):
        if visited[start]:
            continue
        q = deque([start])
        visited[start] = True
        size = 0
        while q:
            u = q.popleft()
            size += 1
            for v in adj[u]:
                if not visited[v]:
                    visited[v] = True
                    q.append(v)
        comp_sizes.append(size)

    comp_sizes.sort(reverse=True)
    avg_degree = (2.0 * len(edges) / num_nodes) if num_nodes else 0.0
    max_degree = max((len(nbrs) for nbrs in adj), default=0)
    return avg_degree, max_degree, comp_sizes


def export_files(nodes, edge_map, out_dir):
    """Exporta submarine_graph.txt, submarine_edges.tsv y submarine_nodes.tsv."""
    os.makedirs(out_dir, exist_ok=True)

    # Reindexar solo nodos que participan en alguna arista (0 .. V-1)
    active_sids = sorted({sid for pair in edge_map for sid in pair})
    sid_to_id = {sid: idx for idx, sid in enumerate(active_sids)}

    graph_path = os.path.join(out_dir, "submarine_graph.txt")
    edges_meta_path = os.path.join(out_dir, "submarine_edges.tsv")
    nodes_path = os.path.join(out_dir, "submarine_nodes.tsv")

    sorted_edges = sorted(
        edge_map.items(),
        key=lambda kv: (sid_to_id[kv[0][0]], sid_to_id[kv[0][1]]),
    )

    indexed_pairs = []
    with open(graph_path, "w", encoding="utf-8") as fg, open(
        edges_meta_path, "w", encoding="utf-8"
    ) as fm:
        fg.write(f"{len(active_sids)} {len(sorted_edges)}\n")
        fm.write("u\tv\tkm\tms\tcable_count\tcables\n")
        for (u_sid, v_sid), info in sorted_edges:
            u, v = sid_to_id[u_sid], sid_to_id[v_sid]
            indexed_pairs.append((u, v))
            km = info["km"]
            ms = km / 200.0  # ~200.000 km/s en fibra óptica
            fg.write(f"{u} {v} {km:.2f} {ms:.3f}\n")
            cables_str = ";".join(info["cables"]).replace("\t", " ")
            fm.write(f"{u}\t{v}\t{km:.2f}\t{ms:.3f}\t{len(info['cables'])}\t{cables_str}\n")

    with open(nodes_path, "w", encoding="utf-8") as fn:
        fn.write("id\tslug\tname\tcountry\tlat\tlon\n")
        for sid in active_sids:
            idx = sid_to_id[sid]
            meta = nodes[sid]
            name = meta["name"].replace("\t", " ")
            country = meta["country"].replace("\t", " ")
            fn.write(
                f"{idx}\t{sid}\t{name}\t{country}\t{meta['lat']:.6f}\t{meta['lon']:.6f}\n"
            )

    parallel_pairs = sum(1 for _, info in sorted_edges if len(info["cables"]) > 1)
    avg_deg, max_deg, comp_sizes = compute_basic_graph_stats(len(active_sids), indexed_pairs)

    print(f"Exportado en '{out_dir}':")
    print(f"  - {graph_path} ({len(active_sids)} nodos, {len(sorted_edges)} aristas únicas)")
    print(f"  - {edges_meta_path} ({parallel_pairs} pares con cables paralelos, count > 1)")
    print(f"  - {nodes_path}")
    print(
        f"Resumen topológico: grado medio={avg_deg:.2f}, grado máx={max_deg}, "
        f"componentes conexas={len(comp_sizes)} "
        f"(componente gigante={comp_sizes[0] if comp_sizes else 0} nodos)"
    )


def main():
    parser = argparse.ArgumentParser(
        description="Descarga y extrae el grafo de cables submarinos de TeleGeography."
    )
    parser.add_argument(
        "--api-dir",
        default=DEFAULT_API_V3_DIR,
        help=f"Ruta local a la caché api/v3 (por defecto: {DEFAULT_API_V3_DIR})",
    )
    parser.add_argument(
        "--out-dir",
        default=DEFAULT_OUT_DIR,
        help=f"Directorio de salida (por defecto: {DEFAULT_OUT_DIR})",
    )
    parser.add_argument(
        "--include-planned",
        action="store_true",
        help="Incluir cables marcados como planificados (is_planned=true).",
    )
    parser.add_argument(
        "--no-download",
        action="store_true",
        help="No descargar datos; usar únicamente la caché local existente.",
    )
    parser.add_argument(
        "--force-download",
        action="store_true",
        help="Volver a descargar todos los JSON aunque ya existan en caché.",
    )
    parser.add_argument(
        "--workers",
        type=int,
        default=8,
        help="Número de hilos para descargas paralelas (por defecto: 8).",
    )
    args = parser.parse_args()

    if not args.no_download:
        try:
            download_telegeography_data(
                args.api_dir, force=args.force_download, workers=max(1, args.workers)
            )
        except RuntimeError as exc:
            print(exc, file=sys.stderr)
            sys.exit(1)

    try:
        nodes, edge_map, stats = build_graph(
            args.api_dir, include_planned=args.include_planned
        )
    except FileNotFoundError as exc:
        print(exc, file=sys.stderr)
        sys.exit(1)

    print(
        f"Landing points válidos: {stats['total_landing_points']} "
        f"(TBD omitidos: {stats['skipped_lp_tbd']}) | "
        f"Cables procesados: {stats['used_cables']} "
        f"(con longitud declarada: {stats['two_point_reported_len']}) | "
        f"Omitidos planificados: {stats['skipped_planned']} | "
        f"Omitidos (<2 puntos válidos): {stats['skipped_incomplete']}"
    )
    export_files(nodes, edge_map, args.out_dir)


if __name__ == "__main__":
    main()
