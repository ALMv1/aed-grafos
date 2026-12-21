# Resumen de Experimentos y Benchmarks

## 1. Caminos mínimos y resiliencia (`Red activa` vs `Con planificados`)

| Ruta | Escenario | BFS (saltos / ms) | Dijkstra óptima (saltos / km / ms) | Respaldo (ms) | Δms |
| --- | --- | --- | --- | --- | --- |
| Bilbao–Singapur | Red activa | 10 / 73.514 | 12 / 13530.15 / 67.650 | 151.022 | +83.372 |
| España–EE. UU. | Red activa | 1 / 33.025 | 1 / 6605.00 / 33.025 | 59.024 | +25.999 |
| Europa–Brasil | Red activa | 5 / 46.536 | 6 / 6307.03 / 31.536 | DESCONECTADO | ∞ |
| Japón–EE. UU. | Red activa | 4 / 71.477 | 4 / 9688.51 / 48.442 | 67.111 | +18.669 |
| Marsella–Sídney | Red activa | 13 / 191.926 | 16 / 19045.61 / 95.227 | 108.813 | +13.586 |
| Bilbao–Singapur | Con planificados | 9 / 73.683 | 14 / 13289.04 / 66.446 | 150.285 | +83.839 |
| España–EE. UU. | Con planificados | 1 / 33.025 | 1 / 6605.00 / 33.025 | 59.024 | +25.999 |
| Europa–Brasil | Con planificados | 5 / 31.391 | 5 / 5821.70 / 29.109 | 60.024 | +30.915 |
| Japón–EE. UU. | Con planificados | 4 / 71.477 | 4 / 9688.51 / 48.442 | 65.180 | +16.738 |
| Marsella–Sídney | Con planificados | 11 / 99.873 | 21 / 18302.45 / 91.513 | 95.227 | +3.714 |

## 2. Infraestructura mínima (MST / MSF)

| Conjunto de datos | Métrica | Algoritmo | Coste total | Aristas | Conexo | Tiempo (ms) |
| --- | --- | --- | --- | --- | --- | --- |
| Red activa | km | Kruskal | 574020.96 | 1642 | No | 0.1005 |
| Red activa | km | Prim O(V²) | 574020.96 | 1642 | No | 3.8400 |
| Red activa | km | Prim (heap) | 574020.96 | 1642 | No | 0.0795 |
| Red activa | ms | Kruskal | 2870.08 | 1642 | No | 0.0896 |
| Red activa | ms | Prim O(V²) | 2870.08 | 1642 | No | 3.8591 |
| Red activa | ms | Prim (heap) | 2870.08 | 1642 | No | 0.0820 |
| Con planificados | km | Kruskal | 610360.45 | 1775 | No | 0.1044 |
| Con planificados | km | Prim O(V²) | 610360.45 | 1775 | No | 4.3408 |
| Con planificados | km | Prim (heap) | 610360.45 | 1775 | No | 0.0937 |
| Con planificados | ms | Kruskal | 3051.79 | 1775 | No | 0.1088 |
| Con planificados | ms | Prim O(V²) | 3051.79 | 1775 | No | 4.3431 |
| Con planificados | ms | Prim (heap) | 3051.79 | 1775 | No | 0.0928 |

## 3. Vulnerabilidad y fragmentación

| Conjunto de datos | Escenario | Aristas eliminadas | Componentes | Comp. gigante | % total |
| --- | --- | --- | --- | --- | --- |
| Red activa | Red original | 0 | 151 | 1214 | 67.71% |
| Red activa | Sin puentes únicos | 966 | 1117 | 618 | 34.47% |
| Red activa | Sin todos los puentes | 990 | 1141 | 609 | 33.97% |
| Red activa | Sin top-10 puntos de articulación | 104 | 171 | 1134 | 63.25% |
| Red activa | Sin top-20 puntos de articulación | 176 | 189 | 1077 | 60.07% |
| Con planificados | Red original | 0 | 148 | 1339 | 69.63% |
| Con planificados | Sin puentes únicos | 993 | 1141 | 702 | 36.51% |
| Con planificados | Sin todos los puentes | 1021 | 1169 | 693 | 36.04% |
| Con planificados | Sin top-10 puntos de articulación | 126 | 168 | 1268 | 65.94% |
| Con planificados | Sin top-20 puntos de articulación | 210 | 184 | 1214 | 63.13% |

## 4. Benchmarks de tiempo (media de repeticiones)

| Algoritmo | Red activa (V=1793, E=1995) ms | Con planificados (V=1923, E=2253) ms |
| --- | --- | --- |
| BFS | 0.0029 | 0.0036 |
| Dijkstra O(V²) | 1.1055 | 1.3107 |
| Dijkstra (heap) | 0.0218 | 0.0257 |
| Kruskal | 0.1005 | 0.1044 |
| Prim O(V²) | 3.8400 | 4.3408 |
| Prim (heap) | 0.0795 | 0.0937 |
| Componentes conexas | 0.0201 | 0.0367 |
| Tarjan (puntos art.) | 0.0572 | 0.0589 |
| Tarjan (puentes) | 0.0906 | 0.0940 |

### Aceleración: versión lineal $O(V^2)$ frente a cola de prioridad $O((V+E)\log V)$

- **Red activa:** Dijkstra (heap) **50.7×** más rápida (1.1055 ms → 0.0218 ms) | Prim (heap) **48.3×** más rápida (3.8400 ms → 0.0795 ms)
- **Con planificados:** Dijkstra (heap) **51.0×** más rápida (1.3107 ms → 0.0257 ms) | Prim (heap) **46.3×** más rápida (4.3408 ms → 0.0937 ms)
