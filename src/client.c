#include "launch.h"
#include "game_types.h"
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv) {
    if (argc == 1)
        return run_window(false, NULL, 1, DEFAULT_PORT, false);
    if (argc == 3 && strcmp(argv[1], "--local") == 0) {
        int players = number(argv[2], 1, MAX_PLAYERS);
        if (players >= 1)
            return run_window(false, NULL, players, DEFAULT_PORT, true);
        fprintf(stderr, "Player count must be 1..4.\n");
        return 1;
    }
    const char *address = argv[1];
    int port = argc == 3 ? number(argv[2], 1, 65535) : DEFAULT_PORT;
    if (argc > 3 || !*address || address[0] == '-' || port < 1) {
        fprintf(stderr, "Usage: %s [server address [port] | --local 1..4]\n", argv[0]);
        return 1;
    }
    return run_window(true, address, 1, port, false);
}
