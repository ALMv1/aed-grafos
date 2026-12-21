# Análisis de la Red Global de Cables Submarinos (AED I — Tema 4: Grafos)

Proyecto reproducible que modela la red mundial de cables submarinos de **TeleGeography** como un grafo no dirigido y ponderado (distancia en km y latencia estimada $\text{ms} \approx \text{km}/200$), comparando la **red actual (`active`)** frente a la **red con cables planificados (`with_planned`)**.

---

## Requisitos previos

- Compilador C++17 (`g++`) y `make`.
- `python3` (librería estándar para descarga de datos y verificación de invariantes).
- `matplotlib` (solo necesario para regenerar los mapas y gráficas PNG).

---

## Cómo compilar y ejecutar el programa

### 1. Compilar el analizador en C++

Con `Makefile`:
```bash
make
```

O manualmente sin `make`:
```bash
mkdir -p bin
g++ -std=c++17 -O3 -Wall -Wextra -Isrc src/main.cpp src/algoritmos.cpp -o bin/submarine_analyzer
```

### 2. Ejecutar el programa principal (`bin/submarine_analyzer`)

#### Ejecución estándar sobre un dataset (exportando CSVs)
```bash
./bin/submarine_analyzer \
  --graph data/processed/active/submarine_graph.txt \
  --edges data/processed/active/submarine_edges.tsv \
  --nodes data/processed/active/submarine_nodes.tsv \
  --dataset active \
  --results-dir results \
  --reps 50
```

#### Consultar una ruta concreta entre dos estaciones (sin sobrescribir los CSVs)
```bash
./bin/submarine_analyzer \
  --graph data/processed/active/submarine_graph.txt \
  --edges data/processed/active/submarine_edges.tsv \
  --nodes data/processed/active/submarine_nodes.tsv \
  --src 186 --dst 1663 \
  --no-export
```
*(Ejemplo: `186` = Bilbao, `1663` = Tuas, Singapur. Los IDs de cada estación figuran en `data/processed/active/submarine_nodes.tsv`.)*

#### Opciones disponibles en línea de comandos

| Parámetro | Descripción | Valor por defecto |
| :--- | :--- | :--- |
| `--graph <ruta>` | Fichero del grafo en formato `V E` + aristas `u v km ms`. | `data/processed/submarine_graph.txt` |
| `--edges <tsv>` | Metadatos de aristas (`cable_count`) para distinguir puentes de cable único. | *(opcional)* |
| `--nodes <tsv>` | Metadatos geográficos (`slug`, nombre, país, coordenadas) para rutas predefinidas. | *(opcional)* |
| `--dataset <nombre>` | Etiqueta del conjunto de datos en los CSVs (`active`, `with_planned`, etc.). | `submarine` |
| `--results-dir <dir>` | Carpeta donde se escriben los CSVs de resultados. | `results` |
| `--reps <N>` | Número de repeticiones por algoritmo para promediar tiempos de ejecución. | `10` |
| `--src <id>` / `--dst <id>` | Calcula y muestra únicamente la ruta entre dos nodos específicos. | *(rutas predefinidas)* |
| `--append` | Añade resultados a `mst_results.csv`, `vulnerability.csv` y `benchmarks.csv` sin sobrescribir el resto. | desactivado |
| `--no-export` | Imprime el análisis por consola sin generar ni modificar ficheros CSV. | desactivado |
| `--help` / `-h` | Muestra la ayuda de uso del programa. | — |

---

## Cómo reproducir todos los experimentos y verificar resultados

### Opción A: Reproducir los resultados exactos del proyecto (usando `data/processed/`)
Si quieres comprobar que el código genera los mismos resultados que los incluidos en la memoria sin depender de cambios futuros en la API de TeleGeography:
```bash
# 1. Compilar y ejecutar experimentos (active + with_planned) con 50 repeticiones
make experiments REPS=50

# 2. Verificar automáticamente los invariantes matemáticos y regenerar results/summary_tables.md
make summary
```
Esto genera/actualiza:
- `results/` — CSVs de `active` y comparativas multi-dataset (`mst_results.csv`, `vulnerability.csv`, `benchmarks.csv`).
- `results/with_planned/` — CSVs completos de rutas, puentes y MST de la red futura.
- `results/summary_tables.md` — tablas Markdown con todos los resultados y la aceleración $O(V^2)$ vs. *min-heap*.

### Opción B: Ejecutar el flujo completo desde cero (descargando datos nuevos de TeleGeography)
```bash
make pipeline REPS=50
```
*(La descarga inicial de los ~716 cables desde la API v3 de TeleGeography tarda ~30 s y se guarda en `data/raw/telegeography/api/v3/`. Requiere `matplotlib` para la fase final de figuras.)*

También puedes ejecutar únicamente la descarga y construcción de los grafos con:
```bash
make data
```

### Generar los mapas y gráficas PNG
```bash
python3 -m venv .venv
source .venv/bin/activate
pip install matplotlib

# Genera mapas (world y europe) y todas las gráficas comparativas en results/figures/
make figures
```
Figuras generadas en `results/figures/`: `mapa_world.png`, `mapa_europe.png`, `comparativa_mst.png`, `comparativa_rutas.png`, `fragmentacion_vulnerabilidad.png` y `rendimiento_algoritmos.png`.

Para generar únicamente el mapa de la red futura (`with_planned`) o explorar otras regiones (`atlantic`, `mediterranean`, `indo-pacific`):
```bash
python3 src/resultados.py --mode figures \
  --nodes data/processed/with_planned/submarine_nodes.tsv \
  --edges data/processed/with_planned/submarine_edges.tsv \
  --results-dir results/with_planned \
  --out-dir results/figures/with_planned \
  --regions world europe \
  --only map
```

### Limpiar binarios y resultados generados
```bash
make clean
```

