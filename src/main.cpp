#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "algorithms.hpp"
#include "network_graph.hpp"

namespace {

struct CliOptions {
    std::string graph_path = "data/processed/submarine_graph.txt";
    std::string edges_path;
    std::string nodes_path;
    std::string dataset = "submarine";
    std::string results_dir = "results";
    int reps = 10;
    int src = -1;
    int dst = -1;
    bool export_csv = true;
    bool append = false;
};

struct RouteSpec {
    std::string label;
    std::vector<std::string> src_candidates;
    std::vector<std::string> dst_candidates;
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
        } else if (arg == "--dataset" && i + 1 < argc) {
            opts.dataset = argv[++i];
        } else if (arg == "--results-dir" && i + 1 < argc) {
            opts.results_dir = argv[++i];
        } else if (arg == "--reps" && i + 1 < argc) {
            opts.reps = std::stoi(argv[++i]);
            if (opts.reps < 1) {
                throw std::invalid_argument("--reps debe ser >= 1");
            }
        } else if (arg == "--src" && i + 1 < argc) {
            opts.src = std::stoi(argv[++i]);
        } else if (arg == "--dst" && i + 1 < argc) {
            opts.dst = std::stoi(argv[++i]);
        } else if (arg == "--no-export") {
            opts.export_csv = false;
        } else if (arg == "--append") {
            opts.append = true;
        } else if (arg == "--help" || arg == "-h") {
            std::cout << "Uso: " << argv[0]
                      << " [--graph <ruta>] [--edges <tsv>] [--nodes <tsv>]"
                      << " [--dataset <nombre>] [--results-dir <dir>]"
                      << " [--reps <N>] [--src <id>] [--dst <id>]"
                      << " [--append] [--no-export]\n";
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

int find_first_matching_slug(const NetworkGraph& graph,
                             const std::vector<std::string>& candidates) {
    for (const auto& slug : candidates) {
        const int id = find_node_by_slug(graph, slug);
        if (id != -1) {
            return id;
        }
    }
    return -1;
}

std::string csv_escape(const std::string& s) {
    if (s.find_first_of(",\"\n\r") == std::string::npos) {
        return s;
    }
    std::string out = "\"";
    for (char c : s) {
        if (c == '"') {
            out += "\"\"";
        } else {
            out += c;
        }
    }
    out += '"';
    return out;
}

std::ofstream open_csv(const std::string& path,
                       const std::string& header,
                       bool append) {
    namespace fs = std::filesystem;
    const fs::path p(path);
    if (p.has_parent_path()) {
        fs::create_directories(p.parent_path());
    }

    const bool write_header = !append || !fs::exists(p) || fs::file_size(p) == 0;
    std::ofstream out(path, append ? std::ios::app : std::ios::trunc);
    if (!out.is_open()) {
        throw std::runtime_error("No se pudo abrir CSV de salida: " + path);
    }
    if (write_header) {
        out << header << "\n";
    }
    out << std::fixed;
    return out;
}

template <typename Fn>
auto measure_avg_ms(int reps, Fn&& fn) -> std::pair<decltype(fn()), double> {
    using ResultT = decltype(fn());
    ResultT last{};
    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < reps; ++i) {
        last = fn();
    }
    const auto t1 = std::chrono::steady_clock::now();
    const double total_ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
    return {std::move(last), total_ms / static_cast<double>(reps)};
}

std::vector<std::tuple<std::string, int, int>> select_route_pairs(
    const NetworkGraph& graph,
    const CliOptions& opts) {
    std::vector<std::tuple<std::string, int, int>> pairs;

    if (opts.src != -1 && opts.dst != -1) {
        if (opts.src >= 0 && opts.src < graph.num_nodes() &&
            opts.dst >= 0 && opts.dst < graph.num_nodes()) {
            pairs.emplace_back("Custom_" + std::to_string(opts.src) + "_" + std::to_string(opts.dst),
                               opts.src,
                               opts.dst);
        }
        return pairs;
    }

    const std::vector<RouteSpec> presets = {
        {
            "Bilbao-Singapur",
            {"bilbao-spain", "sopelana-spain"},
            {"tuas-singapore", "singapore-singapore", "changi-singapore"},
        },
        {
            "Espana-EEUU",
            {"bilbao-spain", "sopelana-spain", "conil-spain"},
            {"virginia-beach-va-united-states", "shirley-ny-united-states",
             "tuckerton-nj-united-states", "new-york-ny-united-states",
             "miami-fl-united-states"},
        },
        {
            "Europa-Brasil",
            {"sines-portugal", "carcavelos-portugal", "bilbao-spain"},
            {"fortaleza-brazil", "praia-grande-brazil", "rio-de-janeiro-brazil"},
        },
        {
            "Japon-EEUU",
            {"chikura-japan", "maruyama-japan", "shima-japan", "tokyo-japan"},
            {"hermosa-beach-ca-united-states", "los-angeles-ca-united-states",
             "hillsboro-or-united-states", "manchester-ca-united-states"},
        },
        {
            "Marsella-Sydney",
            {"marseille-france", "genoa-italy", "bilbao-spain"},
            {"sydney-nsw-australia", "tamarama-nsw-australia"},
        },
    };

    for (const auto& spec : presets) {
        const int s = find_first_matching_slug(graph, spec.src_candidates);
        const int d = find_first_matching_slug(graph, spec.dst_candidates);
        if (s != -1 && d != -1 && s != d) {
            pairs.emplace_back(spec.label, s, d);
        }
    }

    if (pairs.empty() && graph.num_nodes() >= 2) {
        pairs.emplace_back("Nodo_0_a_N-1", 0, graph.num_nodes() - 1);
    }
    return pairs;
}

void write_route_edges(std::ofstream& out,
                       const NetworkGraph& graph,
                       const std::string& label,
                       const std::string& role,
                       const PathResult& path) {
    if (!path.reachable) {
        return;
    }
    for (int eid : path.edges) {
        const Edge& e = graph.edge(eid);
        out << csv_escape(label) << "," << role << "," << e.u << "," << e.v << "\n";
    }
}

void write_vuln_row(std::ofstream& out,
                    const std::string& dataset,
                    const std::string& scenario,
                    int removed_edges,
                    int total_nodes,
                    const ComponentsResult& cc) {
    const double pct =
        (total_nodes > 0) ? (100.0 * static_cast<double>(cc.largest_size) / total_nodes) : 0.0;
    out << csv_escape(dataset) << "," << csv_escape(scenario) << ","
        << removed_edges << "," << cc.count << "," << cc.largest_size << ","
        << std::setprecision(2) << pct << "\n";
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

        const auto [comps, comps_ms] =
            measure_avg_ms(opts.reps, [&]() { return connected_components(graph); });

        std::cout << "=== Verificación de carga (Fase 2) ===\n";
        std::cout << "Dataset:             " << opts.dataset << " (" << opts.graph_path << ")\n";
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

        // --- Bloque 1: Caminos mínimos (Persona A) ---
        const auto route_pairs = select_route_pairs(graph, opts);
        double avg_bfs_bench_ms = 0.0;
        double avg_dlin_bench_ms = 0.0;
        double avg_dpq_bench_ms = 0.0;
        int reachable_pairs = 0;

        const bool export_single_dataset = opts.export_csv && !opts.append;
        std::ofstream routes_csv;
        std::ofstream route_edges_csv;
        if (export_single_dataset) {
            routes_csv = open_csv(
                opts.results_dir + "/routes.csv",
                "pair_label,scenario,algorithm,hops,total_km,total_ms,reachable,time_ms",
                false);
            route_edges_csv = open_csv(
                opts.results_dir + "/route_edges.csv",
                "pair_label,role,u,v",
                false);
        }

        std::cout << "\n=== Bloque 1: Caminos mínimos (reps=" << opts.reps << ") ===\n";
        for (const auto& [label, src, dst] : route_pairs) {
            const auto [bfs, bfs_ms] =
                measure_avg_ms(opts.reps, [&]() { return bfs_shortest_path(graph, src, dst); });
            const auto [d_lin, d_lin_ms] = measure_avg_ms(opts.reps, [&]() {
                return dijkstra_linear_shortest_path(graph, src, dst, WeightMetric::LatencyMs);
            });
            const auto [d_pq, d_pq_ms] = measure_avg_ms(opts.reps, [&]() {
                return dijkstra_shortest_path(graph, src, dst, WeightMetric::LatencyMs);
            });

            std::cout << "\nRuta [" << label << "]: " << graph.node_label(src) << " -> "
                      << graph.node_label(dst) << "\n";

            PathResult backup;
            double backup_ms = 0.0;
            if (d_pq.reachable) {
                for (int eid : d_pq.edges) {
                    graph.set_edge_active(eid, false);
                }
                const auto b_res = measure_avg_ms(opts.reps, [&]() {
                    return dijkstra_shortest_path(graph, src, dst, WeightMetric::LatencyMs);
                });
                backup = b_res.first;
                backup_ms = b_res.second;
                graph.reset_active();

                avg_bfs_bench_ms += bfs_ms;
                avg_dlin_bench_ms += d_lin_ms;
                avg_dpq_bench_ms += d_pq_ms;
                ++reachable_pairs;

                const bool same_cost = std::fabs(d_lin.total_ms - d_pq.total_ms) < 1e-6;
                std::cout << std::setprecision(2);
                std::cout << "  BFS (menos saltos):      " << bfs.hops << " saltos, "
                          << bfs.total_km << " km, " << std::setprecision(3) << bfs.total_ms
                          << " ms (t=" << bfs_ms << " ms)\n";
                std::cout << std::setprecision(2);
                std::cout << "  Dijkstra O(V^2):         " << d_lin.hops << " saltos, "
                          << d_lin.total_km << " km, " << std::setprecision(3) << d_lin.total_ms
                          << " ms (t=" << d_lin_ms << " ms)\n";
                std::cout << std::setprecision(2);
                std::cout << "  Dijkstra heap:           " << d_pq.hops << " saltos, "
                          << d_pq.total_km << " km, " << std::setprecision(3) << d_pq.total_ms
                          << " ms (t=" << d_pq_ms << " ms) | coincide="
                          << (same_cost ? "SI" : "NO") << "\n";
                if (backup.reachable) {
                    std::cout << std::setprecision(2);
                    std::cout << "  Respaldo (ruta cortada): " << backup.hops << " saltos, "
                              << backup.total_km << " km, " << std::setprecision(3)
                              << backup.total_ms << " ms (delta +"
                              << (backup.total_ms - d_pq.total_ms) << " ms)\n";
                } else {
                    std::cout << "  Respaldo (ruta cortada): DESCONECTADO\n";
                }
            } else {
                std::cout << "  Destino inalcanzable.\n";
            }

            if (export_single_dataset) {
                auto emit_route = [&](const std::string& scenario,
                                      const std::string& algo,
                                      const PathResult& r,
                                      double t_ms) {
                    routes_csv << csv_escape(label) << "," << scenario << "," << algo << ","
                               << r.hops << "," << std::setprecision(2) << r.total_km << ","
                               << std::setprecision(3) << r.total_ms << ","
                               << (r.reachable ? "true" : "false") << ","
                               << std::setprecision(4) << t_ms << "\n";
                };
                emit_route("bfs", "BFS", bfs, bfs_ms);
                emit_route("dijkstra_linear", "Dijkstra_O(V2)", d_lin, d_lin_ms);
                emit_route("primary", "Dijkstra_heap", d_pq, d_pq_ms);
                emit_route("backup", "Dijkstra_heap", backup, backup_ms);

                write_route_edges(route_edges_csv, graph, label, "bfs", bfs);
                write_route_edges(route_edges_csv, graph, label, "primary", d_pq);
                write_route_edges(route_edges_csv, graph, label, "backup", backup);
            }
        }

        if (reachable_pairs > 0) {
            avg_bfs_bench_ms /= reachable_pairs;
            avg_dlin_bench_ms /= reachable_pairs;
            avg_dpq_bench_ms /= reachable_pairs;
        }

        // --- Bloque 2: MST / Infraestructura mínima (Persona B) ---
        const auto [k_km, k_km_ms] = measure_avg_ms(
            opts.reps, [&]() { return kruskal_mst(graph, WeightMetric::DistanceKm); });
        const auto [pl_km, pl_km_ms] = measure_avg_ms(
            opts.reps, [&]() { return prim_linear_mst(graph, WeightMetric::DistanceKm); });
        const auto [ph_km, ph_km_ms] = measure_avg_ms(
            opts.reps, [&]() { return prim_mst(graph, WeightMetric::DistanceKm); });

        const auto [k_ms_res, k_ms_t] = measure_avg_ms(
            opts.reps, [&]() { return kruskal_mst(graph, WeightMetric::LatencyMs); });
        const auto [pl_ms_res, pl_ms_t] = measure_avg_ms(
            opts.reps, [&]() { return prim_linear_mst(graph, WeightMetric::LatencyMs); });
        const auto [ph_ms_res, ph_ms_t] = measure_avg_ms(
            opts.reps, [&]() { return prim_mst(graph, WeightMetric::LatencyMs); });

        const bool mst_match =
            std::fabs(k_km.total_cost - pl_km.total_cost) < 1e-4 &&
            std::fabs(k_km.total_cost - ph_km.total_cost) < 1e-4;

        std::cout << "\n=== Bloque 2: MST / MSF (Persona B, reps=" << opts.reps << ") ===\n";
        std::cout << std::setprecision(2);
        std::cout << "Kruskal (km):      coste=" << k_km.total_cost
                  << " km, aristas=" << k_km.edges_used
                  << ", conexo=" << (k_km.is_spanning ? "SI" : "NO")
                  << " (" << std::setprecision(4) << k_km_ms << " ms)\n";
        std::cout << std::setprecision(2);
        std::cout << "Prim O(V^2) (km):  coste=" << pl_km.total_cost
                  << " km, aristas=" << pl_km.edges_used
                  << " (" << std::setprecision(4) << pl_km_ms << " ms)\n";
        std::cout << std::setprecision(2);
        std::cout << "Prim heap (km):    coste=" << ph_km.total_cost
                  << " km, aristas=" << ph_km.edges_used
                  << " (" << std::setprecision(4) << ph_km_ms << " ms)\n";
        std::cout << "Coinciden los 3:   " << (mst_match ? "SI" : "NO") << "\n";

        // --- Bloque 3: Vulnerabilidad (Persona B) ---
        const auto [ap_res, ap_ms] =
            measure_avg_ms(opts.reps, [&]() { return tarjan_articulation_points(graph); });
        const auto [br_res, br_ms] =
            measure_avg_ms(opts.reps, [&]() { return tarjan_bridges(graph); });

        std::cout << "\n=== Bloque 3: Vulnerabilidad (Persona B, reps=" << opts.reps << ") ===\n";
        std::cout << "Puntos de articulación (Tarjan): " << ap_res.node_ids.size()
                  << " (" << std::setprecision(4) << ap_ms << " ms)\n";
        std::cout << "Puentes totales (grafo simple):  " << br_res.all_bridge_edge_ids.size()
                  << " | únicos (cable_count==1): " << br_res.single_cable_bridge_edge_ids.size()
                  << " (" << std::setprecision(4) << br_ms << " ms)\n";

        // Simulaciones de fragmentación
        for (int eid : br_res.single_cable_bridge_edge_ids) {
            graph.set_edge_active(eid, false);
        }
        const ComponentsResult cc_no_single_br = connected_components(graph);
        graph.reset_active();

        for (int eid : br_res.all_bridge_edge_ids) {
            graph.set_edge_active(eid, false);
        }
        const ComponentsResult cc_no_all_br = connected_components(graph);
        graph.reset_active();

        // Ordenar puntos de articulación por grado descendente (para top-10 y top-20)
        std::vector<int> ap_by_deg = ap_res.node_ids;
        std::sort(ap_by_deg.begin(), ap_by_deg.end(), [&](int a, int b) {
            const int da = graph.degree(a, false);
            const int db = graph.degree(b, false);
            return (da != db) ? (da > db) : (a < b);
        });

        const int top10 = std::min(10, static_cast<int>(ap_by_deg.size()));
        int removed_edges_ap10 = 0;
        for (int i = 0; i < top10; ++i) {
            removed_edges_ap10 += graph.degree(ap_by_deg[i], true);
            graph.set_node_active(ap_by_deg[i], false);
        }
        const ComponentsResult cc_no_ap10 = connected_components(graph);
        graph.reset_active();

        const int top20 = std::min(20, static_cast<int>(ap_by_deg.size()));
        int removed_edges_ap20 = 0;
        ComponentsResult cc_no_ap20;
        if (top20 > top10) {
            for (int i = 0; i < top20; ++i) {
                removed_edges_ap20 += graph.degree(ap_by_deg[i], true);
                graph.set_node_active(ap_by_deg[i], false);
            }
            cc_no_ap20 = connected_components(graph);
            graph.reset_active();
        }

        std::cout << "Fragmentación sin puentes únicos: " << cc_no_single_br.count
                  << " comp. (gigante=" << cc_no_single_br.largest_size << ")\n";
        std::cout << "Fragmentación sin todos puentes:  " << cc_no_all_br.count
                  << " comp. (gigante=" << cc_no_all_br.largest_size << ")\n";
        if (top10 > 0) {
            std::cout << "Fragmentación sin top-" << top10 << " AP:      " << cc_no_ap10.count
                      << " comp. (gigante=" << cc_no_ap10.largest_size << ")\n";
        }
        if (top20 > top10) {
            std::cout << "Fragmentación sin top-" << top20 << " AP:      " << cc_no_ap20.count
                      << " comp. (gigante=" << cc_no_ap20.largest_size << ")\n";
        }

        if (opts.export_csv) {
            // 1. mst_results.csv
            auto mst_csv = open_csv(
                opts.results_dir + "/mst_results.csv",
                "dataset,algorithm,metric,total_cost,edges_used,is_spanning,time_ms",
                opts.append);
            auto emit_mst = [&](const std::string& algo,
                                const std::string& metric,
                                const MSTResult& r,
                                double t_ms) {
                mst_csv << csv_escape(opts.dataset) << "," << algo << "," << metric << ","
                        << std::setprecision(3) << r.total_cost << "," << r.edges_used << ","
                        << (r.is_spanning ? "true" : "false") << ","
                        << std::setprecision(4) << t_ms << "\n";
            };
            emit_mst("Kruskal", "km", k_km, k_km_ms);
            emit_mst("Prim_O(V2)", "km", pl_km, pl_km_ms);
            emit_mst("Prim_heap", "km", ph_km, ph_km_ms);
            emit_mst("Kruskal", "ms", k_ms_res, k_ms_t);
            emit_mst("Prim_O(V2)", "ms", pl_ms_res, pl_ms_t);
            emit_mst("Prim_heap", "ms", ph_ms_res, ph_ms_t);

            if (export_single_dataset) {
                // 2. mst_edges.csv (esqueleto MST del dataset actual para el mapa)
                auto mst_edges_csv = open_csv(opts.results_dir + "/mst_edges.csv", "u,v", false);
                for (int eid : k_km.edge_ids) {
                    const Edge& e = graph.edge(eid);
                    mst_edges_csv << e.u << "," << e.v << "\n";
                }

                // 3. bridges.csv
                auto br_csv = open_csv(
                    opts.results_dir + "/bridges.csv",
                    "edge_id,u,v,km,ms,cable_count,is_single_cable",
                    false);
                for (int eid : br_res.all_bridge_edge_ids) {
                    const Edge& e = graph.edge(eid);
                    br_csv << e.id << "," << e.u << "," << e.v << ","
                           << std::setprecision(2) << e.km << ","
                           << std::setprecision(3) << e.ms << ","
                           << e.cable_count << ","
                           << (e.cable_count == 1 ? 1 : 0) << "\n";
                }

                // 4. articulation_points.csv (ordenados por grado descendente)
                auto ap_csv = open_csv(
                    opts.results_dir + "/articulation_points.csv",
                    "node_id,slug,name,country,degree",
                    false);
                for (int nid : ap_by_deg) {
                    const NodeInfo& info = graph.node(nid);
                    ap_csv << nid << "," << csv_escape(info.slug) << ","
                           << csv_escape(graph.node_label(nid)) << ","
                           << csv_escape(info.country) << ","
                           << graph.degree(nid, false) << "\n";
                }
            }

            // 5. vulnerability.csv
            auto vuln_csv = open_csv(
                opts.results_dir + "/vulnerability.csv",
                "dataset,scenario,removed_edges,components,largest_component,largest_pct",
                opts.append);
            write_vuln_row(vuln_csv, opts.dataset, "Baseline", 0, graph.num_nodes(), comps);
            write_vuln_row(vuln_csv,
                           opts.dataset,
                           "Sin puentes unicos",
                           static_cast<int>(br_res.single_cable_bridge_edge_ids.size()),
                           graph.num_nodes(),
                           cc_no_single_br);
            write_vuln_row(vuln_csv,
                           opts.dataset,
                           "Sin todos puentes",
                           static_cast<int>(br_res.all_bridge_edge_ids.size()),
                           graph.num_nodes(),
                           cc_no_all_br);
            if (top10 > 0) {
                write_vuln_row(vuln_csv,
                               opts.dataset,
                               "Sin top-" + std::to_string(top10) + " AP",
                               removed_edges_ap10,
                               graph.num_nodes(),
                               cc_no_ap10);
            }
            if (top20 > top10) {
                write_vuln_row(vuln_csv,
                               opts.dataset,
                               "Sin top-" + std::to_string(top20) + " AP",
                               removed_edges_ap20,
                               graph.num_nodes(),
                               cc_no_ap20);
            }

            // 6. benchmarks.csv
            auto bench_csv = open_csv(
                opts.results_dir + "/benchmarks.csv",
                "dataset,algorithm,num_nodes,num_edges,reps,avg_time_ms",
                opts.append);
            auto emit_bench = [&](const std::string& algo, double avg_ms) {
                bench_csv << csv_escape(opts.dataset) << "," << algo << ","
                          << graph.num_nodes() << "," << graph.num_edges() << ","
                          << opts.reps << "," << std::setprecision(4) << avg_ms << "\n";
            };
            if (reachable_pairs > 0) {
                emit_bench("BFS", avg_bfs_bench_ms);
                emit_bench("Dijkstra_O(V2)", avg_dlin_bench_ms);
                emit_bench("Dijkstra_heap", avg_dpq_bench_ms);
            }
            emit_bench("Kruskal", k_km_ms);
            emit_bench("Prim_O(V2)", pl_km_ms);
            emit_bench("Prim_heap", ph_km_ms);
            emit_bench("Componentes", comps_ms);
            emit_bench("Tarjan_AP", ap_ms);
            emit_bench("Tarjan_Puentes", br_ms);

            if (opts.append) {
                std::cout << "\nCSVs multi-dataset actualizados (--append) en '" << opts.results_dir
                          << "/' (mst_results, vulnerability, benchmarks).\n";
            } else {
                std::cout << "\nCSVs exportados en '" << opts.results_dir << "/'.\n";
            }
        }

        return 0;
    } catch (const std::exception& exc) {
        std::cerr << "Error: " << exc.what() << "\n";
        return 1;
    }
}
