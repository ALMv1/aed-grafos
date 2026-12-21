#ifndef GRAFO_HPP
#define GRAFO_HPP

#include <algorithm>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

// ============================================================================
// Estructuras base y clase NetworkGraph (header-only)
// ============================================================================

struct Edge {
    int id = -1;
    int u = -1;
    int v = -1;
    double km = 0.0;
    double ms = 0.0;
    int cable_count = 1;  // >1 si se colapsaron cables paralelos entre u y v
};

struct AdjEntry {
    int to = -1;
    int edge_id = -1;
};

struct NodeInfo {
    int id = -1;
    std::string slug;
    std::string name;
    std::string country;
    double lat = 0.0;
    double lon = 0.0;
};

class NetworkGraph {
public:
    NetworkGraph() = default;

    // Carga un grafo no dirigido ponderado en formato:
    //   Primera línea: V E
    //   Resto:         u v km ms
    void load_from_file(const std::string& graph_path) {
        std::ifstream in(graph_path);
        if (!in.is_open()) {
            throw std::runtime_error("No se pudo abrir el fichero de grafo: " + graph_path);
        }

        int V = 0;
        int E = 0;
        if (!(in >> V >> E) || V < 0 || E < 0) {
            throw std::runtime_error("Cabecera inválida (esperado 'V E') en: " + graph_path);
        }

        adj_.assign(V, {});
        edges_.clear();
        edges_.reserve(E);
        nodes_.resize(V);
        for (int i = 0; i < V; ++i) {
            nodes_[i] = NodeInfo{i, "", "", "", 0.0, 0.0};
        }
        active_node_.assign(V, true);
        active_edge_.clear();
        has_node_metadata_ = false;
        has_edge_metadata_ = false;

        int u = 0;
        int v = 0;
        double km = 0.0;
        double ms = 0.0;
        int loaded = 0;

        while (in >> u >> v >> km >> ms) {
            check_node_id(u);
            check_node_id(v);
            if (u == v) {
                throw std::runtime_error("Bucle detectado en el nodo " + std::to_string(u));
            }
            if (km < 0.0 || ms < 0.0) {
                throw std::runtime_error("Peso negativo detectado en arista (" +
                                         std::to_string(u) + ", " + std::to_string(v) + ")");
            }

            int edge_id = static_cast<int>(edges_.size());
            edges_.push_back(Edge{edge_id, u, v, km, ms, 1});
            adj_[u].push_back(AdjEntry{v, edge_id});
            adj_[v].push_back(AdjEntry{u, edge_id});
            active_edge_.push_back(true);
            ++loaded;
        }

        if (loaded != E) {
            throw std::runtime_error("Número de aristas leídas (" + std::to_string(loaded) +
                                     ") no coincide con E=" + std::to_string(E));
        }
    }

    // Metadatos opcionales (submarine_edges.tsv): u v km ms cable_count cables
    // Permite distinguir puentes reales (cable_count == 1) de tramos redundantes.
    void load_edges_metadata(const std::string& edges_tsv_path) {
        std::ifstream in(edges_tsv_path);
        if (!in.is_open()) {
            throw std::runtime_error("No se pudo abrir el TSV de aristas: " + edges_tsv_path);
        }

        std::string line;
        if (!std::getline(in, line)) {
            return;
        }

        int updated = 0;
        while (std::getline(in, line)) {
            if (line.empty()) {
                continue;
            }
            std::istringstream iss(line);
            std::string field;
            std::vector<std::string> cols;
            while (std::getline(iss, field, '\t')) {
                cols.push_back(field);
            }
            if (cols.size() < 5) {
                continue;
            }

            int u = std::stoi(cols[0]);
            int v = std::stoi(cols[1]);
            int cable_count = std::stoi(cols[4]);
            int eid = find_edge_id(u, v);
            if (eid != -1) {
                edges_[eid].cable_count = cable_count;
                ++updated;
            }
        }

        has_edge_metadata_ = (updated > 0);
    }

    // Metadatos opcionales (submarine_nodes.tsv): id slug name country lat lon
    void load_nodes_metadata(const std::string& nodes_tsv_path) {
        std::ifstream in(nodes_tsv_path);
        if (!in.is_open()) {
            throw std::runtime_error("No se pudo abrir el TSV de nodos: " + nodes_tsv_path);
        }

        std::string line;
        if (!std::getline(in, line)) {
            return;
        }

        int updated = 0;
        while (std::getline(in, line)) {
            if (line.empty()) {
                continue;
            }
            std::istringstream iss(line);
            std::string field;
            std::vector<std::string> cols;
            while (std::getline(iss, field, '\t')) {
                cols.push_back(field);
            }
            if (cols.size() < 6) {
                continue;
            }

            int id = std::stoi(cols[0]);
            if (id < 0 || id >= num_nodes()) {
                continue;
            }
            nodes_[id] = NodeInfo{
                id,
                cols[1],
                cols[2],
                cols[3],
                std::stod(cols[4]),
                std::stod(cols[5]),
            };
            ++updated;
        }

        has_node_metadata_ = (updated > 0);
    }

    // Consulta de dimensiones y estadísticas básicas
    int num_nodes() const { return static_cast<int>(adj_.size()); }
    int num_edges() const { return static_cast<int>(edges_.size()); }

    int active_edge_count() const {
        int count = 0;
        for (const auto& e : edges_) {
            if (active_edge_[e.id] && active_node_[e.u] && active_node_[e.v]) {
                ++count;
            }
        }
        return count;
    }

    int active_node_count() const {
        return static_cast<int>(std::count(active_node_.begin(), active_node_.end(), true));
    }

    int degree(int u, bool only_active = true) const {
        check_node_id(u);
        if (!only_active) {
            return static_cast<int>(adj_[u].size());
        }
        if (!active_node_[u]) {
            return 0;
        }
        int deg = 0;
        for (const auto& entry : adj_[u]) {
            if (active_edge_[entry.edge_id] && active_node_[entry.to]) {
                ++deg;
            }
        }
        return deg;
    }

    double avg_degree(bool only_active = true) const {
        int n = only_active ? active_node_count() : num_nodes();
        if (n == 0) {
            return 0.0;
        }
        int m = only_active ? active_edge_count() : num_edges();
        return 2.0 * static_cast<double>(m) / static_cast<double>(n);
    }

    int max_degree(bool only_active = true) const {
        int best = 0;
        for (int u = 0; u < num_nodes(); ++u) {
            best = std::max(best, degree(u, only_active));
        }
        return best;
    }

    // Acceso a listas de adyacencia, aristas y nodos
    const std::vector<AdjEntry>& neighbors(int u) const { return adj_.at(u); }
    const std::vector<Edge>& edges() const { return edges_; }
    const Edge& edge(int edge_id) const { return edges_.at(edge_id); }
    const std::vector<NodeInfo>& nodes() const { return nodes_; }
    const NodeInfo& node(int node_id) const { return nodes_.at(node_id); }
    bool has_node_metadata() const { return has_node_metadata_; }
    bool has_edge_metadata() const { return has_edge_metadata_; }

    std::string node_label(int node_id) const {
        check_node_id(node_id);
        if (!has_node_metadata_ || nodes_[node_id].name.empty()) {
            return "node_" + std::to_string(node_id);
        }
        return nodes_[node_id].name;
    }

    int find_edge_id(int u, int v) const {
        if (u < 0 || u >= num_nodes() || v < 0 || v >= num_nodes()) {
            return -1;
        }
        int src = (adj_[u].size() <= adj_[v].size()) ? u : v;
        int target = (src == u) ? v : u;
        for (const auto& entry : adj_[src]) {
            if (entry.to == target) {
                return entry.edge_id;
            }
        }
        return -1;
    }

    // Activación / desactivación en O(1) para simular cortes sin recargar el grafo
    void set_edge_active(int edge_id, bool active) {
        check_edge_id(edge_id);
        active_edge_[edge_id] = active;
    }

    bool is_edge_active(int edge_id) const { return active_edge_.at(edge_id); }

    void set_node_active(int node_id, bool active) {
        check_node_id(node_id);
        active_node_[node_id] = active;
    }

    bool is_node_active(int node_id) const { return active_node_.at(node_id); }

    void reset_active() {
        std::fill(active_edge_.begin(), active_edge_.end(), true);
        std::fill(active_node_.begin(), active_node_.end(), true);
    }

private:
    std::vector<std::vector<AdjEntry>> adj_;
    std::vector<Edge> edges_;
    std::vector<NodeInfo> nodes_;
    std::vector<bool> active_edge_;
    std::vector<bool> active_node_;
    bool has_node_metadata_ = false;
    bool has_edge_metadata_ = false;

    void check_node_id(int id) const {
        if (id < 0 || id >= num_nodes()) {
            throw std::out_of_range("ID de nodo fuera de rango: " + std::to_string(id));
        }
    }

    void check_edge_id(int id) const {
        if (id < 0 || id >= num_edges()) {
            throw std::out_of_range("ID de arista fuera de rango: " + std::to_string(id));
        }
    }
};

// ============================================================================
// Definiciones y firmas de los 3 bloques de algoritmos (AED I, Tema 4)
// ============================================================================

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

// Camino de menor distancia o latencia usando D, P, T con búsqueda lineal del mínimo
// (Tema 4, diap. 54-56 y 58). Complejidad: O(V^2).
PathResult dijkstra_linear_shortest_path(const NetworkGraph& graph,
                                         int src,
                                         int dst,
                                         WeightMetric metric = WeightMetric::LatencyMs);

// Camino de menor distancia o latencia optimizado con cola de prioridad mínima
// (Tema 4, diap. 58). Complejidad: O((V + E) log V).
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
// (Tema 4, diap. 42-43 y 48). Complejidad: O(V^2).
MSTResult prim_linear_mst(const NetworkGraph& graph,
                          WeightMetric metric = WeightMetric::DistanceKm);

// Árbol/bosque de expansión mínima optimizado con cola de prioridad mínima.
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

// Componentes conexas sobre el subgrafo activo (Tema 4, diap. 33-34). Complejidad: O(V + E).
ComponentsResult connected_components(const NetworkGraph& graph);

struct ArticulationResult {
    std::vector<int> node_ids;  // nodos cuya eliminación aumenta el número de componentes
};

// Puntos de articulación con Tarjan: bajo[w] >= ndfs[v] (Tema 4, diap. 84-88). Complejidad: O(V + E).
ArticulationResult tarjan_articulation_points(const NetworkGraph& graph);

struct BridgeResult {
    std::vector<int> all_bridge_edge_ids;           // todos los puentes en el grafo simple
    std::vector<int> single_cable_bridge_edge_ids;  // puentes reales (cable_count == 1)
};

// Detección de puentes críticos con Tarjan: bajo[w] > ndfs[v]. Complejidad: O(V + E).
BridgeResult tarjan_bridges(const NetworkGraph& graph);

#endif  // GRAFO_HPP
