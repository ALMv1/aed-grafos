#include <algorithm>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>

#include "algorithms.hpp"
#include "network_graph.hpp"

namespace {

struct CliOptions {
    std::string graph_path = "data/processed/submarine_graph.txt";
    std::string edges_path;
    std::string nodes_path;
    int src = -1;
    int dst = -1;
};

CliOptions parse_args(int argc, char* argv[]) {
    CliOptions opts;
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--graph" && i + 1 < argc) {
            opts.graph_path = argv[++i];
        } else if (arg == "--edges" && i + 1 < argc) {
            opts.edges_path = argv[++i];
        } else if (arg == "--nodes" && i + 1 < argc) {
            opts.nodes_path = argv[++i];
        } else if (arg == "--src" && i + 1 < argc) {
            opts.src = std::stoi(argv[++i]);
        } else if (arg == "--dst" && i + 1 < argc) {
            opts.dst = std::stoi(argv[++i]);
        } else if (arg == "--help" || arg == "-h") {
            std::cout << "Uso: " << argv[0]
                      << " [--graph <ruta>] [--edges <tsv>] [--nodes <tsv>]"
                      << " [--src <id>] [--dst <id>]\n";
            std::exit(0);
        } else {
            throw std::invalid_argument("Argumento desconocido o incompleto: " + arg);
        }
    }
    return opts;
}

int find_node_by_slug(const NetworkGraph& graph, const std::string& slug) {
    if (!graph.has_node_metadata()) {
        return -1;
    }
    for (const auto& node : graph.nodes()) {
        if (node.slug == slug) {
            return node.id;
        }
    }
    return -1;
}

}  // namespace

int main(int argc, char* argv[]) {
    try {
        const CliOptions opts = parse_args(argc, argv);

        NetworkGraph graph;
        graph.load_from_file(opts.graph_path);
        if (!opts.edges_path.empty()) {
            graph.load_edges_metadata(opts.edges_path);
        }
        if (!opts.nodes_path.empty()) {
            graph.load_nodes_metadata(opts.nodes_path);
        }

        const ComponentsResult comps = connected_components(graph);

        std::cout << "=== Verificación de carga (Fase 2) ===\n";
        std::cout << "Grafo:               " << opts.graph_path << "\n";
        std::cout << "Nodos (V):           " << graph.num_nodes() << "\n";
        std::cout << "Aristas (E):         " << graph.num_edges() << "\n";
        std::cout << std::fixed << std::setprecision(2);
        std::cout << "Grado medio:         " << graph.avg_degree() << "\n";
        std::cout << "Grado máximo:        " << graph.max_degree() << "\n";
        std::cout << "Componentes conexas: " << comps.count
                  << " (componente gigante: " << comps.largest_size << " nodos)\n";

        if (!comps.component_sizes.empty()) {
            std::cout << "Top 5 componentes:   ";
            const int show = std::min(5, static_cast<int>(comps.component_sizes.size()));
            for (int i = 0; i < show; ++i) {
                if (i > 0) std::cout << ", ";
                std::cout << comps.component_sizes[i];
            }
            std::cout << "\n";
        }

        if (graph.has_edge_metadata()) {
            int single_cable = 0;
            int parallel = 0;
            for (const auto& e : graph.edges()) {
                if (e.cable_count > 1) {
                    ++parallel;
                } else {
                    ++single_cable;
                }
            }
            std::cout << "Aristas cable único: " << single_cable
                      << " | paralelas (>1): " << parallel << "\n";
        }

        if (graph.has_node_metadata() && graph.num_nodes() > 0) {
            std::cout << "Ejemplo nodo 0:      " << graph.node_label(0) << "\n";
        }

        // Comprobación rápida del mecanismo de desactivación de aristas
        if (graph.num_edges() > 0) {
            const int before = graph.active_edge_count();
            graph.set_edge_active(0, false);
            const int during = graph.active_edge_count();
            graph.reset_active();
            const int after = graph.active_edge_count();
            std::cout << "Test corte arista 0: activas " << before << " -> "
                      << during << " -> " << after << "\n";
        }

        // --- Verificación rápida Bloque 1: caminos mínimos (Persona A) ---
        int src = opts.src;
        int dst = opts.dst;
        if (src == -1 || dst == -1) {
            // Ejemplo representativo si el dataset es TeleGeography
            src = find_node_by_slug(graph, "bilbao-spain");
            dst = find_node_by_slug(graph, "tuas-singapore");
            if (src == -1 || dst == -1) {
                // Respaldo genérico para cualquier otro grafo
                src = 0;
                dst = graph.num_nodes() - 1;
            }
        }

        if (src >= 0 && dst >= 0 && src < graph.num_nodes() && dst < graph.num_nodes()) {
            const auto t0 = std::chrono::steady_clock::now();
            const PathResult bfs = bfs_shortest_path(graph, src, dst);
            const auto t1 = std::chrono::steady_clock::now();
            const PathResult d_lin =
                dijkstra_linear_shortest_path(graph, src, dst, WeightMetric::LatencyMs);
            const auto t2 = std::chrono::steady_clock::now();
            const PathResult d_pq =
                dijkstra_shortest_path(graph, src, dst, WeightMetric::LatencyMs);
            const auto t3 = std::chrono::steady_clock::now();

            const double bfs_us =
                std::chrono::duration<double, std::micro>(t1 - t0).count();
            const double d_lin_us =
                std::chrono::duration<double, std::micro>(t2 - t1).count();
            const double d_pq_us =
                std::chrono::duration<double, std::micro>(t3 - t2).count();

            std::cout << "\n=== Verificación Bloque 1 (Persona A) ===\n";
            std::cout << "Ruta: " << graph.node_label(src) << " -> "
                      << graph.node_label(dst) << "\n";
            if (bfs.reachable && d_lin.reachable && d_pq.reachable) {
                std::cout << "BFS (menos saltos):       " << bfs.hops << " saltos, "
                          << bfs.total_km << " km, " << std::setprecision(3) << bfs.total_ms
                          << " ms (" << std::setprecision(1) << bfs_us << " us)\n";
                std::cout << std::setprecision(2);
                std::cout << "Dijkstra O(V^2) lineal:   " << d_lin.hops << " saltos, "
                          << d_lin.total_km << " km, " << std::setprecision(3) << d_lin.total_ms
                          << " ms (" << std::setprecision(1) << d_lin_us << " us)\n";
                std::cout << std::setprecision(2);
                std::cout << "Dijkstra O((V+E) log V):  " << d_pq.hops << " saltos, "
                          << d_pq.total_km << " km, " << std::setprecision(3) << d_pq.total_ms
                          << " ms (" << std::setprecision(1) << d_pq_us << " us)\n";

                const bool same_cost = std::fabs(d_lin.total_ms - d_pq.total_ms) < 1e-6;
                std::cout << "Coinciden ambas Dijkstra: " << (same_cost ? "SI" : "NO") << "\n";

                // Simulación de corte de la ruta óptima (delta ms)
                for (int eid : d_pq.edges) {
                    graph.set_edge_active(eid, false);
                }
                const PathResult backup =
                    dijkstra_shortest_path(graph, src, dst, WeightMetric::LatencyMs);
                graph.reset_active();

                if (backup.reachable) {
                    std::cout << std::setprecision(2);
                    std::cout << "Ruta alternativa:         " << backup.hops << " saltos, "
                              << backup.total_km << " km, " << std::setprecision(3)
                              << backup.total_ms << " ms (delta +"
                              << (backup.total_ms - d_pq.total_ms) << " ms)\n";
                } else {
                    std::cout << "Ruta alternativa:         DESCONECTADO al cortar la ruta óptima\n";
                }
            } else {
                std::cout << "Destino inalcanzable desde el origen seleccionado.\n";
            }
        }

        // TODO (Fase 4): ejecutar benchmarks con std::chrono y exportar CSVs a results/.
        return 0;
    } catch (const std::exception& exc) {
        std::cerr << "Error: " << exc.what() << "\n";
        return 1;
    }
}
