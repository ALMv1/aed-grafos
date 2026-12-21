#include "grafo.hpp"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <limits>
#include <queue>
#include <utility>
#include <vector>

namespace {

// --- Utilidades Bloque 1 (Persona A) ---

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

// --- Utilidades Bloque 2 (Persona B) ---

// Estructura Union-Find (Disjoint Set Union) con compresión de caminos y unión por rango.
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

// ============================================================================
// Bloque 1 — Caminos mínimos (Persona A)
//   - BFS con cola FIFO y array de padres: diap. 26 y 56. Orden: O(|V| + |E|).
//   - Dijkstra lineal con D[], P[], T[]:   diap. 54-56.   Orden: O(|V|^2).
//   - Dijkstra con min-heap:               diap. 58.      Orden: O((|V|+|E|) log |V|).
// ============================================================================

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

    std::vector<double> D(n, INF);
    std::vector<int> P(n, -1);
    std::vector<bool> T(n, false);
    std::vector<int> edge_parent(n, -1);

    D[src] = 0.0;
    P[src] = src;

    for (int i = 0; i < n; ++i) {
        int v = -1;
        double min_dist = INF;
        for (int u = 0; u < n; ++u) {
            if (graph.is_node_active(u) && !T[u] && D[u] < min_dist) {
                min_dist = D[u];
                v = u;
            }
        }

        if (v == -1) {
            break;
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

    using QueueItem = std::pair<double, int>;
    std::priority_queue<QueueItem, std::vector<QueueItem>, std::greater<QueueItem>> pq;

    D[src] = 0.0;
    P[src] = src;
    pq.push({0.0, src});

    while (!pq.empty()) {
        const int v = pq.top().second;
        pq.pop();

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

// ============================================================================
// Bloques 2 y 3 — MST y Vulnerabilidad (Persona B)
//   - Kruskal con Union-Find:           diap. 45-48. Orden: O(|E| log |E|).
//   - Prim lineal (key, parent, inMST): diap. 42-43. Orden: O(|V|^2).
//   - Prim optimizado (min-heap):       variante dispersa. Orden: O((|V|+|E|) log |V|).
//   - Componentes conexas (BFS):        diap. 33-34. Orden: O(|V| + |E|).
//   - Tarjan puntos de articulación:    diap. 84-88. Orden: O(|V| + |E|).
//   - Tarjan puentes críticos:          variación bajo[w] > ndfs[v]. Orden: O(|V| + |E|).
// ============================================================================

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
    std::vector<double> key(n, INF);
    std::vector<int> parent(n, -1);
    std::vector<int> parent_edge(n, -1);
    std::vector<bool> inMST(n, false);
    res.edge_ids.reserve(active_nodes - 1);

    for (int iter = 0; iter < active_nodes; ++iter) {
        int u = -1;
        double min_key = INF;
        for (int x = 0; x < n; ++x) {
            if (graph.is_node_active(x) && !inMST[x] && key[x] < min_key) {
                min_key = key[x];
                u = x;
            }
        }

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
                    if (children >= 2) {
                        is_ap[u] = true;
                    }
                } else if (!stack.empty()) {
                    Frame& parent = stack.back();
                    ++parent.children;
                    bajo[parent.u] = std::min(bajo[parent.u], bajo[u]);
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

    std::sort(res.all_bridge_edge_ids.begin(), res.all_bridge_edge_ids.end());
    std::sort(res.single_cable_bridge_edge_ids.begin(),
              res.single_cable_bridge_edge_ids.end());
    return res;
}
