#include "file.h"

static volatile sig_atomic_t stop_requested = 0;

static void handle_signal(int signal_number)
{
    (void)signal_number;
    stop_requested = 1;
}

static int is_running(struct ipc_context *ipc)
{
    int running;
    if (lock_state(ipc->semaphore_id) == -1)
        return 0;
    running = ipc->state->running;
    (void)unlock_state(ipc->semaphore_id);
    return running;
}

static int create_atom(struct ipc_context *ipc, int maximum_atomic_number)
{
    pid_t pid = fork();

    if (pid == -1) {
        report_meltdown(ipc, errno);
        return -1;
    }
    if (pid == 0) {
        char number[32];
        char *arguments[] = {"./atomo", number, NULL};
        snprintf(number, sizeof(number), "%d", choose_atomic_number(maximum_atomic_number));
        execv(arguments[0], arguments);
        report_meltdown(ipc, errno);
        _exit(EXIT_FAILURE);
    }
    return 0;
}

int main(void)
{
    struct simulation_config config;
    struct ipc_context ipc;
    struct sigaction action;
    char config_error[256];

    if (load_config(&config, config_error, sizeof(config_error)) == -1) {
        fprintf(stderr, "Feeder configuration error: %s\n", config_error);
        return EXIT_FAILURE;
    }
    if (attach_ipc(&ipc, 1) == -1) {
        perror("Feeder cannot attach to IPC resources");
        return EXIT_FAILURE;
    }
    memset(&action, 0, sizeof(action));
    action.sa_handler = handle_signal;
    sigemptyset(&action.sa_mask);
    (void)sigaction(SIGINT, &action, NULL);
    (void)sigaction(SIGTERM, &action, NULL);
    (void)signal(SIGCHLD, SIG_IGN);
    seed_random();

    if (semaphore_change(ipc.semaphore_id, READY_SEM, 1) == -1 ||
        semaphore_change(ipc.semaphore_id, START_SEM, -1) == -1) {
        detach_ipc(&ipc);
        return EXIT_FAILURE;
    }

    while (!stop_requested && is_running(&ipc)) {
        int index;
        int available_slots;

        if (sleep_nanoseconds(config.feeder_step_ns) == -1) {
            report_meltdown(&ipc, errno);
            break;
        }
        if (stop_requested || !is_running(&ipc))
            break;
        if (lock_state(ipc.semaphore_id) == -1) {
            report_meltdown(&ipc, errno);
            break;
        }
        available_slots = MAX_ATOMS - ipc.state->active_atoms;
        (void)unlock_state(ipc.semaphore_id);

        for (index = 0; index < config.new_atoms && index < available_slots; index++) {
            if (create_atom(&ipc, config.max_atomic_number) == -1) {
                stop_requested = 1;
                break;
            }
        }
    }

    detach_ipc(&ipc);
    return EXIT_SUCCESS;
}
