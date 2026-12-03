#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <stdint.h>
#include <stddef.h>

#define MESSAGE_SIZE 26

typedef enum message_type{
    MSG_CREATE,
    MSG_REMOVE,
    MSG_START,
    MSG_STOP,
    MSG_TIME,
    MSG_PING,
    MSG_SHUTDOWN,
} message_type;

typedef enum response_status{
    STATUS_OK,
    STATUS_NOT_FOUND,
    STATUS_ALREADY_EXISTS,
    STATUS_UNAVAILABLE,
    STATUS_ERROR,
} response_status;

typedef struct message{
    uint64_t request_id;
    message_type type;

    int target_id;
    int new_node_id;

    response_status status;
    uint64_t result;
} message;

int message_serialize(
    const message *msg,
    uint8_t *buffer,
    size_t capacity
);

int message_deserialize(
    message *msg,
    const uint8_t *buffer,
    size_t size
);

#endif