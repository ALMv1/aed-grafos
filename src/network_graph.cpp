#include "network_graph.hpp"

#include <algorithm>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>

void NetworkGraph::check_node_id(int id) const {
    if (id < 0 || id >= num_nodes()) {
        throw std::out_of_range("ID de nodo fuera de rango: " + std::to_string(id));
    }
}

void NetworkGraph::check_edge_id(int id) const {
    if (id < 0 || id >= num_edges()) {
        throw std::out_of_range("ID de arista fuera de rango: " + std::to_string(id));
    }
}

void NetworkGraph::load_from_file(const std::string& graph_path) {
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

void NetworkGraph::load_edges_metadata(const std::string& edges_tsv_path) {
    std::ifstream in(edges_tsv_path);
    if (!in.is_open()) {
        throw std::runtime_error("No se pudo abrir el TSV de aristas: " + edges_tsv_path);
    }

    std::string line;
    // Saltar cabecera: u\tv\tkm\tms\tcable_count\tcables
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

void NetworkGraph::load_nodes_metadata(const std::string& nodes_tsv_path) {
    std::ifstream in(nodes_tsv_path);
    if (!in.is_open()) {
        throw std::runtime_error("No se pudo abrir el TSV de nodos: " + nodes_tsv_path);
    }

    std::string line;
    // Saltar cabecera: id\tslug\tname\tcountry\tlat\tlon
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

int NetworkGraph::active_edge_count() const {
    int count = 0;
    for (const auto& e : edges_) {
        if (active_edge_[e.id] && active_node_[e.u] && active_node_[e.v]) {
            ++count;
        }
    }
    return count;
}

int NetworkGraph::active_node_count() const {
    return static_cast<int>(std::count(active_node_.begin(), active_node_.end(), true));
}

int NetworkGraph::degree(int u, bool only_active) const {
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

double NetworkGraph::avg_degree(bool only_active) const {
    int n = only_active ? active_node_count() : num_nodes();
    if (n == 0) {
        return 0.0;
    }
    int m = only_active ? active_edge_count() : num_edges();
    return 2.0 * static_cast<double>(m) / static_cast<double>(n);
}

int NetworkGraph::max_degree(bool only_active) const {
    int best = 0;
    for (int u = 0; u < num_nodes(); ++u) {
        best = std::max(best, degree(u, only_active));
    }
    return best;
}

std::string NetworkGraph::node_label(int node_id) const {
    check_node_id(node_id);
    if (!has_node_metadata_ || nodes_[node_id].name.empty()) {
        return "node_" + std::to_string(node_id);
    }
    return nodes_[node_id].name;
}

int NetworkGraph::find_edge_id(int u, int v) const {
    if (u < 0 || u >= num_nodes() || v < 0 || v >= num_nodes()) {
        return -1;
    }
    // Buscar en la lista de adyacencia más corta
    int src = (adj_[u].size() <= adj_[v].size()) ? u : v;
    int target = (src == u) ? v : u;
    for (const auto& entry : adj_[src]) {
        if (entry.to == target) {
            return entry.edge_id;
        }
    }
    return -1;
}

void NetworkGraph::set_edge_active(int edge_id, bool active) {
    check_edge_id(edge_id);
    active_edge_[edge_id] = active;
}

void NetworkGraph::set_node_active(int node_id, bool active) {
    check_node_id(node_id);
    active_node_[node_id] = active;
}

void NetworkGraph::reset_active() {
    std::fill(active_edge_.begin(), active_edge_.end(), true);
    std::fill(active_node_.begin(), active_node_.end(), true);
}
