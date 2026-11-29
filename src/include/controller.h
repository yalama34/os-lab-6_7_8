#ifndef CONTROLLER_H
#define CONTROLLER_H

typedef struct controller controller;

int controller_create(controller **ctrl);

int controller_run(controller *ctrl);

void controller_destroy(controller *ctrl);

#endif