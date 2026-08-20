#include "file.h"

#include <ctype.h>

static int assign_config_value(struct simulation_config *config, const char *key, long value)
{
    if (strcmp(key, "N_ATOMI_INIT") == 0)
        config->initial_atoms = (int)value;
    else if (strcmp(key, "N_NUOVI_ATOMI") == 0)
        config->new_atoms = (int)value;
    else if (strcmp(key, "MIN_N_ATOMICO") == 0)
        config->min_atomic_number = (int)value;
    else if (strcmp(key, "N_ATOM_MAX") == 0)
        config->max_atomic_number = (int)value;
    else if (strcmp(key, "ENERGY_DEMAND") == 0)
        config->energy_demand = (int)value;
    else if (strcmp(key, "ENERGY_EXPLODE_THRESHOLD") == 0)
        config->energy_explode_threshold = (int)value;
    else if (strcmp(key, "STEP_ATTIVATORE") == 0)
        config->activator_step_ns = value;
    else if (strcmp(key, "ACTIVATIONS_PER_STEP") == 0)
        config->activations_per_step = (int)value;
    else if (strcmp(key, "STEP_ALIMENTAZIONE") == 0)
        config->feeder_step_ns = value;
    else if (strcmp(key, "DURATA_SIM") == 0)
        config->duration_seconds = (int)value;
    else if (strcmp(key, "POTENZA_INIBITORE") == 0 || strcmp(key, "DIM_ENERGIA") == 0)
        return 0;
    else
        return 1;
    return 0;
}

const char *config_path(void)
{
    const char *path = getenv("SIM_CONFIG");
    return (path != NULL && path[0] != '\0') ? path : "xx.txt";
}

int load_config(struct simulation_config *config, char *error, size_t error_size)
{
    FILE *file;
    char line[256];
    int line_number = 0;

    memset(config, 0, sizeof(*config));
    config->activations_per_step = 1;
    file = fopen(config_path(), "r");
    if (file == NULL) {
        snprintf(error, error_size, "cannot open %s: %s", config_path(), strerror(errno));
        return -1;
    }
    while (fgets(line, sizeof(line), file) != NULL) {
        char key[64];
        char trailing;
        long value;
        char *cursor = line;

        line_number++;
        while (isspace((unsigned char)*cursor))
            cursor++;
        if (*cursor == '\0' || *cursor == '#')
            continue;
        if (sscanf(cursor, "%63s %ld %c", key, &value, &trailing) != 2) {
            snprintf(error, error_size, "%s:%d: expected KEY VALUE", config_path(), line_number);
            fclose(file);
            return -1;
        }
        if (assign_config_value(config, key, value) != 0) {
            snprintf(error, error_size, "%s:%d: unknown key %s", config_path(), line_number, key);
            fclose(file);
            return -1;
        }
    }
    if (ferror(file)) {
        snprintf(error, error_size, "cannot read %s: %s", config_path(), strerror(errno));
        fclose(file);
        return -1;
    }
    fclose(file);
    return validate_config(config, error, error_size);
}

int validate_config(const struct simulation_config *config, char *error, size_t error_size)
{
    if (config->initial_atoms < 1 || config->initial_atoms > MAX_ATOMS / 2)
        snprintf(error, error_size, "N_ATOMI_INIT must be between 1 and %d", MAX_ATOMS / 2);
    else if (config->new_atoms < 1 || config->new_atoms > 100)
        snprintf(error, error_size, "N_NUOVI_ATOMI must be between 1 and 100");
    else if (config->min_atomic_number < 1)
        snprintf(error, error_size, "MIN_N_ATOMICO must be positive");
    else if (config->max_atomic_number <= config->min_atomic_number)
        snprintf(error, error_size, "N_ATOM_MAX must be greater than MIN_N_ATOMICO");
    else if (config->energy_demand < 0)
        snprintf(error, error_size, "ENERGY_DEMAND cannot be negative");
    else if (config->energy_explode_threshold < 1)
        snprintf(error, error_size, "ENERGY_EXPLODE_THRESHOLD must be positive");
    else if (config->activator_step_ns < 1000000L || config->activator_step_ns >= 1000000000L)
        snprintf(error, error_size, "STEP_ATTIVATORE must be in [1000000, 1000000000) nanoseconds");
    else if (config->activations_per_step < 1 || config->activations_per_step > 100)
        snprintf(error, error_size, "ACTIVATIONS_PER_STEP must be between 1 and 100");
    else if (config->feeder_step_ns < 1000000L || config->feeder_step_ns >= 1000000000L)
        snprintf(error, error_size, "STEP_ALIMENTAZIONE must be in [1000000, 1000000000) nanoseconds");
    else if (config->duration_seconds < 1 || config->duration_seconds > 3600)
        snprintf(error, error_size, "DURATA_SIM must be between 1 and 3600 seconds");
    else
        return 0;
    return -1;
}

void seed_random(void)
{
    struct timespec now;
    unsigned int seed;
    if (clock_gettime(CLOCK_REALTIME, &now) == -1)
        now.tv_nsec = 0;
    seed = (unsigned int)now.tv_nsec ^ (unsigned int)getpid() ^ (unsigned int)now.tv_sec;
    srand(seed);
}

int random_between(int minimum, int maximum)
{
    unsigned int range;
    if (maximum <= minimum)
        return minimum;
    range = (unsigned int)(maximum - minimum + 1);
    return minimum + (int)((unsigned int)rand() % range);
}

int choose_atomic_number(int maximum)
{
    const char *fixed_value = getenv("SIM_FIXED_ATOMIC_NUMBER");
    if (fixed_value != NULL && fixed_value[0] != '\0') {
        char *end = NULL;
        long parsed;
        errno = 0;
        parsed = strtol(fixed_value, &end, 10);
        if (errno == 0 && end != fixed_value && *end == '\0' && parsed >= 1 && parsed <= maximum)
            return (int)parsed;
    }
    return random_between(1, maximum);
}

int sleep_nanoseconds(long nanoseconds)
{
    struct timespec request;
    struct timespec remaining;
    request.tv_sec = nanoseconds / 1000000000L;
    request.tv_nsec = nanoseconds % 1000000000L;
    while (nanosleep(&request, &remaining) == -1) {
        if (errno != EINTR)
            return -1;
        request = remaining;
    }
    return 0;
}

int attach_ipc(struct ipc_context *ipc, int require_message_queue)
{
    memset(ipc, 0, sizeof(*ipc));
    ipc->shared_memory_id = shmget(SHARED_MEMORY_KEY, sizeof(struct shared_state), 0600);
    if (ipc->shared_memory_id == -1)
        return -1;
    ipc->state = shmat(ipc->shared_memory_id, NULL, 0);
    if (ipc->state == (void *)-1) {
        ipc->state = NULL;
        return -1;
    }
    ipc->semaphore_id = semget(SEMAPHORE_KEY, SEMAPHORE_COUNT, 0600);
    if (ipc->semaphore_id == -1) {
        detach_ipc(ipc);
        return -1;
    }
    ipc->message_queue_id = msgget(MESSAGE_QUEUE_KEY, 0600);
    if (require_message_queue && ipc->message_queue_id == -1) {
        detach_ipc(ipc);
        return -1;
    }
    return 0;
}

void detach_ipc(struct ipc_context *ipc)
{
    if (ipc->state != NULL) {
        (void)shmdt(ipc->state);
        ipc->state = NULL;
    }
}

int semaphore_change(int semaphore_id, unsigned short number, short change)
{
    struct sembuf operation;
    operation.sem_num = number;
    operation.sem_op = change;
    operation.sem_flg = 0;
    while (semop(semaphore_id, &operation, 1) == -1) {
        if (errno != EINTR)
            return -1;
    }
    return 0;
}

int lock_state(int semaphore_id) { return semaphore_change(semaphore_id, MUTEX_SEM, -1); }
int unlock_state(int semaphore_id) { return semaphore_change(semaphore_id, MUTEX_SEM, 1); }

int register_atom(struct ipc_context *ipc, pid_t pid)
{
    int index;
    if (lock_state(ipc->semaphore_id) == -1)
        return -1;
    for (index = 0; index < MAX_ATOMS; index++) {
        if (ipc->state->atom_pids[index] == 0) {
            ipc->state->atom_pids[index] = pid;
            ipc->state->active_atoms++;
            ipc->state->total_atoms_created++;
            (void)unlock_state(ipc->semaphore_id);
            return 0;
        }
    }
    (void)unlock_state(ipc->semaphore_id);
    errno = ENOSPC;
    return -1;
}

void unregister_atom(struct ipc_context *ipc, pid_t pid)
{
    int index;
    if (lock_state(ipc->semaphore_id) == -1)
        return;
    for (index = 0; index < MAX_ATOMS; index++) {
        if (ipc->state->atom_pids[index] == pid) {
            ipc->state->atom_pids[index] = 0;
            if (ipc->state->active_atoms > 0)
                ipc->state->active_atoms--;
            break;
        }
    }
    (void)unlock_state(ipc->semaphore_id);
}

int snapshot_atom_pids(struct ipc_context *ipc, pid_t *pids, int capacity)
{
    int count = 0;
    int index;
    if (lock_state(ipc->semaphore_id) == -1)
        return -1;
    for (index = 0; index < MAX_ATOMS && count < capacity; index++) {
        if (ipc->state->atom_pids[index] > 0)
            pids[count++] = ipc->state->atom_pids[index];
    }
    (void)unlock_state(ipc->semaphore_id);
    return count;
}

void report_meltdown(struct ipc_context *ipc, int error_number)
{
    if (lock_state(ipc->semaphore_id) == -1)
        return;
    if (ipc->state->termination_reason == TERMINATION_NONE) {
        ipc->state->termination_reason = TERMINATION_MELTDOWN;
        ipc->state->meltdown_errno = error_number;
    }
    ipc->state->running = 0;
    (void)unlock_state(ipc->semaphore_id);
}

const char *termination_reason_name(int reason)
{
    switch (reason) {
    case TERMINATION_TIMEOUT: return "timeout";
    case TERMINATION_EXPLODE: return "explode";
    case TERMINATION_BLACKOUT: return "blackout";
    case TERMINATION_MELTDOWN: return "meltdown";
    case TERMINATION_MANUAL: return "manual stop";
    default: return "running";
    }
}

int64_t inhibited_energy(int raw_energy, int absorb_percent, uint64_t *absorbed)
{
    int64_t amount = ((int64_t)raw_energy * absorb_percent) / 100;
    *absorbed = (uint64_t)amount;
    return (int64_t)raw_energy - amount;
}
