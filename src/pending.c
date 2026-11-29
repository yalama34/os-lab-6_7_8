#include "pending.h"

#include <stdlib.h>

#define INITIAL_CAPACITY 8

struct pending_requests {
    pending_request *requests;
    size_t size;
    size_t capacity;
};

int pending_create(pending_requests **p) {
    if (p == NULL) {
        return -1;
    }

    *p = NULL;

    pending_requests *new_p = malloc(sizeof(*new_p));

    if (new_p == NULL) {
        return -1;
    }

    new_p->requests = malloc(
        INITIAL_CAPACITY * sizeof(pending_request)
    );

    if (new_p->requests == NULL) {
        free(new_p);
        return -1;
    }

    new_p->size = 0;
    new_p->capacity = INITIAL_CAPACITY;

    *p = new_p;

    return 0;
}

int pending_add(pending_requests *p, pending_request request) {
    if (p == NULL) {
        return -1;
    }

    if (pending_find(p, request.request_id) != NULL) {
        return -1;
    }

    if (p->size == p->capacity) {
        if (p->capacity > SIZE_MAX / sizeof(pending_request) / 2) {
            return -1;
        }

        size_t new_capacity = p->capacity * 2;

        pending_request *new_requests = realloc(
            p->requests,
            new_capacity * sizeof(pending_request)
        );

        if (new_requests == NULL) {
            return -1;
        }

        p->requests = new_requests;
        p->capacity = new_capacity;
    }

    p->requests[p->size++] = request;

    return 0;
}

pending_request *pending_find(pending_requests *p, uint64_t request_id) {
    if (p == NULL) {
        return NULL;
    }

    for (size_t i = 0; i < p->size; i++) {
        if (p->requests[i].request_id == request_id) {
            return &p->requests[i];
        }
    }

    return NULL;
}

int pending_remove(pending_requests *p, uint64_t request_id) {
    if (p == NULL) {
        return -1;
    }

    for (size_t i = 0; i < p->size; i++) {
        if (p->requests[i].request_id == request_id) {
            p->requests[i] = p->requests[p->size - 1];
            p->size--;

            return 0;
        }
    }

    return -1;
}

size_t pending_count(const pending_requests *p) {
    if (p == NULL) {
        return 0;
    }

    return p->size;
}

pending_request *pending_find_expired(
    pending_requests *p,
    uint64_t current_time
) {
    if (p == NULL) {
        return NULL;
    }

    for (size_t i = 0; i < p->size; i++) {
        if (current_time >= p->requests[i].deadline) {
            return &p->requests[i];
        }
    }

    return NULL;
}

void pending_destroy(pending_requests *p) {
    if (p == NULL) {
        return;
    }

    free(p->requests);
    free(p);
}