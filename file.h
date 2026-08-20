#ifndef FILE_H
#define FILE_H

#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include <errno.h>
#include <inttypes.h>
#include <signal.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ipc.h>
#include <sys/msg.h>
#include <sys/sem.h>
#include <sys/shm.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define SHARED_MEMORY_KEY ((key_t)0x534f31)
#define SEMAPHORE_KEY ((key_t)0x534f32)
#define MESSAGE_QUEUE_KEY ((key_t)0x534f33)

#define READY_SEM 0
#define MUTEX_SEM 1
#define START_SEM 2
#define CONSOLE_SEM 3
#define SEMAPHORE_COUNT 4

#define MAX_ATOMS 4096
#define ACTION_TEXT_MAX 128

#define COLOR_RED "\x1b[31m"
#define COLOR_GREEN "\x1b[32m"
#define COLOR_YELLOW "\x1b[33m"
#define COLOR_BLUE "\x1b[34m"
#define COLOR_RESET "\x1b[0m"

#if defined(_SEM_SEMUN_UNDEFINED)
union semun {
    int val;
    struct semid_ds *buf;
    unsigned short *array;
};
#endif

enum termination_reason {
    TERMINATION_NONE = 0,
    TERMINATION_TIMEOUT,
    TERMINATION_EXPLODE,
    TERMINATION_BLACKOUT,
    TERMINATION_MELTDOWN,
    TERMINATION_MANUAL
};

struct simulation_config {
    int initial_atoms;
    int new_atoms;
    int min_atomic_number;
    int max_atomic_number;
    int energy_demand;
    int energy_explode_threshold;
    long activator_step_ns;
    int activations_per_step;
    long feeder_step_ns;
    int duration_seconds;
};

struct shared_state {
    pid_t master_pid;
    pid_t console_pid;
    int started;
    int running;
    int inhibitor_enabled;
    int termination_reason;
    int meltdown_errno;
    int active_atoms;
    pid_t atom_pids[MAX_ATOMS];
    int inhibitor_block_percent;
    int inhibitor_absorb_percent;
    uint64_t inhibitor_adjustments;
    char inhibitor_action[ACTION_TEXT_MAX];
    uint64_t total_atoms_created;
    uint64_t total_activations;
    uint64_t total_fissions;
    uint64_t total_waste;
    uint64_t total_energy_produced;
    uint64_t total_energy_consumed;
    uint64_t total_energy_absorbed;
    uint64_t total_fissions_blocked;
    int64_t available_energy;
};

struct activation_message {
    long mtype;
    int command;
};

struct ipc_context {
    int shared_memory_id;
    int semaphore_id;
    int message_queue_id;
    struct shared_state *state;
};

const char *config_path(void);
int load_config(struct simulation_config *config, char *error, size_t error_size);
int validate_config(const struct simulation_config *config, char *error, size_t error_size);
int random_between(int minimum, int maximum);
int choose_atomic_number(int maximum);
void seed_random(void);
int sleep_nanoseconds(long nanoseconds);

int attach_ipc(struct ipc_context *ipc, int require_message_queue);
void detach_ipc(struct ipc_context *ipc);
int semaphore_change(int semaphore_id, unsigned short number, short change);
int lock_state(int semaphore_id);
int unlock_state(int semaphore_id);
int register_atom(struct ipc_context *ipc, pid_t pid);
void unregister_atom(struct ipc_context *ipc, pid_t pid);
int snapshot_atom_pids(struct ipc_context *ipc, pid_t *pids, int capacity);

void report_meltdown(struct ipc_context *ipc, int error_number);
const char *termination_reason_name(int reason);
int64_t inhibited_energy(int raw_energy, int absorb_percent, uint64_t *absorbed);

#endif
