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
// Algoritmos: Kruskal, Prim, Componentes Conexas y Puentes de Tarjan.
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

BridgeResult tarjan_bridges(const NetworkGraph& graph) {
    const int n = graph.num_nodes();
    BridgeResult res;
    if (n == 0) {
        return res;
    }

    // DFS iterativo para evitar desbordamiento de pila en grafos profundos
    struct Frame {
        int u;
        int parent_edge;
        std::size_t next_idx;
    };

    std::vector<int> tin(n, -1);
    std::vector<int> low(n, 0);
    std::vector<Frame> stack;
    int timer = 0;

    for (int start = 0; start < n; ++start) {
        if (!graph.is_node_active(start) || tin[start] != -1) {
            continue;
        }

        tin[start] = low[start] = timer++;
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
                if (tin[entry.to] == -1) {
                    tin[entry.to] = low[entry.to] = timer++;
                    stack.push_back(Frame{entry.to, entry.edge_id, 0});
                } else {
                    low[u] = std::min(low[u], tin[entry.to]);
                }
            } else {
                stack.pop_back();
                if (!stack.empty()) {
                    const int parent = stack.back().u;
                    low[parent] = std::min(low[parent], low[u]);
                    if (low[u] > tin[parent]) {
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
