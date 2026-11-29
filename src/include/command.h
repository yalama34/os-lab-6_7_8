#ifndef COMMAND_H
#define COMMAND_H

typedef enum command_type{
    CMD_CREATE,
    CMD_REMOVE,
    CMD_EXEC,
    CMD_PINGALL,
    CMD_EXIT
} command_type;

typedef enum exec_type{
    EXEC_START,
    EXEC_STOP,
    EXEC_TIME
} exec_type;

typedef struct command{
    command_type type;
    int id;
    int parent_id;
    exec_type operation;
} command;

int command_parse(const char *line, command *cmd);

#endif