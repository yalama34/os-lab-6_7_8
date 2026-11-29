#ifndef OS_API_H
#define OS_API_H

#include <stdint.h>

typedef struct os_process os_process;
typedef struct os_thread os_thread;

typedef void *(*thread_function)(void *);

int os_process_create(os_process **process, const char *path, char *const argv[]);
int os_process_terminate(os_process *process);
int os_process_wait(os_process *process);
uint64_t os_process_get_pid(const os_process *process);
void os_process_destroy(os_process *process);
int os_thread_create(os_thread **thread, thread_function function, void *arg);
int os_thread_join(os_thread *thread);
void os_thread_destroy(os_thread *thread);

uint64_t os_monotonic_ms(void);

#endif