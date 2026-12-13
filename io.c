#include "io.h"

#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <signal.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/ioctl.h>
#include <unistd.h>
#endif

// gros buffer pour envoyer toute l image d un coup (moins de clignotement)
static char out_buffer[1 << 16];

// coin haut gauche de la vue. -1 = pas encore placee
static int view_x = -1;
static int view_y = -1;

#ifdef _WIN32
static DWORD old_in_mode = 0;
#endif

// taille visible du terminal, -1 si inconnue
static void terminal_size(int *rows, int *cols)
{
    *rows = -1;
    *cols = -1;
#ifdef _WIN32
    CONSOLE_SCREEN_BUFFER_INFO info;
    if (GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE), &info)) {
        *rows = info.srWindow.Bottom - info.srWindow.Top + 1;
        *cols = info.srWindow.Right - info.srWindow.Left + 1;
    }
#else
    struct winsize ws;
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0) {
        *rows = ws.ws_row;
        *cols = ws.ws_col;
    }
#endif
}

static void terminal_restore(void)
{
    printf("\033[?1000l\033[?1006l\033[?25h");   // souris off, curseur visible
    fflush(stdout);
#ifdef _WIN32
    SetConsoleMode(GetStdHandle(STD_INPUT_HANDLE), old_in_mode);
#endif
}

// exit() lance terminal_restore via atexit
static void on_ctrl_c(int sig)
{
    (void)sig;
    exit(130);
}

void terminal_init(void)
{
#ifdef _WIN32
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    HANDLE in = GetStdHandle(STD_INPUT_HANDLE);
    DWORD mode = 0;
    GetConsoleMode(out, &mode);
    SetConsoleMode(out, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
    GetConsoleMode(in, &old_in_mode);
    SetConsoleMode(in, ENABLE_PROCESSED_INPUT | ENABLE_VIRTUAL_TERMINAL_INPUT | ENABLE_MOUSE_INPUT | ENABLE_EXTENDED_FLAGS);
#endif
    setvbuf(stdout, out_buffer, _IOFBF, sizeof(out_buffer));
    printf("\033[2J\033[?25l\033[?1000h\033[?1006h");   // efface, cache curseur, active la molette
    atexit(terminal_restore);
    signal(SIGINT, on_ctrl_c);
}

// la molette arrive sous forme de texte : ESC [<64;x;yM (haut) ou ESC [<65;x;yM (bas)
static char seq[32];
static int seq_len = -1;   // -1 = pas dans une sequence

static void handle_char(char c)
{
    if (c == 27) {
        seq_len = 0;
        return;
    }
    if (seq_len >= 0) {
        if (seq_len < 31) seq[seq_len++] = c;
        if (isalpha((unsigned char)c)) {
            seq[seq_len] = '\0';
            int b = 0;
            if (sscanf(seq, "[<%d", &b) == 1 && b == 64) view_y -= 3;
            if (sscanf(seq, "[<%d", &b) == 1 && b == 65) view_y += 3;
            seq_len = -1;
        }
        return;
    }
    if (c == 'z' || c == 'Z') view_y -= 5;
    if (c == 's' || c == 'S') view_y += 5;
    if (c == 'q' || c == 'Q') view_x -= 10;
    if (c == 'd' || c == 'D') view_x += 10;
}

void terminal_read_input(void)
{
#ifdef _WIN32
    HANDLE in = GetStdHandle(STD_INPUT_HANDLE);
    DWORD n = 0;
    while (GetNumberOfConsoleInputEvents(in, &n) && n > 0) {
        INPUT_RECORD rec;
        DWORD got = 0;
        ReadConsoleInputA(in, &rec, 1, &got);
        if (rec.EventType == KEY_EVENT && rec.Event.KeyEvent.bKeyDown)
            handle_char(rec.Event.KeyEvent.uChar.AsciiChar);
        if (rec.EventType == MOUSE_EVENT && (rec.Event.MouseEvent.dwEventFlags & MOUSE_WHEELED)) {
            short delta = (short)HIWORD(rec.Event.MouseEvent.dwButtonState);   // ancienne console windows
            view_y += (delta > 0) ? -3 : 3;
        }
    }
#endif
}

// 1er passage : taille du motif. 2e passage : on le pose au centre
int load_world(World *w, const char *filename)
{
    FILE *f = fopen(filename, "r");
    if (f == NULL) {
        fprintf(stderr, "Erreur : impossible d ouvrir %s\n", filename);
        return -1;
    }

    int rows = 0, cols = 0, cur = 0, c;
    while ((c = fgetc(f)) != EOF) {
        if (c == '\r') continue;
        if (c == '\n') {
            rows++;
            cur = 0;
        } else {
            cur++;
            if (cur > cols) cols = cur;
        }
    }
    if (cur > 0) rows++;   // derniere ligne sans \n

    if (rows > w->height || cols > w->width) {
        fprintf(stderr, "Erreur : motif %dx%d trop grand pour monde %dx%d\n", cols, rows, w->width, w->height);
        fclose(f);
        return -1;
    }

    int off_x = (w->width - cols) / 2;
    int off_y = (w->height - rows) / 2;
    int x = 0, y = 0;
    rewind(f);
    while ((c = fgetc(f)) != EOF) {
        if (c == '\r') continue;
        if (c == '\n') {
            y++;
            x = 0;
            continue;
        }
        if (c == '*') set_cell_state(w, off_x + x, off_y + y, 1);
        x++;
    }
    fclose(f);
    return 0;
}

void random_world(World *w, int percent, unsigned int seed)
{
    srand(seed);
    for (int y = 0; y < w->height; y++)
        for (int x = 0; x < w->width; x++)
            set_cell_state(w, x, y, (rand() % 100) < percent);
}

// meme format que l entree, pour pouvoir le relire avec --in
int save_world(const World *w, const char *filename)
{
    FILE *f = fopen(filename, "w");
    if (f == NULL) {
        fprintf(stderr, "Erreur : impossible d ecrire %s\n", filename);
        return -1;
    }
    for (int y = 0; y < w->height; y++) {
        for (int x = 0; x < w->width; x++)
            fputc(get_cell_state(w, x, y) ? '*' : '.', f);
        fputc('\n', f);
    }
    fclose(f);
    return 0;
}

static int clamp(int v, int min, int max)
{
    if (v > max) return max;
    if (v < min) return min;
    return v;
}

// grille + cadre = image de (width+2) x (height+2). on n affiche que le morceau
// qui rentre dans la fenetre, donc un bord hors champ n est pas dessine
void print_world(const World *w, int generation)
{
    int rows, cols;
    terminal_size(&rows, &cols);
    if (rows <= 0) {   // taille inconnue : on affiche tout
        rows = w->height + 4;
        cols = w->width + 100;
    }

    int img_w = w->width + 2;
    int img_h = w->height + 2;
    int show_w = clamp(img_w, 1, cols - 1);   // -1 pour eviter le retour a la ligne auto
    int show_h = clamp(img_h, 1, rows - 2);   // place pour la ligne d info

    if (view_x < 0 && view_y < 0) {   // au debut on centre
        view_x = (img_w - show_w) / 2;
        view_y = (img_h - show_h) / 2;
    }
    view_x = clamp(view_x, 0, img_w - show_w);
    view_y = clamp(view_y, 0, img_h - show_h);

    printf("\033[H");   // retour en haut a gauche
    for (int sy = 0; sy < show_h; sy++) {
        int vy = view_y + sy;
        int border_y = (vy == 0 || vy == img_h - 1);
        for (int sx = 0; sx < show_w; sx++) {
            int vx = view_x + sx;
            int border_x = (vx == 0 || vx == img_w - 1);
            if (border_x && border_y) putchar('+');
            else if (border_y) putchar('-');
            else if (border_x) putchar('|');
            else putchar(get_cell_state(w, vx - 1, vy - 1) ? '*' : ' ');
        }
        printf("\033[K\n");   // efface la fin de ligne
    }

    char info[128];
    int len = snprintf(info, sizeof(info), "Gen %d | vivantes %d | bord %s | zqsd / molette pour bouger", generation, world_count_alive(w), boundary_name(w->boundary));
    len = clamp(len, 0, cols - 1);
    fwrite(info, 1, (size_t)len, stdout);
    printf("\033[K\n\033[J");   // efface le reste en dessous
    fflush(stdout);
}
