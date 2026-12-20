# Análisis de la Red Global de Cables Submarinos (AED I — Tema 4: Grafos)

Proyecto reproducible que modela la red mundial de cables submarinos de **TeleGeography** como un grafo no dirigido y ponderado (distancia en km y latencia estimada $\text{ms} \approx \text{km}/200$), comparando la **red actual (`active`)** frente a la **red con cables planificados (`with_planned`)**.

## Estructura del proyecto y reparto

- **Persona A (preprocesamiento, grafo base y caminos mínimos):**
  - `scripts/build_submarine_graph.py` — descarga caché de la API pública v3 de TeleGeography (solo stdlib) y exporta `submarine_graph.txt`, `submarine_edges.tsv` y `submarine_nodes.tsv`.
  - `src/network_graph.hpp` / `src/network_graph.cpp` — clase `NetworkGraph` con listas de adyacencia (Tema 4, diap. 16–18) y activación/desactivación de nodos y aristas en $O(1)$.
  - `src/algorithms_paths.cpp` — `BFS` (diap. 26 y 56), `Dijkstra` lineal $O(|V|^2)$ (diap. 54–56) y `Dijkstra` optimizado con cola de prioridad $O((|V|+|E|)\log|V|)$ (diap. 58).
- **Persona B (MST, vulnerabilidad y visualización):**
  - `src/algorithms_mst_vuln.cpp` — `Kruskal` con `UnionFind` (diap. 45–48), `Prim` lineal $O(|V|^2)$ (diap. 42–43), `Prim` con cola de prioridad, `connected_components` (diap. 33–34), `Tarjan` para puntos de articulación (diap. 84–88) y su adaptación a puentes (`bajo[w] > ndfs[v]`).
  - `scripts/visualize_results.py` — mapas y gráficas PNG a partir de los CSVs (`matplotlib`).
- **Compartido:**
  - `src/algorithms.hpp` — contrato común de structs y firmas.
  - `src/main.cpp` — batería de experimentos, simulación de cortes y exportación a `results/*.csv`.
  - `scripts/summarize_results.py` — verificación automática de invariantes y generación de tablas en `results/summary_tables.md`.
  - `Makefile` — compilación (`g++ -std=c++17 -O3 -Wall -Wextra -Wpedantic`), datos, experimentos y verificación.

## Cómo ejecutar y comprobar que todo funciona

### 1. Descargar los datos de TeleGeography (solo la primera vez)
Si no existe caché local en `data/raw/telegeography/api/v3/`:
```bash
python3 scripts/build_submarine_graph.py --out-dir data/processed/active
```
*(Usa únicamente la librería estándar de Python; tarda ~30 s para descargar los 716 cables.)*

### 2. Compilar, ejecutar experimentos, benchmarks y verificar invariantes
Un único comando ejecuta todo el pipeline (`active` + `with_planned`, 50 repeticiones por algoritmo) y comprueba automáticamente todos los invariantes matemáticos:
```bash
make verify
```
Esto genera:
- `results/` — CSVs de `active` + comparativas multi-dataset (`mst_results.csv`, `vulnerability.csv`, `benchmarks.csv`).
- `results/with_planned/` — CSVs completos de rutas y mapa de la red futura.
- `results/summary_tables.md` — tablas Markdown listas para copiar a la memoria.

### 3. Probar una ruta concreta manualmente
```bash
./bin/submarine_analyzer \
  --graph data/processed/active/submarine_graph.txt \
  --edges data/processed/active/submarine_edges.tsv \
  --nodes data/processed/active/submarine_nodes.tsv \
  --src 186 --dst 1663 --no-export
```
*(Ejemplo: `186` = Bilbao, `1663` = Tuas, Singapur. Usa `--no-export` para no sobrescribir los CSVs.)*

### 4. Generar los mapas y gráficas PNG
```bash
python3 -m venv .venv
source .venv/bin/activate
pip install matplotlib

# Figuras de la red actual (incluye comparativas active vs with_planned)
python3 scripts/visualize_results.py \
  --nodes data/processed/active/submarine_nodes.tsv \
  --edges data/processed/active/submarine_edges.tsv \
  --results-dir results \
  --out-dir results/figures

# Opcional: mapa de la red futura con cables planificados
python3 scripts/visualize_results.py \
  --nodes data/processed/with_planned/submarine_nodes.tsv \
  --edges data/processed/with_planned/submarine_edges.tsv \
  --results-dir results/with_planned \
  --out-dir results/figures/with_planned \
  --only map
```

## Notas metodológicas para la memoria
- **Coordenadas coincidentes (peso 0.00 km):** 2 pares de estaciones adyacentes comparten coordenadas exactas en TeleGeography (`Changi North` ↔ `Changi South`, `Odie` ↔ `Stove`). Se mantienen sin alterar para respetar los datos reales; Dijkstra sigue siendo correcto con pesos no negativos ($\ge 0$).
- **Cables con múltiples estaciones:** se conectan mediante un MST local (Kruskal + Union-Find) con distancia Haversine para evitar *cliques* irreales.
- **Cables paralelos:** al colapsar el grafo a grafo simple se conserva `cable_count`, diferenciando puentes topológicos de puentes reales de cable único (`cable_count == 1`).
- **Componentes conexas:** el grafo modela solo enlaces submarinos (sin red terrestre interior), por lo que existen múltiples componentes además de la componente gigante. Por ello Kruskal y Prim calculan un **bosque de expansión mínima (MSF)** con $|V| - C$ aristas.
