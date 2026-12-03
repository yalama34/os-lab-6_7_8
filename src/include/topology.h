#ifndef TOPOLOGY_H
#define TOPOLOGY_H

#include <stddef.h>
#include <stdint.h>

typedef struct node_info{
    int id;
    int parent_id;
    int branch_id;
    uint64_t pid;
} node_info;

typedef struct topology topology;

int topology_create(topology **t);

int topology_add(topology *t, node_info info);
int topology_remove(topology *t, int id);

int topology_set_parent(topology *t, int id, int parent_id);

node_info *topology_find(topology *t, int id);
node_info *topology_find_child(topology *t, int id);

size_t topology_count(const topology *t);
size_t topology_branch_count(const topology *t, int branch_id);

void topology_destroy(topology *t);

#endif