#include "file.h"

#include <stdbool.h>
#include <sys/stat.h>

static volatile sig_atomic_t stop_requested = 0;
static int dashboard_warning_printed = 0;
static int dashboard_elapsed_seconds = 0;
static int dashboard_has_previous = 0;
static struct shared_state dashboard_previous_for_final;

struct child_processes {
    pid_t activator;
    pid_t feeder;
    pid_t inhibitor;
    pid_t *direct_children;
    int count;
    int capacity;
};

static void handle_signal(int signal_number)
{
    (void)signal_number;
    stop_requested = 1;
}

static void remove_ipc_resources(void)
{
    int id;

    id = msgget(MESSAGE_QUEUE_KEY, 0600);
    if (id != -1)
        (void)msgctl(id, IPC_RMID, NULL);
    id = semget(SEMAPHORE_KEY, SEMAPHORE_COUNT, 0600);
    if (id != -1)
        (void)semctl(id, 0, IPC_RMID);
    id = shmget(SHARED_MEMORY_KEY, sizeof(struct shared_state), 0600);
    if (id != -1)
        (void)shmctl(id, IPC_RMID, NULL);
}

static int prepare_clean_ipc(void)
{
    int id = shmget(SHARED_MEMORY_KEY, sizeof(struct shared_state), 0600);

    if (id != -1) {
        struct shared_state *old_state = shmat(id, NULL, SHM_RDONLY);
        if (old_state != (void *)-1) {
            pid_t old_master = old_state->master_pid;
            (void)shmdt(old_state);
            if (old_master > 1 && kill(old_master, 0) == 0) {
                fprintf(stderr, "A simulation is already running (master PID %d).\n", old_master);
                return -1;
            }
        }
    }
    remove_ipc_resources();
    return 0;
}

static int create_ipc(struct ipc_context *ipc)
{
    unsigned short initial_values[SEMAPHORE_COUNT] = {0, 1, 0, 0};
    union semun argument;

    memset(ipc, 0, sizeof(*ipc));
    ipc->shared_memory_id = shmget(SHARED_MEMORY_KEY, sizeof(struct shared_state), IPC_CREAT | IPC_EXCL | 0600);
    if (ipc->shared_memory_id == -1)
        return -1;
    ipc->state = shmat(ipc->shared_memory_id, NULL, 0);
    if (ipc->state == (void *)-1) {
        ipc->state = NULL;
        remove_ipc_resources();
        return -1;
    }
    ipc->semaphore_id = semget(SEMAPHORE_KEY, SEMAPHORE_COUNT, IPC_CREAT | IPC_EXCL | 0600);
    if (ipc->semaphore_id == -1) {
        detach_ipc(ipc);
        remove_ipc_resources();
        return -1;
    }
    argument.array = initial_values;
    if (semctl(ipc->semaphore_id, 0, SETALL, argument) == -1) {
        detach_ipc(ipc);
        remove_ipc_resources();
        return -1;
    }
    ipc->message_queue_id = msgget(MESSAGE_QUEUE_KEY, IPC_CREAT | IPC_EXCL | 0600);
    if (ipc->message_queue_id == -1) {
        detach_ipc(ipc);
        remove_ipc_resources();
        return -1;
    }
    memset(ipc->state, 0, sizeof(*ipc->state));
    ipc->state->master_pid = getpid();
    snprintf(ipc->state->inhibitor_action, ACTION_TEXT_MAX, "Inhibitor disabled");
    return 0;
}

static int remember_child(struct child_processes *children, pid_t pid)
{
    if (children->count >= children->capacity) {
        errno = ENOSPC;
        return -1;
    }
    children->direct_children[children->count++] = pid;
    return 0;
}

static int injected_fork_failure(void)
{
    static long fork_attempt = 0;
    const char *setting = getenv("SIM_FORK_FAILURE_AFTER");
    char *end = NULL;
    long failure_after;

    if (setting == NULL || setting[0] == '\0')
        return 0;
    errno = 0;
    failure_after = strtol(setting, &end, 10);
    if (errno != 0 || end == setting || *end != '\0' || failure_after < 0)
        return 0;
    if (fork_attempt++ >= failure_after) {
        errno = EAGAIN;
        return 1;
    }
    return 0;
}

static pid_t spawn_program(struct child_processes *children, const char *path, char *const arguments[])
{
    pid_t pid;

    if (injected_fork_failure())
        return -1;
    pid = fork();

    if (pid == -1)
        return -1;
    if (pid == 0) {
        execv(path, arguments);
        perror(path);
        _exit(EXIT_FAILURE);
    }
    if (remember_child(children, pid) == -1) {
        (void)kill(pid, SIGTERM);
        return -1;
    }
    return pid;
}

static pid_t spawn_atom(struct child_processes *children, int atomic_number)
{
    char number[32];
    char *arguments[] = {"./atomo", number, NULL};

    snprintf(number, sizeof(number), "%d", atomic_number);
    return spawn_program(children, arguments[0], arguments);
}

static int wait_for_ready_processes(int semaphore_id, int expected)
{
    int index;
    for (index = 0; index < expected; index++) {
        if (stop_requested)
            return -1;
        if (semaphore_change(semaphore_id, READY_SEM, -1) == -1)
            return -1;
    }
    return 0;
}

static int wait_for_console(int semaphore_id)
{
    struct sembuf operation = {CONSOLE_SEM, -1, 0};

    while (semop(semaphore_id, &operation, 1) == -1) {
        if (errno == EINTR && !stop_requested)
            continue;
        return -1;
    }
    return 0;
}

static int controller_failed(struct child_processes *children)
{
    pid_t controllers[] = {children->activator, children->feeder, children->inhibitor};
    size_t index;

    for (index = 0; index < sizeof(controllers) / sizeof(controllers[0]); index++) {
        int status;
        pid_t result = waitpid(controllers[index], &status, WNOHANG);
        if (result == controllers[index])
            return 1;
    }
    return 0;
}

static void print_tick(const struct shared_state *state, const struct shared_state *previous, int elapsed)
{
    uint64_t activations = state->total_activations - previous->total_activations;
    uint64_t fissions = state->total_fissions - previous->total_fissions;
    uint64_t waste = state->total_waste - previous->total_waste;
    uint64_t produced = state->total_energy_produced - previous->total_energy_produced;
    uint64_t consumed = state->total_energy_consumed - previous->total_energy_consumed;
    uint64_t absorbed = state->total_energy_absorbed - previous->total_energy_absorbed;

    printf("\n%sSECOND %02d%s  atoms %d  stored energy %" PRId64 "  inhibitor %s\n",
           COLOR_BLUE, elapsed, COLOR_RESET, state->active_atoms, state->available_energy,
           state->inhibitor_enabled ? "ON" : "OFF");
    printf("  last second  activations %-4" PRIu64 " fissions %-4" PRIu64
           " energy +%-7" PRIu64 " consumed %-5" PRIu64 " waste %-4" PRIu64,
           activations, fissions, produced, consumed, waste);
    if (state->inhibitor_enabled)
        printf(" absorbed %-6" PRIu64, absorbed);
    printf("\n");
    printf("  totals       activations %-4" PRIu64 " fissions %-4" PRIu64
           " energy %-8" PRIu64 " consumed %-5" PRIu64 " waste %-4" PRIu64 "\n",
           state->total_activations, state->total_fissions, state->total_energy_produced,
           state->total_energy_consumed, state->total_waste);
    if (state->inhibitor_enabled)
        printf("  balance      blocked %d%%  absorbed %d%%  %s\n",
               state->inhibitor_block_percent, state->inhibitor_absorb_percent,
               state->inhibitor_action);
    fflush(stdout);
}

static void write_dashboard_state(const struct shared_state *state,
                                  const struct shared_state *previous, int elapsed)
{
    const char *temporary_path = "runtime/state.json.tmp";
    const char *final_path = "runtime/state.json";
    FILE *file;
    const char *status_name;

    status_name = state->termination_reason == TERMINATION_NONE
                      ? (state->started ? "running" : "ready")
                      : termination_reason_name(state->termination_reason);

    if (mkdir("runtime", 0755) == -1 && errno != EEXIST)
        goto write_error;
    file = fopen(temporary_path, "w");
    if (file == NULL)
        goto write_error;
    fprintf(file,
            "{\n"
            "  \"status\": \"%s\",\n"
            "  \"elapsedSeconds\": %d,\n"
            "  \"activeAtoms\": %d,\n"
            "  \"availableEnergy\": %" PRId64 ",\n"
            "  \"inhibitor\": {\"enabled\": %s, \"blockPercent\": %d, "
            "\"absorbPercent\": %d, \"adjustments\": %" PRIu64 "},\n"
            "  \"lastSecond\": {\"activations\": %" PRIu64 ", \"fissions\": %" PRIu64
            ", \"waste\": %" PRIu64 ", \"produced\": %" PRIu64
            ", \"consumed\": %" PRIu64 ", \"absorbed\": %" PRIu64 "},\n"
            "  \"totals\": {\"atoms\": %" PRIu64 ", \"activations\": %" PRIu64
            ", \"fissions\": %" PRIu64 ", \"waste\": %" PRIu64
            ", \"produced\": %" PRIu64 ", \"consumed\": %" PRIu64
            ", \"absorbed\": %" PRIu64 ", \"blocked\": %" PRIu64 "}\n"
            "}\n",
            status_name, elapsed, state->active_atoms,
            state->available_energy, state->inhibitor_enabled ? "true" : "false",
            state->inhibitor_block_percent, state->inhibitor_absorb_percent,
            state->inhibitor_adjustments,
            state->total_activations - previous->total_activations,
            state->total_fissions - previous->total_fissions,
            state->total_waste - previous->total_waste,
            state->total_energy_produced - previous->total_energy_produced,
            state->total_energy_consumed - previous->total_energy_consumed,
            state->total_energy_absorbed - previous->total_energy_absorbed,
            state->total_atoms_created, state->total_activations, state->total_fissions,
            state->total_waste, state->total_energy_produced, state->total_energy_consumed,
            state->total_energy_absorbed, state->total_fissions_blocked);
    if (fclose(file) == EOF || rename(temporary_path, final_path) == -1)
        goto write_error;
    return;

write_error:
    if (!dashboard_warning_printed) {
        fprintf(stderr, "Dashboard snapshot warning: %s\n", strerror(errno));
        dashboard_warning_printed = 1;
    }
}

static int copy_state(struct ipc_context *ipc, struct shared_state *destination)
{
    if (lock_state(ipc->semaphore_id) == -1)
        return -1;
    memcpy(destination, ipc->state, sizeof(*destination));
    return unlock_state(ipc->semaphore_id);
}

static int consume_and_evaluate(struct ipc_context *ipc, const struct simulation_config *config)
{
    int reason = TERMINATION_NONE;

    if (lock_state(ipc->semaphore_id) == -1)
        return TERMINATION_MELTDOWN;
    if (ipc->state->termination_reason != TERMINATION_NONE) {
        reason = ipc->state->termination_reason;
    } else if (ipc->state->available_energy < config->energy_demand) {
        reason = TERMINATION_BLACKOUT;
    } else {
        ipc->state->available_energy -= config->energy_demand;
        ipc->state->total_energy_consumed += (uint64_t)config->energy_demand;
        if (ipc->state->available_energy > config->energy_explode_threshold)
            reason = TERMINATION_EXPLODE;
    }
    if (reason != TERMINATION_NONE) {
        ipc->state->termination_reason = reason;
        ipc->state->running = 0;
    }
    (void)unlock_state(ipc->semaphore_id);
    return reason;
}

static void set_termination(struct ipc_context *ipc, int reason)
{
    if (lock_state(ipc->semaphore_id) == -1)
        return;
    if (ipc->state->termination_reason == TERMINATION_NONE)
        ipc->state->termination_reason = reason;
    ipc->state->running = 0;
    (void)unlock_state(ipc->semaphore_id);
}

static void stop_processes(struct ipc_context *ipc, struct child_processes *children)
{
    pid_t atom_pids[MAX_ATOMS];
    int atom_count = snapshot_atom_pids(ipc, atom_pids, MAX_ATOMS);
    int index;

    /* Workers may still be blocked on the startup gate after an early stop. */
    (void)semaphore_change(ipc->semaphore_id, START_SEM, (short)children->count);
    if (ipc->message_queue_id != -1) {
        (void)msgctl(ipc->message_queue_id, IPC_RMID, NULL);
        ipc->message_queue_id = -1;
    }
    for (index = 0; index < atom_count; index++)
        (void)kill(atom_pids[index], SIGTERM);
    if (children->activator > 1)
        (void)kill(children->activator, SIGTERM);
    if (children->feeder > 1)
        (void)kill(children->feeder, SIGTERM);
    if (children->inhibitor > 1)
        (void)kill(children->inhibitor, SIGTERM);

    for (index = 0; index < children->count; index++) {
        int status;
        while (waitpid(children->direct_children[index], &status, 0) == -1 && errno == EINTR)
            ;
    }
}

static int run_simulation(struct ipc_context *ipc, struct child_processes *children,
                          const struct simulation_config *config)
{
    struct shared_state previous;
    struct shared_state current;
    int elapsed;

    memset(&previous, 0, sizeof(previous));
    memset(&current, 0, sizeof(current));
    if (copy_state(ipc, &previous) == -1)
        return TERMINATION_MELTDOWN;
    printf("\n%sSimulation started%s (%d seconds).\n", COLOR_GREEN, COLOR_RESET,
           config->duration_seconds);

    for (elapsed = 1; elapsed <= config->duration_seconds; elapsed++) {
        if (sleep_nanoseconds(1000000000L) == -1) {
            report_meltdown(ipc, errno);
            break;
        }
        dashboard_elapsed_seconds = elapsed;
        if (stop_requested) {
            set_termination(ipc, TERMINATION_MANUAL);
            break;
        }
        if (controller_failed(children)) {
            report_meltdown(ipc, ECHILD);
            break;
        }
        if (consume_and_evaluate(ipc, config) != TERMINATION_NONE) {
            (void)copy_state(ipc, &current);
            print_tick(&current, &previous, elapsed);
            dashboard_previous_for_final = previous;
            dashboard_has_previous = 1;
            write_dashboard_state(&current, &previous, elapsed);
            break;
        }
        if (copy_state(ipc, &current) == -1) {
            report_meltdown(ipc, errno);
            break;
        }
        print_tick(&current, &previous, elapsed);
        dashboard_previous_for_final = previous;
        dashboard_has_previous = 1;
        write_dashboard_state(&current, &previous, elapsed);
        previous = current;
    }

    if (copy_state(ipc, &current) == 0 && current.termination_reason == TERMINATION_NONE)
        set_termination(ipc, TERMINATION_TIMEOUT);
    (void)copy_state(ipc, &current);
    return current.termination_reason;
}

int main(int argc, char *argv[])
{
    struct simulation_config config;
    struct ipc_context ipc;
    struct child_processes children;
    struct sigaction action;
    struct shared_state final_state;
    char config_error[256];
    bool auto_start = false;
    bool auto_inhibitor = false;
    int expected_ready;
    int reason = TERMINATION_MELTDOWN;
    int index;

    memset(&final_state, 0, sizeof(final_state));

    if (argc > 1 && strcmp(argv[1], "--cleanup") == 0) {
        remove_ipc_resources();
        printf("Simulation IPC resources removed.\n");
        return EXIT_SUCCESS;
    }
    for (index = 1; index < argc; index++) {
        if (strcmp(argv[index], "--auto") == 0)
            auto_start = true;
        else if (strcmp(argv[index], "--inhibitor") == 0)
            auto_inhibitor = true;
        else {
            fprintf(stderr, "Usage: %s [--auto] [--inhibitor] | --cleanup\n", argv[0]);
            return EXIT_FAILURE;
        }
    }
    if (load_config(&config, config_error, sizeof(config_error)) == -1) {
        fprintf(stderr, "Configuration error: %s\n", config_error);
        return EXIT_FAILURE;
    }
    if (prepare_clean_ipc() == -1 || create_ipc(&ipc) == -1) {
        perror("Cannot create IPC resources");
        return EXIT_FAILURE;
    }

    memset(&children, 0, sizeof(children));
    children.capacity = config.initial_atoms + 3;
    children.direct_children = calloc((size_t)children.capacity, sizeof(pid_t));
    if (children.direct_children == NULL) {
        perror("calloc");
        detach_ipc(&ipc);
        remove_ipc_resources();
        return EXIT_FAILURE;
    }
    memset(&action, 0, sizeof(action));
    action.sa_handler = handle_signal;
    sigemptyset(&action.sa_mask);
    (void)sigaction(SIGINT, &action, NULL);
    (void)sigaction(SIGTERM, &action, NULL);
    setvbuf(stdout, NULL, _IONBF, 0);
    seed_random();

    {
        char *activator_args[] = {"./attivatore", NULL};
        char *feeder_args[] = {"./alimentazione", NULL};
        char *inhibitor_args[] = {"./inibitore", NULL};
        children.activator = spawn_program(&children, activator_args[0], activator_args);
        children.feeder = spawn_program(&children, feeder_args[0], feeder_args);
        children.inhibitor = spawn_program(&children, inhibitor_args[0], inhibitor_args);
    }
    if (children.activator == -1 || children.feeder == -1 || children.inhibitor == -1) {
        report_meltdown(&ipc, errno);
        goto shutdown;
    }
    for (index = 0; index < config.initial_atoms; index++) {
        if (spawn_atom(&children, choose_atomic_number(config.max_atomic_number)) == -1) {
            report_meltdown(&ipc, errno);
            goto shutdown;
        }
    }

    expected_ready = config.initial_atoms + 3;
    if (wait_for_ready_processes(ipc.semaphore_id, expected_ready) == -1) {
        report_meltdown(&ipc, errno);
        goto shutdown;
    }
    printf("All %d worker processes are initialized.\n", expected_ready);
    (void)copy_state(&ipc, &final_state);
    write_dashboard_state(&final_state, &final_state, 0);

    if (auto_start) {
        ipc.state->inhibitor_enabled = auto_inhibitor ? 1 : 0;
    } else {
        printf("Run ./console in another terminal to configure and start the simulation.\n");
        if (wait_for_console(ipc.semaphore_id) == -1) {
            set_termination(&ipc, TERMINATION_MANUAL);
            goto shutdown;
        }
        if (lock_state(ipc.semaphore_id) == -1) {
            report_meltdown(&ipc, errno);
            goto shutdown;
        }
        reason = ipc.state->termination_reason;
        (void)unlock_state(ipc.semaphore_id);
        if (reason != TERMINATION_NONE)
            goto shutdown;
    }

    if (lock_state(ipc.semaphore_id) == -1) {
        report_meltdown(&ipc, errno);
        goto shutdown;
    }
    ipc.state->started = 1;
    ipc.state->running = 1;
    (void)unlock_state(ipc.semaphore_id);
    if (semaphore_change(ipc.semaphore_id, START_SEM, (short)expected_ready) == -1) {
        report_meltdown(&ipc, errno);
        goto shutdown;
    }
    reason = run_simulation(&ipc, &children, &config);

shutdown:
    set_termination(&ipc, reason == TERMINATION_NONE ? TERMINATION_MELTDOWN : reason);
    (void)copy_state(&ipc, &final_state);
    write_dashboard_state(&final_state,
                          dashboard_has_previous ? &dashboard_previous_for_final : &final_state,
                          dashboard_elapsed_seconds);
    stop_processes(&ipc, &children);
    if (final_state.console_pid > 1)
        (void)kill(final_state.console_pid, SIGUSR1);

    printf("\n%sSimulation ended: %s%s\n", COLOR_RED,
           termination_reason_name(final_state.termination_reason), COLOR_RESET);
    printf("Final totals: atoms=%" PRIu64 ", activations=%" PRIu64 ", fissions=%" PRIu64
           ", waste=%" PRIu64 ", produced=%" PRIu64 ", consumed=%" PRIu64
           ", absorbed=%" PRIu64 "\n",
           final_state.total_atoms_created, final_state.total_activations,
           final_state.total_fissions, final_state.total_waste,
           final_state.total_energy_produced, final_state.total_energy_consumed,
           final_state.total_energy_absorbed);
    if (final_state.termination_reason == TERMINATION_MELTDOWN && final_state.meltdown_errno != 0)
        printf("Meltdown cause: %s\n", strerror(final_state.meltdown_errno));

    detach_ipc(&ipc);
    remove_ipc_resources();
    free(children.direct_children);
    return final_state.termination_reason == TERMINATION_MELTDOWN ? EXIT_FAILURE : EXIT_SUCCESS;
}
