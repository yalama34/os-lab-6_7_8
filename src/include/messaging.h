#ifndef MESSAGING_H
#define MESSAGING_H

#include <stddef.h>
#include <stdbool.h>

typedef struct msg_context msg_context;
typedef struct msg_channel msg_channel;

typedef enum msg_channel_type{
    CHANNEL_LOCAL,
    CHANNEL_SERVER,
    CHANNEL_CLIENT
} msg_channel_type;

typedef enum msg_status{
    MSG_SUCCESS,
    MSG_WOULD_BLOCK,
    MSG_ERROR
} msg_status;

typedef struct msg_event{
    msg_channel *channel;
    bool readable;
    bool writable;
} msg_event;

int msg_context_create(msg_context **ctx);

int msg_channel_create(msg_context *ctx, msg_channel_type type, msg_channel **channel);

int msg_bind(msg_channel *channel, const char *address);
int msg_connect(msg_channel *channel, const char *address);

msg_status msg_send(msg_channel *channel, const void *data, size_t size);

msg_status msg_receive(msg_channel *channel, void *data, size_t capacity, size_t *received);

int msg_poll(msg_event *events, size_t count, int timeout_ms);

void msg_channel_destroy(msg_channel *channel);
void msg_context_destroy(msg_context *ctx);

#endif