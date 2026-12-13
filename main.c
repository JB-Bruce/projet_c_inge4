#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "world.h"
#include "io.h"
#include "timer.h"

// nombre de generations gardees pour chercher un cycle
#define HISTORY_SIZE 64

typedef struct {
    int width;
    int height;
    int gens;
    Boundary boundary;
    const char *in_file;    // NULL = monde au hasard
    const char *out_file;
    double target_hz;
    int threads;
    int display;            // 1 = afficher, 0 = non
    int random_percent;
    unsigned int seed;
} Options;

static void usage(const char *prog)
{
    printf("Usage : %s [options]\n", prog);
    printf("  --width N        largeur (defaut 80)\n");
    printf("  --height N       hauteur (defaut 40)\n");
    printf("  --gens N         nombre de generations (defaut 100)\n");
    printf("  --boundary B     edge | torus | mirror | rim (defaut torus)\n");
    printf("  --in FICHIER     motif de depart (* vivant, . mort)\n");
    printf("  --out FICHIER    fichier final (defaut result.txt)\n");
    printf("  --target-hz F    frequence visee (defaut 60)\n");
    printf("  --threads N      nombre de threads (bonus, defaut 1)\n");
    printf("  --random P       sans --in : P%% de cellules vivantes (defaut 30)\n");
    printf("  --seed N         graine du hasard\n");
    printf("  --no-display     pas d affichage (pour mesurer le temps)\n");
}

// retourne 0 si ok, -1 si erreur
static int parse_args(int argc, char *argv[], Options *opt)
{
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        const char *val = (i + 1 < argc) ? argv[i + 1] : NULL;

        if (strcmp(a, "--no-display") == 0) {
            opt->display = 0;
            continue;
        }
        if (strcmp(a, "--help") == 0) {
            usage(argv[0]);
            exit(0);
        }
        if (val == NULL) {
            fprintf(stderr, "Option inconnue ou valeur manquante : %s\n", a);
            return -1;
        }
        i++;

        if (strcmp(a, "--width") == 0) opt->width = atoi(val);
        else if (strcmp(a, "--height") == 0) opt->height = atoi(val);
        else if (strcmp(a, "--gens") == 0) opt->gens = atoi(val);
        else if (strcmp(a, "--in") == 0) opt->in_file = val;
        else if (strcmp(a, "--out") == 0) opt->out_file = val;
        else if (strcmp(a, "--target-hz") == 0) opt->target_hz = atof(val);
        else if (strcmp(a, "--threads") == 0) opt->threads = atoi(val);
        else if (strcmp(a, "--random") == 0) opt->random_percent = atoi(val);
        else if (strcmp(a, "--seed") == 0) opt->seed = (unsigned int)atoi(val);
        else if (strcmp(a, "--boundary") == 0) {
            if (parse_boundary(val, &opt->boundary) != 0) {
                fprintf(stderr, "Bord inconnu : %s\n", val);
                return -1;
            }
        } else {
            fprintf(stderr, "Option inconnue : %s\n", a);
            return -1;
        }
    }

    if (opt->width <= 0 || opt->height <= 0 || opt->gens < 0 || opt->target_hz <= 0 || opt->threads < 1) {
        fprintf(stderr, "Valeurs invalides (taille, gens, hz ou threads)\n");
        return -1;
    }
    return 0;
}

int main(int argc, char *argv[])
{
    Options opt = { .width = 80, .height = 40, .gens = 100, .boundary = BOUND_TORUS, .in_file = NULL, .out_file = "result.txt", .target_hz = 60.0, .threads = 1, .display = 1, .random_percent = 30, .seed = (unsigned int)time(NULL) };

    if (parse_args(argc, argv, &opt) != 0) {
        usage(argv[0]);
        return 1;
    }

    // on verifie le budget avant d allouer
    size_t needed = world_memory_needed(opt.width, opt.height);
    if (needed > MEMORY_BUDGET) {
        fprintf(stderr, "Erreur : monde %dx%d demande %zu octets (2 buffers), budget = %u octets.\n", opt.width, opt.height, needed, MEMORY_BUDGET);
        return 1;
    }

    World *w = world_create(opt.width, opt.height, opt.boundary);
    if (w == NULL) {
        fprintf(stderr, "Erreur : creation du monde impossible\n");
        return 1;
    }

    if (opt.in_file == NULL) random_world(w, opt.random_percent, opt.seed);
    else if (load_world(w, opt.in_file) != 0) {
        world_destroy(w);
        return 1;
    }

    double frame_ms = 1000.0 / opt.target_hz;
    Stats stats;
    stats_init(&stats, frame_ms);

    // hist[g % 64] = hash de la generation g
    uint64_t hist[HISTORY_SIZE];
    int cycle_gen = 0, cycle_period = 0;
    hist[0] = world_hash(w);

    if (opt.display) {
        terminal_init();
        print_world(w, 0);
    }

    for (int g = 1; g <= opt.gens; g++) {
        double t0 = time_now_ms();
        next_generation_threads(w, opt.threads);   // seul le calcul est chronometre
        stats_add(&stats, time_now_ms() - t0);

        // meme hash qu il y a p generations -> sans doute un cycle de periode p
        uint64_t h = world_hash(w);
        for (int p = 1; p <= HISTORY_SIZE && p <= g && cycle_period == 0; p++) {
            if (hist[(g - p) % HISTORY_SIZE] == h) {
                cycle_period = p;
                cycle_gen = g;
            }
        }
        hist[g % HISTORY_SIZE] = h;

        if (opt.display) {
            print_world(w, g);
            while (time_now_ms() - t0 < frame_ms) {   // on attend la fin de la frame
                terminal_read_input();
                sleep_ms(5);
            }
        }
    }

    if (save_world(w, opt.out_file) == 0) printf("\nMonde final ecrit dans %s\n", opt.out_file);
    printf("Taille %dx%d, bord %s, threads %d, memoire %zu octets\n", opt.width, opt.height, boundary_name(opt.boundary), opt.threads, needed);
    printf("Cellules vivantes a la fin : %d\n", world_count_alive(w));
    if (cycle_period == 1) printf("Monde stable (probable) depuis la generation %d\n", cycle_gen - 1);
    if (cycle_period > 1) printf("Cycle probable de periode %d (vu a la generation %d)\n", cycle_period, cycle_gen);
    stats_print(&stats, stdout);
    fflush(stdout);

    world_destroy(w);
    return 0;
}
