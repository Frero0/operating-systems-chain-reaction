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

int main(void)
{
    struct simulation_config config;
    struct ipc_context ipc;
    struct sigaction action;
    struct activation_message message;
    pid_t atom_pids[MAX_ATOMS];
    char config_error[256];

    if (load_config(&config, config_error, sizeof(config_error)) == -1) {
        fprintf(stderr, "Activator configuration error: %s\n", config_error);
        return EXIT_FAILURE;
    }
    if (attach_ipc(&ipc, 1) == -1) {
        perror("Activator cannot attach to IPC resources");
        return EXIT_FAILURE;
    }
    memset(&action, 0, sizeof(action));
    action.sa_handler = handle_signal;
    sigemptyset(&action.sa_mask);
    (void)sigaction(SIGINT, &action, NULL);
    (void)sigaction(SIGTERM, &action, NULL);
    seed_random();

    if (semaphore_change(ipc.semaphore_id, READY_SEM, 1) == -1 ||
        semaphore_change(ipc.semaphore_id, START_SEM, -1) == -1) {
        detach_ipc(&ipc);
        return EXIT_FAILURE;
    }

    message.command = 1;
    while (!stop_requested && is_running(&ipc)) {
        int count;
        int activation;

        if (sleep_nanoseconds(config.activator_step_ns) == -1) {
            report_meltdown(&ipc, errno);
            break;
        }
        if (stop_requested || !is_running(&ipc))
            break;
        count = snapshot_atom_pids(&ipc, atom_pids, MAX_ATOMS);
        if (count == -1) {
            report_meltdown(&ipc, errno);
            break;
        }
        for (activation = 0; activation < config.activations_per_step && count > 0; activation++) {
            pid_t target = atom_pids[random_between(0, count - 1)];
            message.mtype = (long)target;
            if (kill(target, 0) == -1)
                continue;
            if (msgsnd(ipc.message_queue_id, &message,
                       sizeof(message) - sizeof(message.mtype), IPC_NOWAIT) == -1) {
                if (errno == EIDRM || errno == EINVAL)
                    break;
                if (errno == EAGAIN)
                    continue;
                report_meltdown(&ipc, errno);
                stop_requested = 1;
                break;
            }
            if (lock_state(ipc.semaphore_id) == 0) {
                ipc.state->total_activations++;
                (void)unlock_state(ipc.semaphore_id);
            }
        }
    }

    detach_ipc(&ipc);
    return EXIT_SUCCESS;
}
