#include "os_api.h"

#include <stdlib.h>
#include <time.h>
#include <pthread.h>
#include <spawn.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <errno.h>

struct os_process{
    pid_t pid;
};

struct os_thread{
    pthread_t thread;
};

int os_process_create(os_process **process, const char *path, char *const argv[]) {
    if (process == NULL || path == NULL || argv == NULL) {
        return -1;
    }
    *process = NULL;
    os_process *new_process = malloc(sizeof(process));
    
    if (os_process == NULL) {
        perror("Allocation error");
        return -1;
    }

    pid_t pid = fork();

    if (pid < 0) {
        perror("Fork failed");
        return -1;
    } else if (pid > 0) {
        new_process->pid = pid;
        *process = new_process;
        return 0;
    } else {
        execpv(path, argv);
        perror("execpv");
        _exit(127);
    }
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

int os_process_wait(os_process *process) {
    if (process == NULL) {
        return -1;
    }
    int status;
    pid_t result = waitpid(process->pid, &status, 0);
    if (result != process->pid) {
        perror("waitpid");
        return -1;
    } else {
        if (!WIFEXITED(status)) {
            return -1;
        }
        return status;
    }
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