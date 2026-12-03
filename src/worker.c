#include "worker.h"
#include "node.h"
#include "timer.h"
#include "os_api.h"
#include "address.h"

#include <stdlib.h>
#include <stdio.h>
#include <stdbool.h>

struct worker {
    node base;

    int parent_id;
    int child_id;

    msg_context *context;
    timer local_timer;

    bool running;
};

static int worker_handle_response(worker *w, message *msg) {
    return node_send_upstream(&w->base, msg) == MSG_SUCCESS
        ? 0 : -1;
}

static int worker_handle_request(worker *w, message *msg) {
    if (msg->target_id != w->base.id) {
        if (w->base.downstream != NULL) {
            if (node_send_downstream(&w->base, msg) == MSG_SUCCESS) {
                return 0;
            } else {
                return -1;
            }
        } else {
            msg->status = STATUS_UNAVAILABLE;

            if (node_send_upstream(&w->base, msg) == MSG_SUCCESS) {
                return 0;
            } else {
                return -1;
            }
        }
    } else {
        switch (msg->type) {
            case MSG_CREATE: {
                int child_id = msg->new_node_id;

                if (child_id == -1) {
                    if (w->base.downstream != NULL) {
                        msg_channel_destroy(w->base.downstream);
                        w->base.downstream = NULL;
                    }

                    w->child_id = -1;
                    msg->status = STATUS_OK;
                    break;
                }

                if (child_id < 0 || child_id > MAX_NODE_ID ||
                    child_id == w->base.id) {
                    msg->status = STATUS_ERROR;
                    break;
                }

                if (child_id == w->child_id && w->base.downstream != NULL) {
                    msg->status = STATUS_OK;
                    break;
                }

                char address[ADDRESS_SIZE];

                if (get_tcp_address(child_id, address, sizeof(address)) != 0) {
                    msg->status = STATUS_ERROR;
                    break;
                }

                msg_channel *channel = NULL;

                if (msg_channel_create(w->context, CHANNEL_CLIENT, &channel) != 0) {
                    msg->status = STATUS_ERROR;
                    break;
                }

                if (msg_connect(channel, address) != 0) {
                    msg_channel_destroy(channel);
                    msg->status = STATUS_ERROR;
                    break;
                }

                if (w->base.downstream != NULL) {
                    msg_channel_destroy(w->base.downstream);
                }

                w->base.downstream = channel;
                w->child_id = child_id;
                msg->status = STATUS_OK;

                break;
            }

            case MSG_REMOVE:
                msg->status = STATUS_OK;
                w->running = false;
                break;
            case MSG_START:
                msg->status = STATUS_OK;
                timer_start(&w->local_timer);
                break;
            case MSG_STOP:
                msg->status = STATUS_OK;
                timer_stop(&w->local_timer);
                break;
            case MSG_TIME: {
                uint64_t result = timer_time(&w->local_timer);
                if (result == UINT64_MAX) {
                    msg->status = STATUS_ERROR;
                    break;
                }
                msg->result = result;
                msg->status = STATUS_OK;
                break;
            }
            case MSG_PING:
                msg->status = STATUS_OK;
                break;
            case MSG_SHUTDOWN:
                msg->status = STATUS_OK;
                w->running = false;
                break;
            default:
                msg->status = STATUS_ERROR;
                break;
                
        }
        return node_send_upstream(&w->base, msg) == MSG_SUCCESS ? 0 : -1;
    }  
} 

int worker_create(worker **w, int id, int parent_id) {
    if (w == NULL) {
        return -1;
    }

    *w = NULL;

    if (id < 0 || id > MAX_NODE_ID ||
        parent_id < -1 || parent_id > MAX_NODE_ID ||
        id == parent_id) {
        return -1;
    }

    worker *new_w = malloc(sizeof(worker));

    if (new_w == NULL) {
        return -1;
    }

    node_init(&new_w->base, id);

    new_w->parent_id = parent_id;
    new_w->child_id = -1;

    timer_init(&new_w->local_timer);

    if (msg_context_create(&new_w->context) != 0) {
        free(new_w);
        return -1;
    }

    if (msg_channel_create(new_w->context, CHANNEL_SERVER, &new_w->base.upstream) != 0) {
        msg_context_destroy(new_w->context);
        free(new_w);
        return -1;
    }

    char address[ADDRESS_SIZE];

    if (get_tcp_address(id, address, sizeof(address)) != 0) {
        node_destroy(&new_w->base);
        msg_context_destroy(new_w->context);
        free(new_w);
        return -1;
    }

    if (msg_bind(new_w->base.upstream, address) != 0) {
        node_destroy(&new_w->base);
        msg_context_destroy(new_w->context);
        free(new_w);
        return -1;
    }

    new_w->running = true;

    *w = new_w;

    return 0;
}

int worker_run(worker *w) {
    msg_event events[2];

    while (w->running) {
        size_t count = 0;
        events[count++] = (msg_event){
            .channel = w->base.upstream,
            .readable = true,
            .writable = false,
        };
        
        if (w->base.downstream != NULL) {
            events[count++] = (msg_event){
                .channel = w->base.downstream,
                .readable = true,
                .writable = false,
            };
        }

        int result = msg_poll(events, count, 100);
        if (result < 0) {
            return -1;
        }

        if (result == 0) {
            continue;
        } 

        if (events[0].readable) {
            message msg;

            if (node_receive_upstream(&w->base, &msg) == MSG_SUCCESS) {
                worker_handle_request(w, &msg);
            } 
        }
        
        if (w->running && count == 2 && events[1].readable &&
            w->base.downstream != NULL) {
            message msg;

            if (node_receive_downstream(&w->base, &msg) == MSG_SUCCESS) {
                worker_handle_response(w, &msg);
            }
        }
    }

    return 0;
    
}

void worker_destroy(worker *w) {
    if (w == NULL) {
        return;
    }

    node_destroy(&w->base);
    msg_context_destroy(w->context);

    free(w);
} 