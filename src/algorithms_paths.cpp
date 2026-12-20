#include "algorithms.hpp"

#include <algorithm>
#include <functional>
#include <limits>
#include <queue>
#include <utility>
#include <vector>

// ============================================================================
// Bloque 1 — Caminos mínimos (Persona A)
// Basado en el temario de AED I, Tema 4 (Grafos):
//   - BFS con cola FIFO y array de padres: diap. 26 y 56. Orden: O(|V| + |E|).
//   - Dijkstra con arrays D[], P[], T[]:   diap. 54-56.   Orden: O(|V|^2).
//   - Dijkstra optimizado con cola de prioridad (min-heap): diap. 58.
//     Orden: O((|V| + |E|) log |V|).
// ============================================================================

namespace {

bool is_valid_active_node(const NetworkGraph& graph, int id) {
    return id >= 0 && id < graph.num_nodes() && graph.is_node_active(id);
}

// Reconstrucción del camino siguiendo el algoritmo de la diapositiva 56:
//   v <- t; camino <- [t]; mientras v != P[v]: v <- P[v]; añadir v
PathResult reconstruct_path(const NetworkGraph& graph,
                            int src,
                            int dst,
                            const std::vector<int>& P,
                            const std::vector<int>& edge_parent) {
    PathResult res;
    if (dst < 0 || dst >= graph.num_nodes() || P[dst] == -1) {
        return res;
    }

    int v = dst;
    res.nodes.push_back(v);
    while (v != P[v]) {
        const int eid = edge_parent[v];
        if (eid == -1) {
            return PathResult{};
        }
        res.edges.push_back(eid);
        const Edge& e = graph.edge(eid);
        res.total_km += e.km;
        res.total_ms += e.ms;
        v = P[v];
        res.nodes.push_back(v);
    }

    if (v != src) {
        return PathResult{};
    }

    std::reverse(res.nodes.begin(), res.nodes.end());
    std::reverse(res.edges.begin(), res.edges.end());
    res.hops = static_cast<int>(res.edges.size());
    res.reachable = true;
    return res;
}

}  // namespace

PathResult bfs_shortest_path(const NetworkGraph& graph, int src, int dst) {
    if (!is_valid_active_node(graph, src) || !is_valid_active_node(graph, dst)) {
        return PathResult{};
    }

    if (src == dst) {
        PathResult res;
        res.reachable = true;
        res.nodes.push_back(src);
        return res;
    }

    const int n = graph.num_nodes();
    std::vector<bool> visitado(n, false);
    std::vector<int> P(n, -1);
    std::vector<int> edge_parent(n, -1);
    std::queue<int> cola;

    visitado[src] = true;
    P[src] = src;
    cola.push(src);

    bool found = false;
    while (!cola.empty() && !found) {
        const int v = cola.front();
        cola.pop();

        for (const auto& entry : graph.neighbors(v)) {
            if (!graph.is_edge_active(entry.edge_id) || !graph.is_node_active(entry.to)) {
                continue;
            }
            const int u = entry.to;
            if (!visitado[u]) {
                visitado[u] = true;
                P[u] = v;
                edge_parent[u] = entry.edge_id;
                if (u == dst) {
                    found = true;
                    break;
                }
                cola.push(u);
            }
        }
    }

    if (!found) {
        return PathResult{};
    }
    return reconstruct_path(graph, src, dst, P, edge_parent);
}

PathResult dijkstra_linear_shortest_path(const NetworkGraph& graph,
                                         int src,
                                         int dst,
                                         WeightMetric metric) {
    if (!is_valid_active_node(graph, src) || !is_valid_active_node(graph, dst)) {
        return PathResult{};
    }

    if (src == dst) {
        PathResult res;
        res.reachable = true;
        res.nodes.push_back(src);
        return res;
    }

    const int n = graph.num_nodes();
    const double INF = std::numeric_limits<double>::infinity();

    // Arrays exactos de las diapositivas 54-55: D (distancias), P (padres), T (visitados)
    std::vector<double> D(n, INF);
    std::vector<int> P(n, -1);
    std::vector<bool> T(n, false);
    std::vector<int> edge_parent(n, -1);

    D[src] = 0.0;
    P[src] = src;

    for (int i = 0; i < n; ++i) {
        // Seleccionar v con T[v] falso y mínimo D[v]
        int v = -1;
        double min_dist = INF;
        for (int u = 0; u < n; ++u) {
            if (graph.is_node_active(u) && !T[u] && D[u] < min_dist) {
                min_dist = D[u];
                v = u;
            }
        }

        if (v == -1) {
            break;  // no quedan nodos alcanzables
        }
        T[v] = true;
        if (v == dst) {
            break;  // ya tenemos la distancia mínima definitiva hasta dst
        }

        // Para cada nodo w adyacente a v, relajar la arista
        for (const auto& entry : graph.neighbors(v)) {
            if (!graph.is_edge_active(entry.edge_id) || !graph.is_node_active(entry.to)) {
                continue;
            }
            const int w = entry.to;
            const Edge& e = graph.edge(entry.edge_id);
            const double cost = edge_weight(e, metric);
            if (!T[w] && D[v] + cost < D[w]) {
                D[w] = D[v] + cost;
                P[w] = v;
                edge_parent[w] = entry.edge_id;
            }
        }
    }

    if (!T[dst]) {
        return PathResult{};
    }
    return reconstruct_path(graph, src, dst, P, edge_parent);
}

PathResult dijkstra_shortest_path(const NetworkGraph& graph,
                                  int src,
                                  int dst,
                                  WeightMetric metric) {
    if (!is_valid_active_node(graph, src) || !is_valid_active_node(graph, dst)) {
        return PathResult{};
    }

    if (src == dst) {
        PathResult res;
        res.reachable = true;
        res.nodes.push_back(src);
        return res;
    }

    const int n = graph.num_nodes();
    const double INF = std::numeric_limits<double>::infinity();

    std::vector<double> D(n, INF);
    std::vector<int> P(n, -1);
    std::vector<bool> T(n, false);
    std::vector<int> edge_parent(n, -1);

    // Cola de prioridad mínima: (distancia_provisional, nodo) — optimización diap. 58
    using QueueItem = std::pair<double, int>;
    std::priority_queue<QueueItem, std::vector<QueueItem>, std::greater<QueueItem>> pq;

    D[src] = 0.0;
    P[src] = src;
    pq.push({0.0, src});

    while (!pq.empty()) {
        const int v = pq.top().second;
        pq.pop();

        // Descartar entradas obsoletas si v ya fue fijado en T
        if (T[v]) {
            continue;
        }
        T[v] = true;
        if (v == dst) {
            break;
        }

        for (const auto& entry : graph.neighbors(v)) {
            if (!graph.is_edge_active(entry.edge_id) || !graph.is_node_active(entry.to)) {
                continue;
            }
            const int w = entry.to;
            const Edge& e = graph.edge(entry.edge_id);
            const double cost = edge_weight(e, metric);
            if (!T[w] && D[v] + cost < D[w]) {
                D[w] = D[v] + cost;
                P[w] = v;
                edge_parent[w] = entry.edge_id;
                pq.push({D[w], w});
            }
        }
    }

    if (!T[dst]) {
        return PathResult{};
    }
    return reconstruct_path(graph, src, dst, P, edge_parent);
}
