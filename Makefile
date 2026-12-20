CXX      := g++
CXXFLAGS := -std=c++17 -O3 -Wall -Wextra -Wpedantic
TARGET   := bin/submarine_analyzer

SRCS     := src/main.cpp src/network_graph.cpp src/algorithms_paths.cpp src/algorithms_mst_vuln.cpp
OBJS     := $(patsubst src/%.cpp,build/%.o,$(SRCS))
HEADERS  := src/network_graph.hpp src/algorithms.hpp

GRAPH_DEFAULT := data/processed/submarine_graph.txt
EDGES_DEFAULT := data/processed/submarine_edges.tsv
NODES_DEFAULT := data/processed/submarine_nodes.tsv

.PHONY: all run data experiments verify clean dirs

all: $(TARGET)

$(TARGET): $(OBJS) | dirs
	$(CXX) $(CXXFLAGS) -o $@ $(OBJS)

build/%.o: src/%.cpp $(HEADERS) | dirs
	$(CXX) $(CXXFLAGS) -c $< -o $@

dirs:
	mkdir -p build bin results results/with_planned

run: $(TARGET)
	./$(TARGET) --graph $(GRAPH_DEFAULT) --edges $(EDGES_DEFAULT) --nodes $(NODES_DEFAULT)

data:
	python3 scripts/build_submarine_graph.py --no-download --out-dir data/processed/active
	python3 scripts/build_submarine_graph.py --no-download --include-planned --out-dir data/processed/with_planned

experiments: $(TARGET) data
	./$(TARGET) --dataset active --reps 50 \
		--graph data/processed/active/submarine_graph.txt \
		--edges data/processed/active/submarine_edges.tsv \
		--nodes data/processed/active/submarine_nodes.tsv \
		--results-dir results
	./$(TARGET) --dataset with_planned --reps 50 --append \
		--graph data/processed/with_planned/submarine_graph.txt \
		--edges data/processed/with_planned/submarine_edges.tsv \
		--nodes data/processed/with_planned/submarine_nodes.tsv \
		--results-dir results
	./$(TARGET) --dataset with_planned --reps 50 \
		--graph data/processed/with_planned/submarine_graph.txt \
		--edges data/processed/with_planned/submarine_edges.tsv \
		--nodes data/processed/with_planned/submarine_nodes.tsv \
		--results-dir results/with_planned

verify: experiments
	python3 scripts/summarize_results.py

clean:
	rm -rf build bin
