#ifndef PENDING_H
#define PENDING_H

#include <stdint.h>
#include <stddef.h>
#include "protocol.h"

typedef struct pending_request{
    uint64_t request_id;
    int target_id;
    message_type type;
    uint64_t deadline;
} pending_request;

typedef struct pending_requests pending_requests;

int pending_create(pending_requests **p);
int pending_add(pending_requests *p, pending_request request);
pending_request *pending_find(pending_requests *p, uint64_t request_id);
int pending_remove(pending_requests *p, uint64_t request_id);
size_t pending_count(const pending_requests *p);
pending_request *pending_find_expired(pending_requests *p, uint64_t current_time);
void pending_destroy(pending_requests *p);

#endif