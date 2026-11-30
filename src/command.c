#include "command.h"

#include <stddef.h>
#include <string.h>
#include <stdlib.h>
#include <errno.h>
#include <limits.h>

static int parse_int(const char *str, int *value) {
    if (str == NULL || value == NULL) {
        return -1;
    }

    errno = 0;
    char *end;

    long result = strtol(str, &end, 10);

    if (end == str || *end != '\0' ||
        errno == ERANGE ||
        result < INT_MIN || result > INT_MAX) {
        return -1;
    }

    *value = (int)result;

    return 0;
}

int command_parse(const char *line, command *cmd) {
    if (line == NULL || cmd == NULL) {
        return -1;
    }

    *cmd = (command){0};
    cmd->parent_id = -1;

    char buffer[256];

    if (strlen(line) >= sizeof(buffer)) {
        return -1;
    }

    strcpy(buffer, line);

    char *tokens[4];
    size_t count = 0;

    char *token = strtok(buffer, " \t\r\n");

    while (token != NULL && count < 4) {
        tokens[count++] = token;
        token = strtok(NULL, " \t\r\n");
    }

    if (token != NULL || count == 0) {
        return -1;
    }

    if (strcmp(tokens[0], "create") == 0) {
    cmd->type = CMD_CREATE;
    } else if (strcmp(tokens[0], "remove") == 0) {
        cmd->type = CMD_REMOVE;
    } else if (strcmp(tokens[0], "exec") == 0) {
        cmd->type = CMD_EXEC;
    } else if (strcmp(tokens[0], "pingall") == 0) {
        cmd->type = CMD_PINGALL;
    } else if (strcmp(tokens[0], "exit") == 0) {
        cmd->type = CMD_EXIT;
    } else {
        return -1;
    }

    switch (cmd->type) {
        case CMD_CREATE:
            if (count != 2 && count != 3) {
                return -1;
            }

            if (parse_int(tokens[1], &cmd->id) != 0) {
                return -1;
            }

            cmd->parent_id = -1;

            if (count == 3) {
                if (parse_int(tokens[2], &cmd->parent_id) != 0) {
                    return -1;
                }
            }

            break;

        case CMD_REMOVE:
            if (count != 2) {
                return -1;
            }

            if (parse_int(tokens[1], &cmd->id) != 0) {
                return -1;
            }

            break;

        case CMD_EXEC:
            if (count != 3) {
                return -1;
            }

            if (parse_int(tokens[1], &cmd->id) != 0) {
                return -1;
            }

            if (strcmp(tokens[2], "start") == 0) {
                cmd->operation = EXEC_START;
            } else if (strcmp(tokens[2], "stop") == 0) {
                cmd->operation = EXEC_STOP;
            } else if (strcmp(tokens[2], "time") == 0) {
                cmd->operation = EXEC_TIME;
            } else {
                return -1;
            }

            break;

        case CMD_PINGALL:
        case CMD_EXIT:
            if (count != 1) {
                return -1;
            }

            break;

        default:
            return -1;
    }

    return 0;
}