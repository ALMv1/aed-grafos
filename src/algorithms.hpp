#ifndef ALGORITHMS_HPP
#define ALGORITHMS_HPP

#include <vector>

#include "network_graph.hpp"

enum class WeightMetric {
    DistanceKm,
    LatencyMs
};

inline double edge_weight(const Edge& e, WeightMetric metric) {
    return (metric == WeightMetric::DistanceKm) ? e.km : e.ms;
}

// --- Bloque 1: Caminos mínimos (Persona A) ---

struct PathResult {
    bool reachable = false;
    int hops = 0;
    double total_km = 0.0;
    double total_ms = 0.0;
    std::vector<int> nodes;  // secuencia [src, ..., dst]
    std::vector<int> edges;  // edge_ids usados en la ruta
};

// Camino con menor número de saltos (Tema 4, diap. 26 y 56). Complejidad: O(V + E).
PathResult bfs_shortest_path(const NetworkGraph& graph, int src, int dst);

// Camino de menor distancia o latencia usando los arrays D, P, T de clase con
// búsqueda lineal del mínimo (Tema 4, diap. 54-56 y 58). Complejidad: O(V^2).
PathResult dijkstra_linear_shortest_path(const NetworkGraph& graph,
                                         int src,
                                         int dst,
                                         WeightMetric metric = WeightMetric::LatencyMs);

// Camino de menor distancia o latencia (mismo algoritmo D, P, T optimizado con
// cola de prioridad mínima, citado en Tema 4, diap. 58). Complejidad: O((V + E) log V).
PathResult dijkstra_shortest_path(const NetworkGraph& graph,
                                  int src,
                                  int dst,
                                  WeightMetric metric = WeightMetric::LatencyMs);

// --- Bloque 2: Infraestructura mínima / MST (Persona B) ---

struct MSTResult {
    double total_cost = 0.0;
    int edges_used = 0;
    bool is_spanning = false;  // true si el grafo activo es conexo (edges_used == V_act - 1)
    std::vector<int> edge_ids;
};

// Árbol/bosque de expansión mínima con Union-Find (Tema 4, diap. 45-48). Complejidad: O(E log E).
MSTResult kruskal_mst(const NetworkGraph& graph,
                      WeightMetric metric = WeightMetric::DistanceKm);

// Árbol/bosque de expansión mínima usando key[], parent[], inMST[] y búsqueda lineal
// del mínimo (Tema 4, diap. 42-43 y 48). Complejidad: O(V^2).
MSTResult prim_linear_mst(const NetworkGraph& graph,
                          WeightMetric metric = WeightMetric::DistanceKm);

// Árbol/bosque de expansión mínima optimizado con cola de prioridad mínima para grafos
// dispersos (variante de Prim de diap. 42-43, análoga a Dijkstra en diap. 58).
// Complejidad: O((V + E) log V).
MSTResult prim_mst(const NetworkGraph& graph,
                   WeightMetric metric = WeightMetric::DistanceKm);

// --- Bloque 3: Conectividad y vulnerabilidad (Persona B) ---

struct ComponentsResult {
    int count = 0;
    int largest_size = 0;
    std::vector<int> component_of;     // component_of[u] = id de componente (-1 si nodo inactivo)
    std::vector<int> component_sizes;  // ordenado de mayor a menor
};

// Calcula componentes conexas sobre el subgrafo activo (Tema 4, diap. 33-34). Complejidad: O(V + E).
ComponentsResult connected_components(const NetworkGraph& graph);

struct ArticulationResult {
    std::vector<int> node_ids;  // nodos cuya eliminación aumenta el número de componentes
};

// Puntos de articulación con Tarjan usando ndfs[] y bajo[] con condición
// bajo[w] >= ndfs[v] (Tema 4, diap. 84-88). Complejidad: O(V + E).
ArticulationResult tarjan_articulation_points(const NetworkGraph& graph);

struct BridgeResult {
    std::vector<int> all_bridge_edge_ids;           // todos los puentes en el grafo simple
    std::vector<int> single_cable_bridge_edge_ids;  // puentes reales (cable_count == 1)
};

// Detección de puentes críticos (variación directa de Tarjan, diap. 87-88, con
// condición estricta bajo[w] > ndfs[v]). Complejidad: O(V + E).
BridgeResult tarjan_bridges(const NetworkGraph& graph);

#endif  // ALGORITHMS_HPP
