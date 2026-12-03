#include "topology.h"

#include <stdlib.h>

#define INITIAL_CAPACITY 8

struct topology {
    node_info *nodes;
    size_t size;
    size_t capacity;
};

int topology_create(topology **t) {
    if (t == NULL) {
        return -1;
    }

    *t = NULL;

    topology *new_t = malloc(sizeof(*new_t));

    if (new_t == NULL) {
        return -1;
    }

    new_t->nodes = malloc(INITIAL_CAPACITY * sizeof(node_info));

    if (new_t->nodes == NULL) {
        free(new_t);
        return -1;
    }

    new_t->size = 0;
    new_t->capacity = INITIAL_CAPACITY;

    *t = new_t;

    return 0;
}

int topology_add(topology *t, node_info info) {
    if (t == NULL || info.id < 0) {
        return -1;
    }

    if (topology_find(t, info.id) != NULL) {
        return -1;
    }

    if (t->size == t->capacity) {
        if (t->capacity > SIZE_MAX / sizeof(node_info) / 2) {
            return -1;
        }

        size_t new_capacity = t->capacity * 2;

        node_info *new_nodes = realloc(
            t->nodes,
            new_capacity * sizeof(node_info)
        );

        if (new_nodes == NULL) {
            return -1;
        }

        t->nodes = new_nodes;
        t->capacity = new_capacity;
    }

    t->nodes[t->size++] = info;

    return 0;
}

int topology_remove(topology *t, int id) {
    if (t == NULL) {
        return -1;
    }

    for (size_t i = 0; i < t->size; i++) {
        if (t->nodes[i].id == id) {
            t->nodes[i] = t->nodes[t->size - 1];
            t->size--;

            return 0;
        }
    }

    return -1;
}

int topology_set_parent(topology *t, int id, int parent_id) {
    if (t == NULL) {
        return -1;
    }

    node_info *info = topology_find(t, id);

    if (info == NULL) {
        return -1;
    }

    info->parent_id = parent_id;

    return 0;
}

node_info *topology_find(topology *t, int id) {
    if (t == NULL) {
        return NULL;
    }

    for (size_t i = 0; i < t->size; i++) {
        if (t->nodes[i].id == id) {
            return &t->nodes[i];
        }
    }

    return NULL;
}

node_info *topology_find_child(topology *t, int id) {
    if (t == NULL) {
        return NULL;
    }

    for (size_t i = 0; i < t->size; i++) {
        if (t->nodes[i].parent_id == id) {
            return &t->nodes[i];
        }
    }

    return NULL;
}

size_t topology_count(const topology *t) {
    if (t == NULL) {
        return 0;
    }
    return t->size; 
}

size_t topology_branch_count(const topology *t, int branch_id) {
    if (t == NULL) {
        return 0;
    }
    size_t result = 0;

    for (size_t i = 0; i < t->size; i++) {
        if (t->nodes[i].branch_id == branch_id) {
            result++;
        }
    }

    return result;
}

void topology_destroy(topology *t) {
    if (t == NULL) {
        return;
    }
    free(t->nodes);
    free(t);
}