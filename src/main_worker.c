#include "worker.h"
#include "address.h"

#include <stdlib.h>
#include <errno.h>

static int parse_id(const char *str, int *id) {
    char *end;

    errno = 0;

    long value = strtol(str, &end, 10);

    if (errno != 0 || end == str || *end != '\0' ||
        value < -1 || value > MAX_NODE_ID) {
        return -1;
    }

    *id = (int)value;

    return 0;
}

int main(int argc, char *argv[]) {
    if (argc != 3) {
        return EXIT_FAILURE;
    }

    int id;
    int parent_id;

    if (parse_id(argv[1], &id) != 0 ||
        parse_id(argv[2], &parent_id) != 0) {
        return EXIT_FAILURE;
    }

    if (id < 0 || id == parent_id) {
        return EXIT_FAILURE;
    }

    worker *w = NULL;

    if (worker_create(&w, id, parent_id) != 0) {
        return EXIT_FAILURE;
    }

    int result = worker_run(w);

    worker_destroy(w);

    return result == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}