#include "algorithms.hpp"

#include <limits>
#include <queue>
#include <utility>
#include <vector>

// ============================================================================
// Bloque 1 — Caminos mínimos (Persona A)
// Algoritmos: BFS (menos saltos) y Dijkstra (menor distancia/latencia).
// ============================================================================

PathResult bfs_shortest_path(const NetworkGraph& graph, int src, int dst) {
    // TODO (Persona A - Fase 3):
    // 1. Comprobar validez/actividad de src y dst (si src == dst, devolver ruta trivial).
    // 2. Cola FIFO + arrays visited, parent_node y parent_edge.
    // 3. Ignorar nodos y aristas inactivos.
    // 4. Reconstruir nodes, edges, hops, total_km y total_ms desde dst hasta src.
    (void)graph;
    (void)src;
    (void)dst;
    return PathResult{};
}

PathResult dijkstra_shortest_path(const NetworkGraph& graph,
                                  int src,
                                  int dst,
                                  WeightMetric metric) {
    // TODO (Persona A - Fase 3):
    // 1. Cola de prioridad mínima (distancia_acumulada, nodo).
    // 2. Relajar solo aristas y nodos activos usando edge_weight(e, metric).
    // 3. Reconstruir nodes, edges, hops, total_km y total_ms.
    (void)graph;
    (void)src;
    (void)dst;
    (void)metric;
    return PathResult{};
}
