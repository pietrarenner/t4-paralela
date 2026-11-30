CC     ?= gcc
MPICC  ?= mpicc
# sem -march=native: compila no no de login e roda nos nos de calculo
CFLAGS ?= -O3 -Wall -Wextra

all: pagerank_seq pagerank_mpi gen_graph

pagerank_seq: src/pagerank_seq.c src/graph.h src/soma_fixa.h
	$(MPICC) $(CFLAGS) -o $@ $< -lm

pagerank_mpi: src/pagerank_mpi.c src/graph.h src/soma_fixa.h src/troca.h
	$(MPICC) $(CFLAGS) -o $@ $< -lm

gen_graph: src/gen_graph.c
	$(CC) $(CFLAGS) -o $@ $< -lm

clean:
	rm -f pagerank_seq pagerank_mpi gen_graph

.PHONY: all clean
