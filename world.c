#include "world.h"

#include <stdlib.h>
#include <string.h>
#include <pthread.h>

// x >> 6 = numero du mot, x & 63 = numero du bit dans le mot
static inline int read_bit(const uint64_t *buf, int wpr, int x, int y)
{
    const uint64_t *word = buf + (size_t)y * wpr + (x >> 6);
    return (int)((*word >> (x & 63)) & 1u);
}

static inline void write_bit(uint64_t *buf, int wpr, int x, int y, int alive)
{
    uint64_t *word = buf + (size_t)y * wpr + (x >> 6);
    uint64_t mask = (uint64_t)1 << (x & 63);
    if (alive)
        *word |= mask;
    else
        *word &= ~mask;
}

// une fonction par bord, pour lire une case meme en dehors de la grille

static int outside_edge(const World *w, int x, int y)
{
    if (x < 0 || x >= w->width || y < 0 || y >= w->height)
        return 0;
    return read_bit(w->cells, w->words_per_row, x, y);
}

// + width pour eviter un modulo negatif quand x = -1
static int outside_torus(const World *w, int x, int y)
{
    x = (x + w->width) % w->width;
    y = (y + w->height) % w->height;
    return read_bit(w->cells, w->words_per_row, x, y);
}

// -1 -> 0 et width -> width-1
static int outside_mirror(const World *w, int x, int y)
{
    if (x < 0)          x = -x - 1;
    if (x >= w->width)  x = 2 * w->width - x - 1;
    if (y < 0)          y = -y - 1;
    if (y >= w->height) y = 2 * w->height - y - 1;
    return read_bit(w->cells, w->words_per_row, x, y);
}

static int outside_rim(const World *w, int x, int y)
{
    if (x < 0 || x >= w->width || y < 0 || y >= w->height)
        return 1;
    return read_bit(w->cells, w->words_per_row, x, y);
}

// meme ordre que l enum Boundary
static const OutsideFunc boundary_table[4] = { outside_edge, outside_torus, outside_mirror, outside_rim };

static const char *boundary_names[4] = { "edge", "torus", "mirror", "rim" };

// 2 buffers : le monde actuel + le monde ombre
size_t world_memory_needed(int width, int height)
{
    size_t wpr = (size_t)(width + 63) / 64;
    return 2u * wpr * (size_t)height * sizeof(uint64_t);
}

World *world_create(int width, int height, Boundary b)
{
    if (width <= 0 || height <= 0)
        return NULL;
    if (world_memory_needed(width, height) > MEMORY_BUDGET)
        return NULL;

    World *w = malloc(sizeof(World));
    if (w == NULL)
        return NULL;

    w->width = width;
    w->height = height;
    w->words_per_row = (width + 63) / 64;
    w->boundary = b;
    w->read_any = boundary_table[b];

    size_t nb_words = (size_t)w->words_per_row * height;
    w->cells = calloc(nb_words, sizeof(uint64_t));   // calloc -> tout mort au depart
    w->next  = calloc(nb_words, sizeof(uint64_t));
    if (w->cells == NULL || w->next == NULL) {
        free(w->cells);
        free(w->next);
        free(w);
        return NULL;
    }
    return w;
}

void world_destroy(World *w)
{
    if (w == NULL)
        return;
    free(w->cells);
    free(w->next);
    free(w);
}

int get_cell_state(const World *w, int x, int y)
{
    if (x < 0 || x >= w->width || y < 0 || y >= w->height)
        return 0;
    return read_bit(w->cells, w->words_per_row, x, y);
}

void set_cell_state(World *w, int x, int y, int alive)
{
    if (x < 0 || x >= w->width || y < 0 || y >= w->height)
        return;
    write_bit(w->cells, w->words_per_row, x, y, alive);
}

// loin du bord on lit direct, sinon on passe par la fonction du bord
int num_neighbors(const World *w, int x, int y)
{
    int count = 0;
    int inside = (x > 0 && x < w->width - 1 && y > 0 && y < w->height - 1);

    for (int dy = -1; dy <= 1; dy++) {
        for (int dx = -1; dx <= 1; dx++) {
            if (dx == 0 && dy == 0)
                continue;
            if (inside)
                count += read_bit(w->cells, w->words_per_row, x + dx, y + dy);
            else
                count += w->read_any(w, x + dx, y + dy);
        }
    }
    return count;
}

// vivante : survit avec 2 ou 3 voisins. morte : nait avec 3
int get_next_state(const World *w, int x, int y)
{
    int n = num_neighbors(w, x, y);
    int alive = get_cell_state(w, x, y);

    if (alive)
        return (n == 2 || n == 3);
    return (n == 3);
}

// calcule les lignes y_start..y_end-1 dans next, un mot de 64 cellules a la fois
static void compute_rows(World *w, int y_start, int y_end)
{
    for (int y = y_start; y < y_end; y++) {
        for (int k = 0; k < w->words_per_row; k++) {
            uint64_t word = 0;
            for (int bit = 0; bit < 64; bit++) {
                int x = k * 64 + bit;
                if (x >= w->width)
                    break;
                if (get_next_state(w, x, y))
                    word |= (uint64_t)1 << bit;
            }
            w->next[(size_t)y * w->words_per_row + k] = word;
        }
    }
}

static void swap_buffers(World *w)
{
    uint64_t *tmp = w->cells;
    w->cells = w->next;
    w->next = tmp;
}

// on lit cells, on ecrit next, puis on echange
void next_generation(World *w)
{
    compute_rows(w, 0, w->height);
    swap_buffers(w);
}

// bonus threads

typedef struct {
    World *w;
    int y_start;
    int y_end;
} Slice;

static void *thread_work(void *arg)
{
    Slice *s = (Slice *)arg;
    compute_rows(s->w, s->y_start, s->y_end);
    return NULL;
}

// chaque thread fait une tranche de lignes. ils lisent tous cells
// mais ecrivent des lignes differentes de next, donc pas de conflit
void next_generation_threads(World *w, int nb_threads)
{
    if (nb_threads <= 1) {
        next_generation(w);
        return;
    }
    if (nb_threads > MAX_THREADS) nb_threads = MAX_THREADS;
    if (nb_threads > w->height)   nb_threads = w->height;

    pthread_t threads[MAX_THREADS];
    Slice slices[MAX_THREADS];

    int rows_per_thread = w->height / nb_threads;
    int extra = w->height % nb_threads;
    int y = 0;

    for (int i = 0; i < nb_threads; i++) {
        int rows = rows_per_thread + (i < extra ? 1 : 0);
        slices[i].w = w;
        slices[i].y_start = y;
        slices[i].y_end = y + rows;
        y += rows;
        pthread_create(&threads[i], NULL, thread_work, &slices[i]);
    }

    // il faut que tout le monde ait fini avant d echanger
    for (int i = 0; i < nb_threads; i++)
        pthread_join(threads[i], NULL);

    swap_buffers(w);
}

// popcount compte les bits a 1 d un mot
int world_count_alive(const World *w)
{
    int total = 0;
    size_t nb_words = (size_t)w->words_per_row * w->height;
    for (size_t i = 0; i < nb_words; i++)
        total += __builtin_popcountll(w->cells[i]);
    return total;
}

// resume toute la grille en un seul nombre, pour comparer des generations
// sans garder de copie. deux grilles differentes peuvent (rarement) donner le meme
uint64_t world_hash(const World *w)
{
    uint64_t h = 1469598103934665603ull;
    size_t nb_words = (size_t)w->words_per_row * w->height;
    for (size_t i = 0; i < nb_words; i++) {
        h ^= w->cells[i];
        h *= 1099511628211ull;
    }
    return h;
}

int parse_boundary(const char *s, Boundary *out)
{
    for (int i = 0; i < 4; i++) {
        if (strcmp(s, boundary_names[i]) == 0) {
            *out = (Boundary)i;
            return 0;
        }
    }
    return -1;
}

const char *boundary_name(Boundary b)
{
    return boundary_names[b];
}
