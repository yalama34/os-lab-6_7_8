#ifndef NODE_H
#define NODE_H

#include "messaging.h"
#include "protocol.h"

typedef struct node {
    int id;

    msg_channel *upstream;
    msg_channel *downstream;
} node;

void node_init(node *n, int id);

msg_status node_send_upstream(node *n, const message *msg);
msg_status node_send_downstream(node *n, const message *msg);
msg_status node_receive_upstream(node *n, message *msg);
msg_status node_receive_downstream(node *n, message *msg);

void node_destroy(node *n);

#endif