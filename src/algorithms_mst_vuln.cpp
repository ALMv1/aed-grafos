#include "algorithms.hpp"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <limits>
#include <queue>
#include <utility>
#include <vector>

// ============================================================================
// Bloques 2 y 3 — MST y Vulnerabilidad (Persona B)
// Basado en el temario de AED I, Tema 4 (Grafos):
//   - Kruskal con Union-Find:                 diap. 45-48. Orden: O(|E| log |E|).
//   - Prim lineal (key[], parent[], inMST[]): diap. 42-43 y 48. Orden: O(|V|^2).
//   - Prim optimizado (cola de prioridad):    variante para grafos dispersos,
//     análoga a la optimización de Dijkstra en diap. 58. Orden: O((|V|+|E|) log |V|).
//   - Componentes conexas (BFS):              diap. 33-34. Orden: O(|V| + |E|).
//   - Tarjan puntos de articulación (ndfs[], bajo[], bajo[w] >= ndfs[v]):
//                                             diap. 84-88. Orden: O(|V| + |E|).
//   - Tarjan puentes (variación directa con bajo[w] > ndfs[v]):
//                                             Orden: O(|V| + |E|).
// ============================================================================

namespace {

// Estructura Union-Find (Disjoint Set Union) lista para Kruskal.
struct UnionFind {
    std::vector<int> parent;
    std::vector<int> rank;

    explicit UnionFind(int n) : parent(n), rank(n, 0) {
        for (int i = 0; i < n; ++i) {
            parent[i] = i;
        }
    }

    int find(int x) {
        while (parent[x] != x) {
            parent[x] = parent[parent[x]];
            x = parent[x];
        }
        return x;
    }

    bool unite(int a, int b) {
        int ra = find(a);
        int rb = find(b);
        if (ra == rb) {
            return false;
        }
        if (rank[ra] < rank[rb]) {
            std::swap(ra, rb);
        }
        parent[rb] = ra;
        if (rank[ra] == rank[rb]) {
            ++rank[ra];
        }
        return true;
    }
};

}  // namespace

MSTResult kruskal_mst(const NetworkGraph& graph, WeightMetric metric) {
    const int n = graph.num_nodes();
    const int active_nodes = graph.active_node_count();
    MSTResult res;
    if (active_nodes == 0) {
        return res;
    }

    struct WeightedEdge {
        double weight;
        int edge_id;
        int u;
        int v;
    };

    std::vector<WeightedEdge> candidates;
    candidates.reserve(graph.num_edges());
    for (const auto& e : graph.edges()) {
        if (!graph.is_edge_active(e.id) || !graph.is_node_active(e.u) ||
            !graph.is_node_active(e.v)) {
            continue;
        }
        candidates.push_back(WeightedEdge{edge_weight(e, metric), e.id, e.u, e.v});
    }

    // Orden determinista por peso y luego por edge_id para reproducibilidad
    std::sort(candidates.begin(), candidates.end(),
              [](const WeightedEdge& a, const WeightedEdge& b) {
                  if (a.weight != b.weight) {
                      return a.weight < b.weight;
                  }
                  return a.edge_id < b.edge_id;
              });

    UnionFind uf(n);
    res.edge_ids.reserve(active_nodes - 1);

    for (const auto& c : candidates) {
        if (uf.unite(c.u, c.v)) {
            res.total_cost += c.weight;
            res.edge_ids.push_back(c.edge_id);
            ++res.edges_used;
            if (res.edges_used == active_nodes - 1) {
                break;
            }
        }
    }

    res.is_spanning = (res.edges_used == active_nodes - 1);
    return res;
}

MSTResult prim_linear_mst(const NetworkGraph& graph, WeightMetric metric) {
    const int n = graph.num_nodes();
    const int active_nodes = graph.active_node_count();
    MSTResult res;
    if (active_nodes == 0) {
        return res;
    }

    const double INF = std::numeric_limits<double>::infinity();
    // Arrays exactos de las diapositivas 42-43: key[], parent[], inMST[]
    std::vector<double> key(n, INF);
    std::vector<int> parent(n, -1);
    std::vector<int> parent_edge(n, -1);
    std::vector<bool> inMST(n, false);
    res.edge_ids.reserve(active_nodes - 1);

    for (int iter = 0; iter < active_nodes; ++iter) {
        // Búsqueda lineal del vértice activo no incluido con menor key[u]
        int u = -1;
        double min_key = INF;
        for (int x = 0; x < n; ++x) {
            if (graph.is_node_active(x) && !inMST[x] && key[x] < min_key) {
                min_key = key[x];
                u = x;
            }
        }

        // Si el grafo no es conexo, iniciar una nueva componente (bosque mínimo)
        if (u == -1) {
            for (int x = 0; x < n; ++x) {
                if (graph.is_node_active(x) && !inMST[x]) {
                    u = x;
                    key[u] = 0.0;
                    break;
                }
            }
        }

        if (u == -1) {
            break;
        }

        inMST[u] = true;
        if (parent_edge[u] != -1) {
            res.total_cost += key[u];
            res.edge_ids.push_back(parent_edge[u]);
            ++res.edges_used;
        }

        for (const auto& entry : graph.neighbors(u)) {
            if (!graph.is_edge_active(entry.edge_id) || !graph.is_node_active(entry.to)) {
                continue;
            }
            const int v = entry.to;
            const double w = edge_weight(graph.edge(entry.edge_id), metric);
            if (!inMST[v] &&
                (w < key[v] ||
                 (w == key[v] && (parent_edge[v] == -1 || entry.edge_id < parent_edge[v])))) {
                key[v] = w;
                parent[v] = u;
                parent_edge[v] = entry.edge_id;
            }
        }
    }

    res.is_spanning = (res.edges_used == active_nodes - 1);
    return res;
}

MSTResult prim_mst(const NetworkGraph& graph, WeightMetric metric) {
    const int n = graph.num_nodes();
    const int active_nodes = graph.active_node_count();
    MSTResult res;
    if (active_nodes == 0) {
        return res;
    }

    struct PrimItem {
        double weight;
        int node;
        int edge_id;

        bool operator>(const PrimItem& other) const {
            if (weight != other.weight) {
                return weight > other.weight;
            }
            return edge_id > other.edge_id;
        }
    };

    std::vector<bool> in_mst(n, false);
    std::priority_queue<PrimItem, std::vector<PrimItem>, std::greater<PrimItem>> pq;
    res.edge_ids.reserve(active_nodes - 1);

    for (int start = 0; start < n; ++start) {
        if (!graph.is_node_active(start) || in_mst[start]) {
            continue;
        }

        in_mst[start] = true;
        for (const auto& entry : graph.neighbors(start)) {
            if (!graph.is_edge_active(entry.edge_id) || !graph.is_node_active(entry.to) ||
                in_mst[entry.to]) {
                continue;
            }
            pq.push(PrimItem{edge_weight(graph.edge(entry.edge_id), metric),
                             entry.to,
                             entry.edge_id});
        }

        while (!pq.empty()) {
            const PrimItem cur = pq.top();
            pq.pop();

            if (in_mst[cur.node]) {
                continue;
            }

            in_mst[cur.node] = true;
            res.total_cost += cur.weight;
            res.edge_ids.push_back(cur.edge_id);
            ++res.edges_used;

            for (const auto& entry : graph.neighbors(cur.node)) {
                if (!graph.is_edge_active(entry.edge_id) || !graph.is_node_active(entry.to) ||
                    in_mst[entry.to]) {
                    continue;
                }
                pq.push(PrimItem{edge_weight(graph.edge(entry.edge_id), metric),
                                 entry.to,
                                 entry.edge_id});
            }
        }
    }

    res.is_spanning = (res.edges_used == active_nodes - 1);
    return res;
}

ComponentsResult connected_components(const NetworkGraph& graph) {
    const int n = graph.num_nodes();
    ComponentsResult res;
    res.component_of.assign(n, -1);

    std::queue<int> q;
    for (int start = 0; start < n; ++start) {
        if (!graph.is_node_active(start) || res.component_of[start] != -1) {
            continue;
        }

        const int comp_id = res.count++;
        int size = 0;
        res.component_of[start] = comp_id;
        q.push(start);

        while (!q.empty()) {
            const int u = q.front();
            q.pop();
            ++size;

            for (const auto& entry : graph.neighbors(u)) {
                if (!graph.is_edge_active(entry.edge_id) || !graph.is_node_active(entry.to)) {
                    continue;
                }
                if (res.component_of[entry.to] == -1) {
                    res.component_of[entry.to] = comp_id;
                    q.push(entry.to);
                }
            }
        }

        res.component_sizes.push_back(size);
    }

    std::sort(res.component_sizes.begin(), res.component_sizes.end(), std::greater<int>());
    if (!res.component_sizes.empty()) {
        res.largest_size = res.component_sizes.front();
    }
    return res;
}

ArticulationResult tarjan_articulation_points(const NetworkGraph& graph) {
    const int n = graph.num_nodes();
    ArticulationResult res;
    if (n == 0) {
        return res;
    }

    // DFS iterativo siguiendo ndfs[] y bajo[] de las diapositivas 87-88
    struct Frame {
        int u;
        int parent_edge;
        int children;
        std::size_t next_idx;
    };

    std::vector<int> ndfs(n, -1);
    std::vector<int> bajo(n, 0);
    std::vector<bool> is_ap(n, false);
    std::vector<Frame> stack;
    int timer = 0;

    for (int start = 0; start < n; ++start) {
        if (!graph.is_node_active(start) || ndfs[start] != -1) {
            continue;
        }

        ndfs[start] = bajo[start] = timer++;
        stack.push_back(Frame{start, -1, 0, 0});

        while (!stack.empty()) {
            const int u = stack.back().u;
            const int parent_edge = stack.back().parent_edge;
            std::size_t& next_idx = stack.back().next_idx;
            const auto& nbrs = graph.neighbors(u);

            if (next_idx < nbrs.size()) {
                const AdjEntry entry = nbrs[next_idx++];
                if (!graph.is_edge_active(entry.edge_id) || !graph.is_node_active(entry.to)) {
                    continue;
                }
                if (entry.edge_id == parent_edge) {
                    continue;
                }
                if (ndfs[entry.to] == -1) {
                    ndfs[entry.to] = bajo[entry.to] = timer++;
                    stack.push_back(Frame{entry.to, entry.edge_id, 0, 0});
                } else {
                    bajo[u] = std::min(bajo[u], ndfs[entry.to]);
                }
            } else {
                const int children = stack.back().children;
                stack.pop_back();
                if (parent_edge == -1) {
                    // Regla 3 (diap. 87): la raíz es punto de articulación iff tiene >= 2 hijos
                    if (children >= 2) {
                        is_ap[u] = true;
                    }
                } else if (!stack.empty()) {
                    Frame& parent = stack.back();
                    ++parent.children;
                    bajo[parent.u] = std::min(bajo[parent.u], bajo[u]);
                    // Regla 4 (diap. 87): v es AP si tiene hijo w con bajo[w] >= ndfs[v]
                    if (parent.parent_edge != -1 && bajo[u] >= ndfs[parent.u]) {
                        is_ap[parent.u] = true;
                    }
                }
            }
        }
    }

    for (int u = 0; u < n; ++u) {
        if (is_ap[u]) {
            res.node_ids.push_back(u);
        }
    }
    return res;
}

BridgeResult tarjan_bridges(const NetworkGraph& graph) {
    const int n = graph.num_nodes();
    BridgeResult res;
    if (n == 0) {
        return res;
    }

    // DFS iterativo (variación directa de diap. 87-88 con condición bajo[w] > ndfs[v])
    struct Frame {
        int u;
        int parent_edge;
        std::size_t next_idx;
    };

    std::vector<int> ndfs(n, -1);
    std::vector<int> bajo(n, 0);
    std::vector<Frame> stack;
    int timer = 0;

    for (int start = 0; start < n; ++start) {
        if (!graph.is_node_active(start) || ndfs[start] != -1) {
            continue;
        }

        ndfs[start] = bajo[start] = timer++;
        stack.push_back(Frame{start, -1, 0});

        while (!stack.empty()) {
            const int u = stack.back().u;
            const int parent_edge = stack.back().parent_edge;
            std::size_t& next_idx = stack.back().next_idx;
            const auto& nbrs = graph.neighbors(u);

            if (next_idx < nbrs.size()) {
                const AdjEntry entry = nbrs[next_idx++];
                if (!graph.is_edge_active(entry.edge_id) || !graph.is_node_active(entry.to)) {
                    continue;
                }
                if (entry.edge_id == parent_edge) {
                    continue;
                }
                if (ndfs[entry.to] == -1) {
                    ndfs[entry.to] = bajo[entry.to] = timer++;
                    stack.push_back(Frame{entry.to, entry.edge_id, 0});
                } else {
                    bajo[u] = std::min(bajo[u], ndfs[entry.to]);
                }
            } else {
                stack.pop_back();
                if (!stack.empty()) {
                    const int parent = stack.back().u;
                    bajo[parent] = std::min(bajo[parent], bajo[u]);
                    if (bajo[u] > ndfs[parent]) {
                        res.all_bridge_edge_ids.push_back(parent_edge);
                        if (graph.edge(parent_edge).cable_count == 1) {
                            res.single_cable_bridge_edge_ids.push_back(parent_edge);
                        }
                    }
                }
            }
        }
    }

    // Orden determinista de salida para reproducibilidad
    std::sort(res.all_bridge_edge_ids.begin(), res.all_bridge_edge_ids.end());
    std::sort(res.single_cable_bridge_edge_ids.begin(),
              res.single_cable_bridge_edge_ids.end());
    return res;
}
