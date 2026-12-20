#include "algorithms.hpp"

#include <algorithm>
#include <limits>
#include <queue>
#include <utility>
#include <vector>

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

PathResult bfs_shortest_path(const NetworkGraph& graph, int src, int dst) {
    // TODO (Fase 3 - Persona A):
    // 1. Comprobar validez/actividad de src y dst (si src == dst, devolver ruta trivial).
    // 2. Cola FIFO + arrays visited, parent_node y parent_edge.
    // 3. Reconstruir nodes, edges, hops, total_km y total_ms desde dst hasta src.
    (void)graph;
    (void)src;
    (void)dst;
    return PathResult{};
}

PathResult dijkstra_shortest_path(const NetworkGraph& graph,
                                  int src,
                                  int dst,
                                  WeightMetric metric) {
    // TODO (Fase 3 - Persona A):
    // 1. Cola de prioridad mínima (distancia_acumulada, nodo).
    // 2. Relajar solo aristas y nodos activos usando edge_weight(e, metric).
    // 3. Reconstruir nodes, edges, hops, total_km y total_ms.
    (void)graph;
    (void)src;
    (void)dst;
    (void)metric;
    return PathResult{};
}

MSTResult kruskal_mst(const NetworkGraph& graph, WeightMetric metric) {
    // TODO (Fase 3 - Persona B):
    // 1. Recoger aristas activas (entre nodos activos) y ordenarlas por edge_weight.
    // 2. Recorrer en orden usando UnionFind(graph.num_nodes()).
    // 3. Acumular total_cost, edge_ids y marcar is_spanning = (edges_used == V_act - 1).
    //    Nota: si el grafo tiene varias componentes, devolverá un bosque mínimo (MSF).
    (void)graph;
    (void)metric;
    return MSTResult{};
}

MSTResult prim_mst(const NetworkGraph& graph, WeightMetric metric) {
    // TODO (Fase 3 - Persona B):
    // 1. Iterar sobre todos los nodos activos no visitados (para soportar grafos no conexos).
    // 2. Desde cada semilla, expandir con cola de prioridad mínima (peso, nodo, edge_id).
    // 3. Acumular total_cost, edge_ids y marcar is_spanning = (edges_used == V_act - 1).
    (void)graph;
    (void)metric;
    return MSTResult{};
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
    // TODO (Fase 3 - Persona B):
    // 1. DFS iterativo o recursivo manteniendo tin[u] (tiempo de entrada), low[u] y timer.
    // 2. Ignorar aristas y nodos inactivos.
    // 3. Si low[v] > tin[u], la arista edge_id es puente -> añadir a all_bridge_edge_ids.
    //    Si además graph.edge(edge_id).cable_count == 1 -> añadir a single_cable_bridge_edge_ids.
    (void)graph;
    return BridgeResult{};
}
