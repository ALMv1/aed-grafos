CXX      := g++
CXXFLAGS := -std=c++17 -O3 -Wall -Wextra -Wpedantic
TARGET   := bin/submarine_analyzer

SRCS     := src/main.cpp src/network_graph.cpp src/algorithms_paths.cpp src/algorithms_mst_vuln.cpp
OBJS     := $(patsubst src/%.cpp,build/%.o,$(SRCS))
HEADERS  := src/network_graph.hpp src/algorithms.hpp

GRAPH_DEFAULT := data/processed/submarine_graph.txt
EDGES_DEFAULT := data/processed/submarine_edges.tsv
NODES_DEFAULT := data/processed/submarine_nodes.tsv

.PHONY: all run clean dirs

all: $(TARGET)

$(TARGET): $(OBJS) | dirs
	$(CXX) $(CXXFLAGS) -o $@ $(OBJS)

build/%.o: src/%.cpp $(HEADERS) | dirs
	$(CXX) $(CXXFLAGS) -c $< -o $@

dirs:
	mkdir -p build bin results

run: $(TARGET)
	./$(TARGET) --graph $(GRAPH_DEFAULT) --edges $(EDGES_DEFAULT) --nodes $(NODES_DEFAULT)

clean:
	rm -rf build bin
