#ifndef BRANCH_H
#define BRANCH_H

#include "messaging.h"

#define REQUEST_TIMEOUT_MS 5000
#define POLL_TIMEOUT_MS 100

typedef struct branch branch;

int branch_create(branch **b, msg_context *context, int id, int root_id);

int branch_start(branch *b);
int branch_stop(branch *b);
msg_channel *branch_get_controller_channel(branch *b);

void branch_destroy(branch *b);

#endif