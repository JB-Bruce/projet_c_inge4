#ifndef IO_H
#define IO_H

#include "world.h"

void terminal_init(void);
void terminal_read_input(void);   // zqsd et molette, ne bloque pas

int load_world(World *w, const char *filename);   // 0 si ok, -1 sinon
void random_world(World *w, int percent, unsigned int seed);
int save_world(const World *w, const char *filename);   // 0 si ok, -1 sinon
void print_world(const World *w, int generation);

#endif
