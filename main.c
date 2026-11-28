#include "socket_server.h"

#include <stdio.h>
#include <stdlib.h>

int main(int argc, char *argv[])
{
    if (argc > 2 || (argc == 2 && !argv[1][0])) {
        fprintf(stderr, "Usage: %s [network-interface]\n", argv[0]);
        return EXIT_FAILURE;
    }

    if (server_run(argc == 2 ? argv[1] : "eth0") == -1) {
        perror("Hardware monitor");
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
