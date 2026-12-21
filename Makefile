CXX      := g++
CXXFLAGS := -std=c++17 -O3 -Wall -Wextra -Isrc
PYTHON   := python3
REPS     ?= 10

TARGET   := bin/submarine_analyzer
SRCS     := src/main.cpp src/algoritmos.cpp

.PHONY: all data experiments summary figures results pipeline clean

all: $(TARGET)

$(TARGET): $(SRCS) src/grafo.hpp
	@mkdir -p bin
	$(CXX) $(CXXFLAGS) $(SRCS) -o $(TARGET)

data:
	$(PYTHON) src/procesar_datos.py \
		--out-dir data/processed/active
	$(PYTHON) src/procesar_datos.py \
		--no-download --include-planned \
		--out-dir data/processed/with_planned

experiments: $(TARGET)
	@mkdir -p results results/with_planned
	./$(TARGET) \
		--graph data/processed/active/submarine_graph.txt \
		--edges data/processed/active/submarine_edges.tsv \
		--nodes data/processed/active/submarine_nodes.tsv \
		--dataset active --results-dir results --reps $(REPS)
	./$(TARGET) \
		--graph data/processed/with_planned/submarine_graph.txt \
		--edges data/processed/with_planned/submarine_edges.tsv \
		--nodes data/processed/with_planned/submarine_nodes.tsv \
		--dataset with_planned --results-dir results/with_planned --reps $(REPS)
	./$(TARGET) \
		--graph data/processed/with_planned/submarine_graph.txt \
		--edges data/processed/with_planned/submarine_edges.tsv \
		--nodes data/processed/with_planned/submarine_nodes.tsv \
		--dataset with_planned --results-dir results --reps $(REPS) --append

summary:
	$(PYTHON) src/resultados.py --mode summary

figures:
	$(PYTHON) src/resultados.py --mode figures --regions world europe

results:
	$(PYTHON) src/resultados.py --mode all --regions world europe

pipeline: all data experiments results

clean:
	rm -rf bin results
