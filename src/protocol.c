#include "protocol.h"

static void write_number(uint8_t *buffer, uint64_t value, size_t bytes) {
    for (size_t i = 0; i < bytes; i++) {
        buffer[i] = (uint8_t)(value >> ((bytes - i - 1) * 8));
    }
}

static uint64_t read_number(const uint8_t *buffer, size_t bytes) {
    uint64_t result = 0;

    for (size_t i = 0; i < bytes; i++) {
        result = (result << 8) | buffer[i];
    }

    return result;
}

int message_serialize(const message *msg, uint8_t *buffer, size_t capacity) {
    if (msg == NULL || buffer == NULL || capacity < MESSAGE_SIZE) {
        return -1;
    }

    if (msg->type < MSG_CREATE || msg->type > MSG_SHUTDOWN) {
        return -1;
    }

    if (msg->status < STATUS_OK || msg->status > STATUS_ERROR) {
        return -1;
    }

    write_number(buffer, msg->request_id, 8);
    write_number(buffer + 8, msg->type, 1);
    write_number(buffer + 9, (uint32_t)msg->target_id, 4);
    write_number(buffer + 13, (uint32_t)msg->new_node_id, 4);
    write_number(buffer + 17, msg->status, 1);
    write_number(buffer + 18, msg->result, 8);

    return 0;
}

int message_deserialize(message *msg, const uint8_t *buffer, size_t size) {
    if (msg == NULL || buffer == NULL || size != MESSAGE_WIRE_SIZE) {
        return -1;
    }

    uint64_t type = read_number(buffer + 8, 1);
    uint64_t status = read_number(buffer + 17, 1);

    if (type > MSG_SHUTDOWN || status > STATUS_ERROR) {
        return -1;
    }

    msg->request_id = read_number(buffer, 8);
    msg->type = (message_type)type;
    msg->target_id = (int32_t)read_number(buffer + 9, 4);
    msg->new_node_id = (int32_t)read_number(buffer + 13, 4);
    msg->status = (response_status)status;
    msg->result = read_number(buffer + 18, 8);

    return 0;
}