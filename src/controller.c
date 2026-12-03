#include "include/os_api.h"
#include "controller.h"
#include "branch.h"
#include "topology.h"
#include "pending.h"
#include "command.h"
#include "address.h"
#include "protocol.h"
#include "messaging.h"

#include <stdlib.h>
#include <stdio.h>
#include <stdbool.h>
#include <stdint.h>
#include <inttypes.h>
#include <stdatomic.h>
#include <string.h>

#define NODE_CAPACITY (MAX_NODE_ID + 1)
#define INPUT_ADDRESS "inproc://controller_input"
#define POLL_TIMEOUT_MS 100
#define REQUEST_TIMEOUT_MS 6500
#define STARTUP_TIMEOUT_MS 8000
#define INPUT_SIZE 256

#ifndef WORKER_PATH
#ifdef _WIN32
#define WORKER_PATH ".\\main_worker.exe"
#else
#define WORKER_PATH "./main_worker"
#endif
#endif

struct controller {
    topology *network;
    pending_requests *pending;

    msg_context *context;
    msg_channel *input_channel;
    os_thread *input_thread;

    branch *branches[NODE_CAPACITY];
    os_process *processes[NODE_CAPACITY];
    size_t branch_limit;

    uint64_t next_request_id;

    bool ping_active;
    size_t ping_remaining;
    bool unavailable[NODE_CAPACITY];

    atomic_bool running;
    atomic_bool input_failed;
};

int controller_create(controller **c) {
    if (c == NULL) {
        return -1;
    }

    *c = NULL;

    controller *new_c = calloc(1, sizeof(controller));

    if (new_c == NULL) {
        return -1;
    }

    atomic_init(&new_c->running, false);
    atomic_init(&new_c->input_failed, false);
    new_c->next_request_id = 1;

    if (topology_create(&new_c->network) != 0) {
        free(new_c);
        return -1;
    }

    if (pending_create(&new_c->pending) != 0) {
        topology_destroy(new_c->network);
        free(new_c);
        return -1;
    }

    if (msg_context_create(&new_c->context) != 0) {
        pending_destroy(new_c->pending);
        topology_destroy(new_c->network);
        free(new_c);
        return -1;
    }

    if (msg_channel_create(new_c->context, CHANNEL_LOCAL,
                           &new_c->input_channel) != 0) {
        msg_context_destroy(new_c->context);
        pending_destroy(new_c->pending);
        topology_destroy(new_c->network);
        free(new_c);
        return -1;
    }

    if (msg_bind(new_c->input_channel, INPUT_ADDRESS) != 0) {
        msg_channel_destroy(new_c->input_channel);
        msg_context_destroy(new_c->context);
        pending_destroy(new_c->pending);
        topology_destroy(new_c->network);
        free(new_c);
        return -1;
    }

    *c = new_c;

    return 0;
}

static bool controller_valid_id(int id) {
    return id >= 0 && id <= MAX_NODE_ID;
}

static uint64_t controller_deadline(uint64_t timeout) {
    uint64_t now = os_monotonic_ms();

    if (now == UINT64_MAX || now >= UINT64_MAX - timeout) {
        return UINT64_MAX;
    }

    return now + timeout;
}

static int controller_poll_timeout(uint64_t deadline) {
    uint64_t now = os_monotonic_ms();

    if (now == UINT64_MAX || now >= deadline) {
        return 0;
    }

    uint64_t remaining = deadline - now;

    return remaining > POLL_TIMEOUT_MS
        ? POLL_TIMEOUT_MS : (int)remaining;
}

static int controller_send_input(controller *c, msg_channel *channel,
                                 const command *cmd) {
    while (c->running) {
        msg_status status = msg_send(channel, cmd, sizeof(*cmd));

        if (status == MSG_SUCCESS) {
            return 0;
        }

        if (status == MSG_ERROR) {
            return -1;
        }

        msg_event event = {channel, false, true};

        if (msg_poll(&event, 1, POLL_TIMEOUT_MS) < 0) {
            return -1;
        }
    }

    return -1;
}

static void *controller_input_run(void *arg) {
    controller *c = arg;
    msg_channel *channel = NULL;

    if (msg_channel_create(c->context, CHANNEL_LOCAL, &channel) != 0) {
        c->input_failed = true;
        return NULL;
    }

    if (msg_connect(channel, INPUT_ADDRESS) != 0) {
        msg_channel_destroy(channel);
        c->input_failed = true;
        return NULL;
    }

    char line[INPUT_SIZE];

    while (c->running) {
        command cmd = {0};

        if (fgets(line, sizeof(line), stdin) == NULL) {
            cmd.type = CMD_EXIT;
        } else if (strchr(line, '\n') == NULL && !feof(stdin)) {
            int ch;

            while ((ch = getchar()) != '\n' && ch != EOF) {
            }

            cmd.type = (command_type)-1;
        } else if (command_parse(line, &cmd) != 0) {
            cmd.type = (command_type)-1;
        }

        if (controller_send_input(c, channel, &cmd) != 0) {
            if (c->running) {
                c->input_failed = true;
            }

            break;
        }

        if (cmd.type == CMD_EXIT) {
            break;
        }
    }

    while (c->running && !c->input_failed) {
        msg_event event = {channel, true, false};

        if (msg_poll(&event, 1, POLL_TIMEOUT_MS) < 0) {
            c->input_failed = true;
            break;
        }
    }

    msg_channel_destroy(channel);

    return NULL;
}

static int controller_find_free_branch(controller *c) {
    for (int id = 0; id <= MAX_NODE_ID; id++) {
        if (c->branches[id] == NULL &&
            topology_branch_count(c->network, id) == 0) {
            return id;
        }
    }

    return -1;
}

static int controller_open_branch(controller *c, int id, int root_id) {
    if (!controller_valid_id(id) || c->branches[id] != NULL) {
        return -1;
    }

    branch *new_b = NULL;

    if (branch_create(&new_b, c->context, id, root_id) != 0) {
        return -1;
    }

    if (branch_start(new_b) != 0) {
        branch_destroy(new_b);
        return -1;
    }

    c->branches[id] = new_b;

    if ((size_t)id >= c->branch_limit) {
        c->branch_limit = (size_t)id + 1;
    }

    return 0;
}

static int controller_close_branch(controller *c, int id) {
    if (!controller_valid_id(id)) {
        return -1;
    }

    if (c->branches[id] == NULL) {
        return 0;
    }

    if (branch_stop(c->branches[id]) != 0) {
        return -1;
    }

    branch_destroy(c->branches[id]);
    c->branches[id] = NULL;

    while (c->branch_limit > 0 &&
           c->branches[c->branch_limit - 1] == NULL) {
        c->branch_limit--;
    }

    return 0;
}

static msg_channel *controller_get_channel(controller *c, int branch_id) {
    if (!controller_valid_id(branch_id) || c->branches[branch_id] == NULL) {
        return NULL;
    }

    return branch_get_controller_channel(c->branches[branch_id]);
}

static int controller_start_process(controller *c, int id, int parent_id) {
    char path[] = WORKER_PATH;
    char id_arg[32];
    char parent_arg[32];

    snprintf(id_arg, sizeof(id_arg), "%d", id);
    snprintf(parent_arg, sizeof(parent_arg), "%d", parent_id);

    char *argv[] = {path, id_arg, parent_arg, NULL};

    return os_process_create(&c->processes[id], path, argv);
}

static int controller_stop_process(controller *c, int id) {
    os_process *process = c->processes[id];

    if (process == NULL) {
        return 0;
    }

    if (os_process_terminate(process) != 0) {
        return -1;
    }

    if (os_process_wait(process) != 0) {
        return -1;
    }

    os_process_destroy(process);
    c->processes[id] = NULL;

    return 0;
}

static message controller_make_message(controller *c, message_type type,
                                       int target_id, int new_node_id) {
    message msg = {
        .request_id = c->next_request_id++,
        .type = type,
        .target_id = target_id,
        .new_node_id = new_node_id,
        .status = STATUS_OK,
        .result = 0
    };

    return msg;
}

static msg_status controller_send_message(msg_channel *channel,
                                          const message *msg) {
    uint8_t buffer[MESSAGE_SIZE];

    if (channel == NULL || message_serialize(msg, buffer, sizeof(buffer)) != 0) {
        return MSG_ERROR;
    }

    return msg_send(channel, buffer, sizeof(buffer));
}

static msg_status controller_receive_message(msg_channel *channel,
                                             message *msg) {
    uint8_t buffer[MESSAGE_SIZE];
    size_t received = 0;

    msg_status status = msg_receive(channel, buffer, sizeof(buffer), &received);

    if (status != MSG_SUCCESS) {
        return status;
    }

    if (received != MESSAGE_SIZE ||
        message_deserialize(msg, buffer, received) != 0) {
        return MSG_ERROR;
    }

    return MSG_SUCCESS;
}

static response_status controller_request(controller *c, int branch_id,
                                          message_type type, int target_id,
                                          int new_node_id, uint64_t deadline) {
    msg_channel *channel = controller_get_channel(c, branch_id);

    if (channel == NULL) {
        return STATUS_UNAVAILABLE;
    }

    if (deadline == UINT64_MAX) {
        return STATUS_ERROR;
    }

    message msg = controller_make_message(c, type, target_id, new_node_id);
    bool sent = false;

    while (c->running) {
        int timeout = controller_poll_timeout(deadline);

        if (timeout == 0) {
            return STATUS_UNAVAILABLE;
        }

        if (!sent) {
            msg_status status = controller_send_message(channel, &msg);

            if (status == MSG_ERROR) {
                return STATUS_ERROR;
            }

            sent = status == MSG_SUCCESS;
        }

        msg_event event = {channel, sent, !sent};

        if (msg_poll(&event, 1, timeout) < 0) {
            return STATUS_ERROR;
        }

        if (sent && event.readable) {
            message response;

            msg_status status = controller_receive_message(channel, &response);

            if (status == MSG_ERROR) {
                return STATUS_ERROR;
            }

            if (status == MSG_SUCCESS && response.request_id == msg.request_id &&
                response.type == msg.type && response.target_id == msg.target_id) {
                return response.status;
            }
        }
    }

    return STATUS_ERROR;
}

static response_status controller_probe(controller *c, int branch_id, int id) {
    uint64_t deadline = controller_deadline(STARTUP_TIMEOUT_MS);

    if (deadline == UINT64_MAX) {
        return STATUS_ERROR;
    }

    msg_channel *channel = controller_get_channel(c, branch_id);

    if (channel == NULL) {
        return STATUS_UNAVAILABLE;
    }

    while (c->running && controller_poll_timeout(deadline) > 0) {
        response_status status = controller_request(c, branch_id, MSG_PING,
                                                    id, -1, deadline);

        if (status != STATUS_UNAVAILABLE) {
            return status;
        }

        int timeout = controller_poll_timeout(deadline);

        if (timeout == 0) {
            break;
        }

        msg_event event = {channel, true, false};

        if (msg_poll(&event, 1, timeout) < 0) {
            return STATUS_ERROR;
        }
    }

    return STATUS_UNAVAILABLE;
}

static response_status controller_link(controller *c, int branch_id,
                                         int parent_id, int child_id) {
    return controller_request(c, branch_id, MSG_CREATE, parent_id,
                              child_id, controller_deadline(REQUEST_TIMEOUT_MS));
}

static void controller_rollback_create(controller *c, int id, int parent_id,
                                       int branch_id, bool root) {
    if (root) {
        controller_close_branch(c, branch_id);
    }

    controller_stop_process(c, id);

    if (!root) {
        controller_link(c, branch_id, parent_id, -1);
    }
}

static void controller_handle_create(controller *c, const command *cmd) {
    int id = cmd->id;
    int parent_id = cmd->parent_id;
    int branch_id;
    bool root = parent_id == -1;

    if (!controller_valid_id(id)) {
        printf("Error: Invalid node id\n");
        return;
    }

    if (topology_find(c->network, id) != NULL || c->processes[id] != NULL) {
        printf("Error: Already exists\n");
        return;
    }

    if (root) {
        branch_id = controller_find_free_branch(c);

        if (branch_id < 0) {
            printf("Error: Cannot create branch\n");
            return;
        }
    } else {
        node_info *parent = topology_find(c->network, parent_id);

        if (parent == NULL) {
            printf("Error: Parent not found\n");
            return;
        }

        branch_id = parent->branch_id;

        if (controller_request(c, branch_id, MSG_PING, parent_id, -1,
                               controller_deadline(REQUEST_TIMEOUT_MS)) != STATUS_OK) {
            printf("Error: Parent is unavailable\n");
            return;
        }

        if (topology_find_child(c->network, parent_id) != NULL) {
            printf("Error: Parent already has a child\n");
            return;
        }
    }

    if (controller_start_process(c, id, parent_id) != 0) {
        printf("Error: Cannot create process\n");
        return;
    }

    if (root) {
        if (controller_open_branch(c, branch_id, id) != 0) {
            controller_stop_process(c, id);
            printf("Error: Cannot create branch\n");
            return;
        }
    } else {
        response_status status = controller_link(c, branch_id, parent_id, id);

        if (status != STATUS_OK) {
            controller_rollback_create(c, id, parent_id, branch_id, root);

            if (status == STATUS_UNAVAILABLE) {
                printf("Error: Parent is unavailable\n");
            } else {
                printf("Error: Cannot connect node to parent\n");
            }

            return;
        }
    }

    if (controller_probe(c, branch_id, id) != STATUS_OK) {
        controller_rollback_create(c, id, parent_id, branch_id, root);
        printf("Error: Node is unavailable\n");
        return;
    }

    node_info info = {
        .id = id,
        .parent_id = parent_id,
        .branch_id = branch_id,
        .pid = os_process_get_pid(c->processes[id])
    };

    if (topology_add(c->network, info) != 0) {
        controller_rollback_create(c, id, parent_id, branch_id, root);
        printf("Error: Cannot update topology\n");
        return;
    }

    printf("Ok: %" PRIu64 "\n", info.pid);
}

static void controller_handle_remove(controller *c, const command *cmd) {
    node_info *info = topology_find(c->network, cmd->id);

    if (info == NULL) {
        printf("Error: Not found\n");
        return;
    }

    int id = info->id;
    int parent_id = info->parent_id;
    int branch_id = info->branch_id;
    node_info *child = topology_find_child(c->network, id);
    int child_id = child == NULL ? -1 : child->id;

    if (controller_request(c, branch_id, MSG_PING, id, -1,
                           controller_deadline(REQUEST_TIMEOUT_MS)) != STATUS_OK) {
        printf("Error: Node is unavailable\n");
        return;
    }

    if (controller_stop_process(c, id) != 0) {
        printf("Error: Cannot terminate process\n");
        return;
    }

    bool updated = true;

    if (topology_remove(c->network, id) != 0) {
        updated = false;
    }

    if (child_id != -1 &&
        topology_set_parent(c->network, child_id, parent_id) != 0) {
        updated = false;
    }

    bool linked = true;

    if (parent_id == -1) {
        if (controller_close_branch(c, branch_id) != 0) {
            linked = false;
        } else if (child_id != -1 &&
                   controller_open_branch(c, branch_id, child_id) != 0) {
            linked = false;
        }
    } else if (controller_link(c, branch_id, parent_id, child_id) != STATUS_OK) {
        linked = false;
    }

    if (linked && child_id != -1 &&
        controller_probe(c, branch_id, child_id) != STATUS_OK) {
        linked = false;
    }

    if (!updated || !linked) {
        printf("Error: Node removed, cannot restore topology\n");
        return;
    }

    printf("Ok\n");
}

static response_status controller_dispatch(controller *c, int branch_id,
                                            message_type type, int target_id) {
    msg_channel *channel = controller_get_channel(c, branch_id);

    if (channel == NULL) {
        return STATUS_UNAVAILABLE;
    }

    uint64_t deadline = controller_deadline(REQUEST_TIMEOUT_MS);

    if (deadline == UINT64_MAX) {
        return STATUS_ERROR;
    }

    message msg = controller_make_message(c, type, target_id, -1);

    pending_request request = {
        .request_id = msg.request_id,
        .target_id = target_id,
        .type = type,
        .deadline = deadline
    };

    if (pending_add(c->pending, request) != 0) {
        return STATUS_ERROR;
    }

    msg_status status = controller_send_message(channel, &msg);

    if (status != MSG_SUCCESS) {
        pending_remove(c->pending, msg.request_id);

        return status == MSG_WOULD_BLOCK
            ? STATUS_UNAVAILABLE : STATUS_ERROR;
    }

    return STATUS_OK;
}

static void controller_print_exec(int id, message_type type,
                                  response_status status, uint64_t result) {
    if (status == STATUS_OK) {
        if (type == MSG_TIME) {
            printf("Ok:%d: %" PRIu64 "\n", id, result);
        } else {
            printf("Ok:%d\n", id);
        }
    } else if (status == STATUS_NOT_FOUND) {
        printf("Error:%d: Not found\n", id);
    } else if (status == STATUS_UNAVAILABLE) {
        printf("Error:%d: Node is unavailable\n", id);
    } else {
        printf("Error:%d: Cannot execute command\n", id);
    }
}

static void controller_handle_exec(controller *c, const command *cmd) {
    node_info *info = topology_find(c->network, cmd->id);

    if (info == NULL) {
        printf("Error:%d: Not found\n", cmd->id);
        return;
    }

    message_type type;

    switch (cmd->operation) {
        case EXEC_START:
            type = MSG_START;
            break;
        case EXEC_STOP:
            type = MSG_STOP;
            break;
        case EXEC_TIME:
            type = MSG_TIME;
            break;
        default:
            printf("Error:%d: Invalid command\n", cmd->id);
            return;
    }

    response_status status = controller_dispatch(c, info->branch_id, type, cmd->id);

    if (status != STATUS_OK) {
        controller_print_exec(cmd->id, type, status, 0);
    }
}

static void controller_finish_pingall(controller *c) {
    if (!c->ping_active || c->ping_remaining != 0) {
        return;
    }

    printf("Ok: ");

    bool first = true;

    for (int id = 0; id <= MAX_NODE_ID; id++) {
        if (c->unavailable[id]) {
            printf("%s%d", first ? "" : ";", id);
            first = false;
        }
    }

    if (first) {
        printf("-1");
    }

    printf("\n");
    c->ping_active = false;
}

static void controller_handle_pingall(controller *c) {
    c->ping_active = true;
    c->ping_remaining = 0;

    memset(c->unavailable, 0, sizeof(c->unavailable));

    for (int id = 0; id <= MAX_NODE_ID; id++) {
        if (c->processes[id] == NULL) {
            continue;
        }

        node_info *info = topology_find(c->network, id);

        if (info == NULL) {
            continue;
        }

        response_status status = controller_dispatch(c, info->branch_id,
                                                      MSG_PING, id);

        if (status == STATUS_OK) {
            c->ping_remaining++;
        } else {
            c->unavailable[id] = true;
        }
    }

    controller_finish_pingall(c);
}

static void controller_finish_request(controller *c, const pending_request *request,
                                      response_status status, uint64_t result) {
    if (request->type == MSG_PING) {
        if (c->ping_active && c->ping_remaining > 0) {
            if (status != STATUS_OK) {
                c->unavailable[request->target_id] = true;
            }

            c->ping_remaining--;
            controller_finish_pingall(c);
        }
    } else {
        controller_print_exec(request->target_id, request->type, status, result);
    }
}

static void controller_handle_response(controller *c, const message *msg) {
    pending_request *request = pending_find(c->pending, msg->request_id);

    if (request == NULL || request->type != msg->type ||
        request->target_id != msg->target_id) {
        return;
    }

    pending_request completed = *request;

    if (pending_remove(c->pending, msg->request_id) != 0) {
        return;
    }

    controller_finish_request(c, &completed, msg->status, msg->result);
}

static int controller_check_timeouts(controller *c) {
    uint64_t now = os_monotonic_ms();

    if (now == UINT64_MAX) {
        return -1;
    }

    pending_request *expired;

    while ((expired = pending_find_expired(c->pending, now)) != NULL) {
        pending_request completed = *expired;

        if (pending_remove(c->pending, completed.request_id) != 0) {
            return -1;
        }

        controller_finish_request(c, &completed, STATUS_UNAVAILABLE, 0);
    }

    return 0;
}

static void controller_handle_command(controller *c, const command *cmd) {
    switch (cmd->type) {
        case CMD_CREATE:
            controller_handle_create(c, cmd);
            break;
        case CMD_REMOVE:
            controller_handle_remove(c, cmd);
            break;
        case CMD_EXEC:
            controller_handle_exec(c, cmd);
            break;
        case CMD_PINGALL:
            controller_handle_pingall(c);
            break;
        case CMD_EXIT:
            c->running = false;
            break;
        default:
            printf("Error: Invalid command\n");
            break;
    }
}

static int controller_join_input(controller *c) {
    if (c->input_thread == NULL) {
        return 0;
    }

    if (os_thread_join(c->input_thread) != 0) {
        return -1;
    }

    os_thread_destroy(c->input_thread);
    c->input_thread = NULL;

    return 0;
}

int controller_run(controller *c) {
    if (c == NULL || c->input_thread != NULL) {
        return -1;
    }

    msg_event *events = malloc((NODE_CAPACITY + 1) * sizeof(msg_event));

    if (events == NULL) {
        return -1;
    }

    c->running = true;
    c->input_failed = false;

    if (os_thread_create(&c->input_thread, controller_input_run, c) != 0) {
        c->running = false;
        free(events);
        return -1;
    }

    command deferred = {0};
    bool has_deferred = false;
    int result = 0;

    while (c->running) {
        if (c->input_failed) {
            result = -1;
            break;
        }

        if (has_deferred && pending_count(c->pending) == 0) {
            controller_handle_command(c, &deferred);
            has_deferred = false;
            fflush(stdout);
            continue;
        }

        size_t count = 0;
        bool poll_input = !has_deferred;

        if (poll_input) {
            events[count++] = (msg_event){c->input_channel, true, false};
        }

        size_t first_branch = count;

        for (size_t id = 0; id < c->branch_limit; id++) {
            if (c->branches[id] != NULL) {
                msg_channel *channel = branch_get_controller_channel(c->branches[id]);
                events[count++] = (msg_event){channel, true, false};
            }
        }

        if (count == 0 || msg_poll(events, count, POLL_TIMEOUT_MS) < 0) {
            result = -1;
            break;
        }

        for (size_t i = first_branch; i < count; i++) {
            if (events[i].readable) {
                message msg;

                if (controller_receive_message(events[i].channel, &msg) == MSG_SUCCESS) {
                    controller_handle_response(c, &msg);
                }
            }
        }

        if (controller_check_timeouts(c) != 0) {
            result = -1;
            break;
        }

        if (poll_input && events[0].readable) {
            command cmd;
            size_t received = 0;

            if (msg_receive(c->input_channel, &cmd, sizeof(cmd), &received) == MSG_SUCCESS &&
                received == sizeof(cmd)) {
                if (cmd.type != CMD_EXEC && pending_count(c->pending) != 0) {
                    deferred = cmd;
                    has_deferred = true;
                } else {
                    controller_handle_command(c, &cmd);
                }
            }
        }

        fflush(stdout);
    }

    c->running = false;
    free(events);

    if (controller_join_input(c) != 0) {
        return -1;
    }

    return result;
}

void controller_destroy(controller *c) {
    if (c == NULL) {
        return;
    }

    c->running = false;

    if (controller_join_input(c) != 0) {
        return;
    }

    for (size_t id = 0; id < c->branch_limit;) {
        if (controller_close_branch(c, (int)id) != 0) {
            return;
        }

        id++;
    }

    for (int id = 0; id <= MAX_NODE_ID; id++) {
        if (c->processes[id] != NULL) {
            controller_stop_process(c, id);
        }
    }

    msg_channel_destroy(c->input_channel);
    msg_context_destroy(c->context);
    pending_destroy(c->pending);
    topology_destroy(c->network);

    free(c);
}
