#include "messaging.h"

#include <zmq.h>
#include <stdlib.h>
#include <stdio.h>
#include <errno.h>
#include <limits.h>

struct msg_context{
    void *context;
};

struct msg_channel{
    void *socket;
};

int msg_context_create(msg_context **ctx) {
    if (ctx == NULL) {
        return -1;
    }
    *ctx = NULL;
    msg_context *new_ctx = malloc(sizeof(msg_context));
    if (new_ctx == NULL) {
        return -1;
    }
    
    new_ctx->context = zmq_ctx_new();
    if (new_ctx->context == NULL) {
        free(new_ctx);
        return -1;
    } 

    *ctx = new_ctx;

    return 0;
}

int msg_channel_create(msg_context *ctx, msg_channel_type type, msg_channel **channel) {
    if (ctx == NULL || channel == NULL) {
        return -1;
    }

    *channel = NULL;
    msg_channel *new_channel = malloc(sizeof(msg_channel));

    if (new_channel == NULL) {
        return -1;
    } 
    int zmq_type;

    switch (type){
        case CHANNEL_LOCAL:
            zmq_type = ZMQ_PAIR;
            break;

        case CHANNEL_SERVER:
        case CHANNEL_CLIENT:
            zmq_type = ZMQ_DEALER;
            break;

        default:
            free(new_channel);
            return -1;
    }

    new_channel->socket = zmq_socket(ctx->context, zmq_type);
    if (new_channel->socket == NULL) {
        free(new_channel);
        return -1;
    }
    int linger = 0;
    int err;

    err = zmq_setsockopt(
        new_channel->socket,
        ZMQ_LINGER,
        &linger,
        sizeof(linger)
    );
    if (err != 0) {
        zmq_close(new_channel->socket);
        free(new_channel);
        return -1;
    }
    if (type == CHANNEL_CLIENT || type == CHANNEL_SERVER) {
        int immediate = 1;

        err = zmq_setsockopt(
            new_channel->socket,
            ZMQ_IMMEDIATE,
            &immediate,
            sizeof(immediate)
        );

        if (err != 0) {
            zmq_close(new_channel->socket);
            free(new_channel);
            return -1;
        }
    }
    *channel = new_channel;
    
    return 0;
} 

int msg_bind(msg_channel *channel, const char *address) {
    if (channel == NULL || address == NULL) {
        return -1;
    }
    return zmq_bind(channel->socket, address);
}

int msg_connect(msg_channel *channel, const char *address) {
    if (channel == NULL || address == NULL) {
        return -1;
    } 
    return zmq_connect(channel->socket, address);
}

msg_status msg_send(msg_channel *channel, const void *data, size_t size) {
    if (channel == NULL || data == NULL || size > INT_MAX) {
        return MSG_ERROR;
    }

    int result = zmq_send(
        channel->socket,
        data,
        size,
        ZMQ_DONTWAIT
    );
    if (result == -1) {
        int err = zmq_errno();
        if (err == EAGAIN){
            return MSG_WOULD_BLOCK;
        }
        return MSG_ERROR;
    }
    
    return MSG_SUCCESS;
}

msg_status msg_receive(msg_channel *channel, void *data, size_t capacity, size_t *received) {
    if (channel == NULL || data == NULL || capacity > INT_MAX || received == NULL) {
        return MSG_ERROR;
    }

    *received = 0;

    int result = zmq_recv(
        channel->socket,
        data,
        capacity,
        ZMQ_DONTWAIT
    );

    if (result == -1) {
        int err = zmq_errno();

        if (err == EAGAIN) {
            return MSG_WOULD_BLOCK;
        }

        return MSG_ERROR;
    }

    if ((size_t)result > capacity) {
        return MSG_ERROR;
    }

    *received = (size_t)result;

    return MSG_SUCCESS;
}

int msg_poll(msg_event *events, size_t count, int timeout_ms) {
    if (events == NULL || count == 0 || count > INT_MAX || timeout_ms < -1) {
        return -1;
    }

    zmq_pollitem_t *items = calloc(count, sizeof(*items));
    if (items == NULL) {
        return -1;
    }

    for (size_t i = 0; i < count; i++) {
        if (events[i].channel == NULL) {
            free(items);
            return -1;
        }

        items[i].socket = events[i].channel->socket;
        items[i].fd = 0;
        items[i].events = 0;
        items[i].revents = 0;

        if (events[i].readable) {
            items[i].events |= ZMQ_POLLIN;
        }

        if (events[i].writable) {
            items[i].events |= ZMQ_POLLOUT;
        }
    }

    int result = zmq_poll(items, (int)count, timeout_ms);

    if (result == -1) {
        free(items);
        return -1;
    }

    for (size_t i = 0; i < count; i++) {
        events[i].readable = (items[i].revents & ZMQ_POLLIN) != 0;
        events[i].writable = (items[i].revents & ZMQ_POLLOUT) != 0;
    }

    free(items);

    return result;
}

void msg_channel_destroy(msg_channel *channel) {
    if (channel == NULL) {
        return;
    } 

    int result = zmq_close(channel->socket);
    if (result != 0) {
        return;
    }
    free(channel);
    return;
}

void msg_context_destroy(msg_context *ctx) {
    if (ctx == NULL) {
        return;
    }

    int result;

    do {
        result = zmq_ctx_term(ctx->context);
    } while (result == -1 && zmq_errno() == EINTR);

    if (result != 0) {
        return;
    }

    free(ctx);
}