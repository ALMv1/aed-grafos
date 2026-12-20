#include <algorithm>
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
        } else if (arg == "--help" || arg == "-h") {
            std::cout << "Uso: " << argv[0]
                      << " [--graph <ruta>] [--edges <tsv>] [--nodes <tsv>]\n";
            std::exit(0);
        } else {
            throw std::invalid_argument("Argumento desconocido o incompleto: " + arg);
        }
    }
    return opts;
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

        // TODO (Fase 4): ejecutar benchmarks con std::chrono y exportar CSVs a results/.
        return 0;
    } catch (const std::exception& exc) {
        std::cerr << "Error: " << exc.what() << "\n";
        return 1;
    }
}
