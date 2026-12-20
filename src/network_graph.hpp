#ifndef NETWORK_GRAPH_HPP
#define NETWORK_GRAPH_HPP

#include <string>
#include <vector>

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
    void load_from_file(const std::string& graph_path);

    // Metadatos opcionales (submarine_edges.tsv): u v km ms cable_count cables
    // Permite distinguir puentes reales (cable_count == 1) de tramos redundantes.
    void load_edges_metadata(const std::string& edges_tsv_path);

    // Metadatos opcionales (submarine_nodes.tsv): id slug name country lat lon
    void load_nodes_metadata(const std::string& nodes_tsv_path);

    // Consulta de dimensiones y estadísticas básicas
    int num_nodes() const { return static_cast<int>(adj_.size()); }
    int num_edges() const { return static_cast<int>(edges_.size()); }
    int active_edge_count() const;
    int active_node_count() const;
    int degree(int u, bool only_active = true) const;
    double avg_degree(bool only_active = true) const;
    int max_degree(bool only_active = true) const;

    // Acceso a listas de adyacencia, aristas y nodos
    const std::vector<AdjEntry>& neighbors(int u) const { return adj_.at(u); }
    const std::vector<Edge>& edges() const { return edges_; }
    const Edge& edge(int edge_id) const { return edges_.at(edge_id); }
    const std::vector<NodeInfo>& nodes() const { return nodes_; }
    const NodeInfo& node(int node_id) const { return nodes_.at(node_id); }
    bool has_node_metadata() const { return has_node_metadata_; }
    bool has_edge_metadata() const { return has_edge_metadata_; }

    // Devuelve una etiqueta legible ("Ciudad (País)" si hay metadatos)
    std::string node_label(int node_id) const;

    // Busca el edge_id entre u y v, o -1 si no existe
    int find_edge_id(int u, int v) const;

    // Activación / desactivación en O(1) para simular cortes sin recargar el grafo
    void set_edge_active(int edge_id, bool active);
    bool is_edge_active(int edge_id) const { return active_edge_.at(edge_id); }
    void set_node_active(int node_id, bool active);
    bool is_node_active(int node_id) const { return active_node_.at(node_id); }
    void reset_active();

private:
    std::vector<std::vector<AdjEntry>> adj_;
    std::vector<Edge> edges_;
    std::vector<NodeInfo> nodes_;
    std::vector<bool> active_edge_;
    std::vector<bool> active_node_;
    bool has_node_metadata_ = false;
    bool has_edge_metadata_ = false;

    void check_node_id(int id) const;
    void check_edge_id(int id) const;
};

#endif  // NETWORK_GRAPH_HPP
