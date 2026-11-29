#define _POSIX_C_SOURCE 200809L

#include "os_api.h"

#include <stdlib.h>
#include <stdio.h>
#include <time.h>
#include <pthread.h>
#include <spawn.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <errno.h>

extern char **environ;

struct os_process{
    pid_t pid;
};

struct os_thread{
    pthread_t thread;
};

int os_process_create(os_process **process, const char *path, char *const argv[]){
    if (process == NULL || path == NULL || argv == NULL){
        return -1;
    }

    *process = NULL;
    os_process *new_process = malloc(sizeof(*new_process));
    if (new_process == NULL){
        perror("Allocation error");
        return -1;
    }

    int err = posix_spawn(
        &new_process->pid,
        path,
        NULL,
        NULL,
        argv,
        environ
    );

    if (err != 0){
        errno = err;
        perror("posix_spawn");
        free(new_process);
        return -1;
    }

    *process = new_process;

    return 0;
}

int os_process_terminate(os_process *process) {
    if (process == NULL) {
        return -1;
    } 
    if (kill(process->pid, SIGTERM) == -1) {
        perror("kill failed");
        return -1;
    }
    return 0;
}

int os_process_wait(os_process *process){
    if (process == NULL){
        return -1;
    }

    pid_t result;

    do{
        result = waitpid(process->pid, NULL, 0);
    } while (result == -1 && errno == EINTR);

    if (result == -1){
        perror("waitpid");
        return -1;
    }

    return 0;
}

uint64_t os_process_get_pid(const os_process *process) {
    return process->pid;
}

void os_process_destroy(os_process *process) {
    if (process == NULL) {
        return;
    } 
    free(process);
    return;
}

int os_thread_create(os_thread **thread, thread_function function, void *arg){
    if (thread == NULL || function == NULL){
        return -1;
    }

    *thread = NULL;

    os_thread *new_thread = malloc(sizeof(*new_thread));

    if (new_thread == NULL){
        perror("Allocation error");
        return -1;
    }

    int err = pthread_create(
        &new_thread->thread,
        NULL,
        function,
        arg
    );

    if (err != 0){
        errno = err;
        perror("pthread_create");
        free(new_thread);
        return -1;
    }

    *thread = new_thread;
    return 0;
}

int os_thread_join(os_thread *thread) {
    if (thread == NULL) {
        return -1;
    }
    if (pthread_join(thread->thread, NULL) != 0) {
        return -1;
    }
    return 0;
} 

void os_thread_destroy(os_thread *thread) {
    if (thread == NULL) {
        return;
    } 
    free(thread);
    return;
}

uint64_t os_monotonic_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);

    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0){
        perror("clock_gettime");
        return UINT64_MAX;
    }

    return (uint64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}