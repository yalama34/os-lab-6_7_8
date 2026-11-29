#ifndef WORKER_H
#define WORKER_H

typedef struct worker worker;

int worker_create(worker **w, int id, int parent_id);

int worker_run(worker *w);

void worker_destroy(worker *w);

#endif