#include "include/os_api.h"
#include "branch.h"
#include "node.h"
#include "pending.h"
#include "address.h"

#include <stdlib.h>
#include <stdbool.h>
#include <stdatomic.h>

#define REQUEST_TIMEOUT_MS 5000
#define POLL_TIMEOUT_MS 100

struct branch {
    node base;

    int root_id;

    msg_context *context;
    msg_channel *controller_channel;

    pending_requests *pending;
    os_thread *thread;

    atomic_bool running;
};

int branch_create(branch **b, msg_context *context, int id, int root_id) {
    if (b == NULL) {
        return -1;
    }

    *b = NULL;

    if (context == NULL || id < 0 ||
        root_id < 0 || root_id > MAX_NODE_ID) {
        return -1;
    }

    branch *new_b = malloc(sizeof(branch));

    if (new_b == NULL) {
        return -1;
    }

    node_init(&new_b->base, id);

    new_b->root_id = root_id;
    new_b->context = context;
    new_b->thread = NULL;

    atomic_init(&new_b->running, false);

    if (msg_channel_create(new_b->context, CHANNEL_LOCAL,
                           &new_b->controller_channel) != 0) {
        free(new_b);
        return -1;
    }

    char address[ADDRESS_SIZE];

    if (get_inproc_address(id, address, sizeof(address)) != 0) {
        msg_channel_destroy(new_b->controller_channel);
        free(new_b);
        return -1;
    }

    if (msg_bind(new_b->controller_channel, address) != 0) {
        msg_channel_destroy(new_b->controller_channel);
        free(new_b);
        return -1;
    }

    if (pending_create(&new_b->pending) != 0) {
        msg_channel_destroy(new_b->controller_channel);
        free(new_b);
        return -1;
    }

    *b = new_b;

    return 0;
}

static int branch_init_channels(branch *b) {
    char address[ADDRESS_SIZE];

    if (get_inproc_address(b->base.id, address, sizeof(address)) != 0) {
        return -1;
    }

    if (msg_channel_create(b->context, CHANNEL_LOCAL,
                           &b->base.upstream) != 0) {
        return -1;
    }

    if (msg_connect(b->base.upstream, address) != 0) {
        return -1;
    }

    if (get_tcp_address(b->root_id, address, sizeof(address)) != 0) {
        return -1;
    }

    if (msg_channel_create(b->context, CHANNEL_CLIENT,
                           &b->base.downstream) != 0) {
        return -1;
    }

    if (msg_connect(b->base.downstream, address) != 0) {
        return -1;
    }

    return 0;
}

static int branch_handle_request(branch *b, message *msg) {
    if (b->base.downstream == NULL) {
        msg->status = STATUS_UNAVAILABLE;

        return node_send_upstream(&b->base, msg) == MSG_SUCCESS
            ? 0 : -1;
    }

    uint64_t now = os_monotonic_ms();

    if (now == UINT64_MAX || now > UINT64_MAX - REQUEST_TIMEOUT_MS) {
        msg->status = STATUS_ERROR;

        return node_send_upstream(&b->base, msg) == MSG_SUCCESS
            ? 0 : -1;
    }

    pending_request request = {
        .request_id = msg->request_id,
        .target_id = msg->target_id,
        .type = msg->type,
        .deadline = now + REQUEST_TIMEOUT_MS
    };

    if (pending_add(b->pending, request) != 0) {
        msg->status = STATUS_ERROR;

        return node_send_upstream(&b->base, msg) == MSG_SUCCESS
            ? 0 : -1;
    }

    msg_status result = node_send_downstream(&b->base, msg);

    if (result != MSG_SUCCESS) {
        pending_remove(b->pending, msg->request_id);

        msg->status = result == MSG_WOULD_BLOCK
            ? STATUS_UNAVAILABLE
            : STATUS_ERROR;

        return node_send_upstream(&b->base, msg) == MSG_SUCCESS
            ? 0 : -1;
    }

    return 0;
}

static int branch_handle_response(branch *b, message *msg) {
    pending_request *request = pending_find(
        b->pending,
        msg->request_id
    );

    if (request == NULL) {
        return 0;
    }

    if (node_send_upstream(&b->base, msg) != MSG_SUCCESS) {
        return -1;
    }

    return pending_remove(b->pending, msg->request_id);
}

static int branch_check_timeouts(branch *b) {
    uint64_t now = os_monotonic_ms();

    if (now == UINT64_MAX) {
        return -1;
    }

    pending_request *expired;

    while ((expired = pending_find_expired(b->pending, now)) != NULL) {
        message msg = {
            .request_id = expired->request_id,
            .type = expired->type,
            .target_id = expired->target_id,
            .status = STATUS_UNAVAILABLE,
            .result = 0
        };

        if (node_send_upstream(&b->base, &msg) != MSG_SUCCESS) {
            return -1;
        }

        if (pending_remove(b->pending, msg.request_id) != 0) {
            return -1;
        }
    }

    return 0;
}

static void *branch_run(void *arg) {
    branch *b = arg;

    if (b == NULL) {
        return NULL;
    }

    if (branch_init_channels(b) != 0) {
        node_destroy(&b->base);
        b->running = false;

        return NULL;
    }

    while (b->running) {
        msg_event events[2] = {
            {b->base.upstream, true, false},
            {b->base.downstream, true, false}
        };

        size_t count = b->base.downstream != NULL ? 2 : 1;

        int result = msg_poll(events, count, POLL_TIMEOUT_MS);

        if (result < 0) {
            break;
        }

        if (count == 2 && events[1].readable) {
            message msg;

            if (node_receive_downstream(&b->base, &msg) == MSG_SUCCESS) {
                branch_handle_response(b, &msg);
            }
        }

        if (events[0].readable) {
            message msg;

            if (node_receive_upstream(&b->base, &msg) == MSG_SUCCESS) {
                branch_handle_request(b, &msg);
            }
        }

        branch_check_timeouts(b);
    }

    node_destroy(&b->base);
    b->running = false;

    return NULL;
}

int branch_start(branch *b) {
    if (b == NULL || b->thread != NULL) {
        return -1;
    }

    b->running = true;

    if (os_thread_create(&b->thread, branch_run, b) != 0) {
        b->running = false;
        return -1;
    }

    return 0;
}

int branch_stop(branch *b) {
    if (b == NULL) {
        return -1;
    }

    if (b->thread == NULL) {
        return 0;
    }

    b->running = false;

    if (os_thread_join(b->thread) != 0) {
        return -1;
    }

    os_thread_destroy(b->thread);
    b->thread = NULL;

    return 0;
}

msg_channel *branch_get_controller_channel(branch *b) {
    if (b == NULL) {
        return NULL;
    }

    return b->controller_channel;
}

void branch_destroy(branch *b) {
    if (b == NULL) {
        return;
    }

    if (branch_stop(b) != 0) {
        return;
    }

    msg_channel_destroy(b->controller_channel);
    pending_destroy(b->pending);

    free(b);
}