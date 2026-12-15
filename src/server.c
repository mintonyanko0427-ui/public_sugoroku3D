#define _POSIX_C_SOURCE 200809L
#include "network.h"
#include "game.h"
#include "launch.h"
#include <stdio.h>
#include <time.h>
#ifdef _WIN32
#include <windows.h>
#endif

int main(int argc, char **argv) {
    int players = argc >= 2 ? number(argv[1], 2, MAX_PLAYERS) : 2;
    int port = argc == 3 ? number(argv[2], 1, 65535) : DEFAULT_PORT;
    if (argc > 3 || players < 2 || port < 1) {
        fprintf(stderr, "Usage: %s [players 2..4] [port]\n", argv[0]);
        return 1;
    }

    for(;;){
    Network server;
    if (!network_server(&server, players, port)) {
        fprintf(stderr, "Cannot listen on TCP port %d.\n", port);
        return 1;
    }
    server.fill_npcs=true;
    srand((unsigned)time(NULL));
    GameState game;
    game_reset(&game);
    fprintf(stderr, "Waiting for %d clients on TCP port %d.\n", players, port);
    int ready = 0;
    while (network_tick(&server, &game, false, (uint32_t)net_now())) {
        if (ready != server.ready) {
            ready = server.ready;
            fprintf(stderr, "Connected: %d/%d%s\n", ready, players,
                    ready == players ? " - game started" : "");
        }
#ifdef _WIN32
        Sleep(10);
#else
        const struct timespec interval = {0, 10000000};
        nanosleep(&interval, NULL);
#endif
    }
    fprintf(stderr, "Session closed (client disconnected or communication error).\n");
    network_close(&server);
    fprintf(stderr,"Waiting for a new session.\n");
    }
}
