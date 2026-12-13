# Makefile du jeu de la vie
# commandes : make  |  make run  |  make bench  |  make clean
# (sur windows avec mingw : mingw32-make au lieu de make)

CC      = gcc
# -Wall -Wextra = plein d avertissements, -O2 = optimise, -pthread = threads
CFLAGS  = -Wall -Wextra -std=gnu11 -O2 -pthread
LDFLAGS = -pthread

SRC  = main.c world.c io.c timer.c
OBJ  = $(SRC:.c=.o)

ifeq ($(OS),Windows_NT)
    EXE = lifegame.exe

else
    EXE = lifegame

endif

all: $(EXE)

# edition des liens : tous les .o -> executable
$(EXE): $(OBJ)
	$(CC) $(OBJ) -o $@ $(LDFLAGS)

# compilation : chaque .c -> .o (recompile si .h change)
%.o: %.c world.h io.h timer.h
	$(CC) $(CFLAGS) -c $< -o $@

# planeur sur tore, comme exemple du sujet
run: $(EXE)
	./$(EXE) --width 40 --height 20 --gens 200 --boundary torus --in patterns/glider.txt --out result.txt --target-hz 20

# mesure temps sur 320x240, 1000 generations, sans affichage
bench: $(EXE)
	./$(EXE) --width 320 --height 240 --gens 1000 --boundary torus --random 30 --seed 42 --no-display --out bench.txt

bench-threads: $(EXE)
	./$(EXE) --width 320 --height 240 --gens 1000 --boundary torus --random 30 --seed 42 --no-display --threads 4 --out bench.txt

# rm marche sous bash, sinon del sous cmd windows
clean:
	-rm -f $(OBJ) $(EXE) || del /Q $(OBJ) $(EXE)

.PHONY: all run bench bench-threads clean
