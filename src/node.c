#include "node.h"

void node_init(node *n, int id) {
    n->id = id;

    n->upstream = NULL;
    n->downstream = NULL;
}

msg_status node_send_upstream(node *n, const message *msg) {
    if (n == NULL || msg == NULL || n->upstream == NULL) {
        return MSG_ERROR;
    }

    uint8_t buffer[MESSAGE_SIZE];
    if (message_serialize(msg, buffer, MESSAGE_SIZE) != 0) {
        return MSG_ERROR;
    }

    msg_status result = msg_send(n->upstream, buffer, sizeof(buffer));
    return result;
}

msg_status node_send_downstream(node *n, const message *msg) {
    if (n == NULL || msg == NULL || n->upstream == NULL) {
        return MSG_ERROR;
    }

    uint8_t buffer[MESSAGE_SIZE];
    if (message_serialize(msg, buffer, MESSAGE_SIZE) != 0) {
        return MSG_ERROR;
    }

    msg_status result = msg_send(n->downstream, buffer, sizeof(buffer));
    return result;
}

msg_status node_receive_upstream(node *n, message *msg) {
    if (n == NULL || msg == NULL || n->upstream == NULL) {
        return MSG_ERROR;
    }

    uint8_t buffer[MESSAGE_SIZE];
    size_t received = 0;

    msg_status result = msg_receive(
        n->upstream,
        buffer,
        sizeof(buffer),
        &received
    );

    if (result != MSG_SUCCESS) {
        return result;
    }

    if (received != MESSAGE_SIZE) {
        return MSG_ERROR;
    }

    if (message_deserialize(msg, buffer, received) != 0) {
        return MSG_ERROR;
    }

    return MSG_SUCCESS;
}

msg_status node_receive_downstream(node *n, message *msg) {
    if (n == NULL || msg == NULL || n->downstream == NULL) {
        return MSG_ERROR;
    }

    uint8_t buffer[MESSAGE_SIZE];
    size_t received = 0;

    msg_status result = msg_receive(
        n->downstream,
        buffer,
        sizeof(buffer),
        &received
    );

    if (result != MSG_SUCCESS) {
        return result;
    }

    if (received != MESSAGE_SIZE) {
        return MSG_ERROR;
    }

    if (message_deserialize(msg, buffer, received) != 0) {
        return MSG_ERROR;
    }

    return MSG_SUCCESS;
}

void node_destroy(node *n) {
    if (n == NULL) {
        return;
    }
    msg_channel_destroy(n->upstream);
    msg_channel_destroy(n->downstream);
    n->upstream = NULL;
    n->downstream = NULL;
    return;
}