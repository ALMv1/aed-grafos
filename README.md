# Análisis de la Red Global de Cables Submarinos (AED I — Tema 4: Grafos)

Proyecto reproducible que modela la red mundial de cables submarinos de **TeleGeography** como un grafo no dirigido y ponderado (distancia en km y latencia estimada $\text{ms} \approx \text{km}/200$), comparando la **red actual (`active`)** frente a la **red con cables planificados (`with_planned`)**.

## Estructura del proyecto y reparto

```text
.
├── Makefile
├── README.md
└── src/
    ├── procesar_datos.py   # Persona A: descarga y construcción del grafo
    ├── grafo.hpp           # Compartido: NetworkGraph (header-only) + contratos
    ├── algoritmos.cpp      # Personas A y B: caminos mínimos, MST y vulnerabilidad
    ├── main.cpp            # Compartido: CLI, benchmarks y exportación a results/*.csv
    └── resultados.py       # Persona B: invariantes, tablas Markdown y figuras PNG