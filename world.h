#ifndef WORLD_H
#define WORLD_H

#include <stdint.h>
#include <stddef.h>

#define MEMORY_BUDGET (64u * 1024u)   // 64 KiB pour tout le monde
#define MAX_THREADS 64

typedef enum {
    BOUND_EDGE = 0,   // dehors = mort
    BOUND_TORUS,      // on revient de l autre cote
    BOUND_MIRROR,     // reflet dans la grille
    BOUND_RIM         // dehors = vivant
} Boundary;

typedef struct World World;

// lit une case, meme hors de la grille (depend du bord)
typedef int (*OutsideFunc)(const World *w, int x, int y);

// 1 cellule = 1 bit, 64 cellules par uint64_t
struct World {
    int width;
    int height;
    int words_per_row;
    uint64_t *cells;      // generation actuelle
    uint64_t *next;       // generation suivante (monde ombre)
    Boundary boundary;
    OutsideFunc read_any;
};

size_t world_memory_needed(int width, int height);
World *world_create(int width, int height, Boundary b);
void world_destroy(World *w);

int get_cell_state(const World *w, int x, int y);
void set_cell_state(World *w, int x, int y, int alive);
int num_neighbors(const World *w, int x, int y);
int get_next_state(const World *w, int x, int y);
void next_generation(World *w);
void next_generation_threads(World *w, int nb_threads);

int world_count_alive(const World *w);
uint64_t world_hash(const World *w);
int parse_boundary(const char *s, Boundary *out);
const char *boundary_name(Boundary b);

#endif
