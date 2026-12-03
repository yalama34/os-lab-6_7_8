#include "address.h"

#include <stdio.h>

int get_tcp_address(int id, char *address, size_t capacity) {
    if (address == NULL || capacity == 0 ||
        id < 0 || id > MAX_NODE_ID) {
        return -1;
    }

    int result = snprintf(
        address,
        capacity,
        "tcp://127.0.0.1:%d",
        BASE_PORT + id
    );

    if (result < 0 || (size_t)result >= capacity) {
        return -1;
    }

    return 0;
}

int get_inproc_address(int id, char *address, size_t capacity) {
    if (address == NULL || capacity == 0 ||
        id < 0 || id > MAX_NODE_ID) {
        return -1;
    }

    int result = snprintf(
        address,
        capacity,
        "inproc://branch_%d",
        id
    );

    if (result < 0 || (size_t)result >= capacity) {
        return -1;
    }

    return 0;
}