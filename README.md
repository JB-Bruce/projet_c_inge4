# Game of Life embarqué

Jeu de la vie de Conway en C, fait par Emma, Matteo et Bruce.

## Utilisation

```
make          # compile (mingw32-make sous Windows)
make run      
make bench    # mesure du temps sur 320x240
make clean
```

```
./lifegame --width 320 --height 240 --gens 500 --boundary torus --in patterns/glider.txt --out result.txt --target-hz 60
./lifegame --width 40 --height 40 --gens 500 --boundary torus --in patterns/glider_gun.txt --out result.txt --target-hz 60
```

Autres options : `--threads N`, `--no-display`, `--random P`, `--seed N`.
Pendant l'affichage, ZQSD et la molette déplacent la vue.

## Fichiers

- `main.c` : options, boucle principale, détection de cycle, résultats
- `world.c/h` : grille, bords, règles, génération suivante, threads
- `io.c/h` : fichiers, affichage, clavier et molette
- `timer.c/h` : mesure du temps
- `patterns/` : motifs de départ

## Choix techniques

- **1 cellule = 1 bit** : 64 cellules par `uint64_t`. Une grille 320x240 prend 9,6 Ko.
- **Budget de 64 KiB** : vérifié avant de créer le monde. Si la grille est trop grande, le programme s'arrête avec un message.
- **Deux buffers** : on lit l'ancienne grille, on écrit la nouvelle dans un second buffer, puis on échange les pointeurs. Il n'y a aucune copie.
- **Bords** : une fonction par type de bord, rangées dans un tableau de pointeurs de fonction.
- **Temps** : `clock_gettime` mesure uniquement le calcul. On obtient environ 0,75 ms par génération sur 320x240, loin des 16,7 ms permises pour 60 Hz.
- **Cycles** : un hash de la grille à chaque génération, comparé aux 64 précédents. On détecte ainsi les motifs stables et les oscillateurs.
- **Threads** : la grille est coupée en tranches horizontales. Chaque thread lit l'ancienne grille et écrit seulement ses lignes, donc il n'y a pas de conflit.
- **Affichage** : les codes ANSI (`\033[H`) redessinent l'image sur place. Seule la partie qui rentre dans la fenêtre est affichée.
- **Windows / Linux** : `#ifdef _WIN32` sépare le code propre à chaque système. Le clavier et la molette ne marchent que sous Windows.
