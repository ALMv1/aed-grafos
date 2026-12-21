CXX      := g++
CXXFLAGS := -std=c++17 -O3 -Wall -Wextra -Ialgoritmos
PYTHON   := python3

TARGET   := bin/submarine_analyzer
SRCS     := algoritmos/main.cpp \
            algoritmos/network_graph.cpp \
            algoritmos/algorithms_paths.cpp \
            algoritmos/algorithms_mst_vuln.cpp

.PHONY: all data experiments summary figures pipeline clean

all: $(TARGET)

$(TARGET): $(SRCS) algoritmos/network_graph.hpp algoritmos/algorithms.hpp
	@mkdir -p bin
	$(CXX) $(CXXFLAGS) $(SRCS) -o $(TARGET)

data:
	$(PYTHON) procesamiento/build_submarine_graph.py \
		--out-dir data/processed/active
	$(PYTHON) procesamiento/build_submarine_graph.py \
		--no-download --include-planned \
		--out-dir data/processed/with_planned

experiments: $(TARGET)
	@mkdir -p results results/with_planned
	./$(TARGET) \
		--graph data/processed/active/submarine_graph.txt \
		--edges data/processed/active/submarine_edges.tsv \
		--nodes data/processed/active/submarine_nodes.tsv \
		--dataset active --results-dir results --reps 10
	./$(TARGET) \
		--graph data/processed/with_planned/submarine_graph.txt \
		--edges data/processed/with_planned/submarine_edges.tsv \
		--nodes data/processed/with_planned/submarine_nodes.tsv \
		--dataset with_planned --results-dir results/with_planned --reps 10
	./$(TARGET) \
		--graph data/processed/with_planned/submarine_graph.txt \
		--edges data/processed/with_planned/submarine_edges.tsv \
		--nodes data/processed/with_planned/submarine_nodes.tsv \
		--dataset with_planned --results-dir results --reps 10 --append

summary:
	$(PYTHON) visualizacion/summarize_results.py \
		--results-dir results \
		--planned-dir results/with_planned \
		--out-md results/summary_tables.md

figures:
	$(PYTHON) visualizacion/visualize_results.py \
		--nodes data/processed/active/submarine_nodes.tsv \
		--edges data/processed/active/submarine_edges.tsv \
		--results-dir results \
		--out-dir results/figures \
		--region world
	$(PYTHON) visualizacion/visualize_results.py \
		--nodes data/processed/active/submarine_nodes.tsv \
		--edges data/processed/active/submarine_edges.tsv \
		--results-dir results \
		--out-dir results/figures \
		--region europe --only map

pipeline: all data experiments summary figures

clean:
	rm -rf bin results