#include "launch.h"
#include "game_types.h"
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv) {
    bool online = false;
    int players = 1, port = DEFAULT_PORT;
    const char *address = NULL;
    if (argc >= 3 && strcmp(argv[1], "--join") == 0 && argc <= 4) {
        online = true;
        address = argv[2];
        if (argc == 4)
            port = number(argv[3], 1, 65535);
    } else if (argc >= 3 && argc <= 4 && strcmp(argv[1], "--host") == 0) {
        online = true;
        players = number(argv[2], 2, MAX_PLAYERS);
        if (argc == 4)
            port = number(argv[3], 1, 65535);
    } else if (argc == 3 && strcmp(argv[1], "--local") == 0) {
        players = number(argv[2], 1, MAX_PLAYERS);
    } else if (argc != 1)
        players = -1;
    if (players < 1 || port < 1 || (address && !*address)) {
        fprintf(
            stderr,
            "Usage: sugoroku [--local 1..4 | --host 2..4 [port] | --join HOST [port]]\n");
        return 1;
    }
    return run_window(online, address, players, port, argc == 3 && strcmp(argv[1], "--local") == 0);
}
