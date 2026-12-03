#ifndef ADDRESS_H
#define ADDDRESS_H

#include <stdlib.h>

#define BASE_PORT 10000
#define MAX_NODE_ID (65535 - BASE_PORT)
#define ADDRESS_SIZE 64

int get_tcp_address(int id, char *address, size_t capacity);
int get_inproc_address(int id, char *address, size_t capacity);

#endif