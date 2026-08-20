#include "file.h"

#include <limits.h>

static volatile sig_atomic_t stop_requested = 0;

static void handle_signal(int signal_number)
{
    (void)signal_number;
    stop_requested = 1;
}

static int parse_atomic_number(const char *text, int maximum)
{
    char *end = NULL;
    long value;

    errno = 0;
    value = strtol(text, &end, 10);
    if (errno != 0 || end == text || *end != '\0' || value < 1 || value > maximum || value > INT_MAX)
        return -1;
    return (int)value;
}

static int exact_read(int descriptor, void *buffer, size_t size)
{
    size_t offset = 0;
    while (offset < size) {
        ssize_t count = read(descriptor, (char *)buffer + offset, size - offset);
        if (count == 0)
            return -1;
        if (count == -1) {
            if (errno == EINTR)
                continue;
            return -1;
        }
        offset += (size_t)count;
    }
    return 0;
}

static int exact_write(int descriptor, const void *buffer, size_t size)
{
    size_t offset = 0;
    while (offset < size) {
        ssize_t count = write(descriptor, (const char *)buffer + offset, size - offset);
        if (count == -1) {
            if (errno == EINTR)
                continue;
            return -1;
        }
        offset += (size_t)count;
    }
    return 0;
}

static int simulation_is_running(struct ipc_context *ipc)
{
    int running;
    if (lock_state(ipc->semaphore_id) == -1)
        return 0;
    running = ipc->state->running;
    (void)unlock_state(ipc->semaphore_id);
    return running;
}

static int fission_is_blocked(struct ipc_context *ipc, int *absorb_percent)
{
    int blocked = 0;
    int inhibitor_enabled;
    int block_percent;

    if (lock_state(ipc->semaphore_id) == -1)
        return 1;
    inhibitor_enabled = ipc->state->inhibitor_enabled;
    block_percent = ipc->state->inhibitor_block_percent;
    *absorb_percent = inhibitor_enabled ? ipc->state->inhibitor_absorb_percent : 0;
    if (inhibitor_enabled && random_between(1, 100) <= block_percent) {
        ipc->state->total_fissions_blocked++;
        blocked = 1;
    }
    (void)unlock_state(ipc->semaphore_id);
    return blocked;
}

static void become_waste(struct ipc_context *ipc)
{
    if (lock_state(ipc->semaphore_id) == 0) {
        ipc->state->total_waste++;
        (void)unlock_state(ipc->semaphore_id);
    }
    unregister_atom(ipc, getpid());
}

static int record_fission(struct ipc_context *ipc, int first, int second, int absorb_percent)
{
    int raw_energy = first * second - (first > second ? first : second);
    uint64_t absorbed = 0;
    int64_t delivered = inhibited_energy(raw_energy, absorb_percent, &absorbed);

    if (lock_state(ipc->semaphore_id) == -1)
        return -1;
    ipc->state->total_fissions++;
    ipc->state->total_energy_produced += (uint64_t)raw_energy;
    ipc->state->total_energy_absorbed += absorbed;
    ipc->state->available_energy += delivered;
    return unlock_state(ipc->semaphore_id);
}

static int split_atom(struct ipc_context *ipc, int *atomic_number)
{
    int pipe_descriptors[2];
    int first = random_between(1, *atomic_number - 1);
    int second = *atomic_number - first;
    int absorb_percent = 0;
    pid_t child;

    if (fission_is_blocked(ipc, &absorb_percent))
        return 0;
    if (pipe(pipe_descriptors) == -1) {
        report_meltdown(ipc, errno);
        return -1;
    }
    child = fork();
    if (child == -1) {
        int saved_errno = errno;
        close(pipe_descriptors[0]);
        close(pipe_descriptors[1]);
        report_meltdown(ipc, saved_errno);
        return -1;
    }
    if (child == 0) {
        int assigned_number;
        int read_error;
        close(pipe_descriptors[1]);
        errno = 0;
        if (exact_read(pipe_descriptors[0], &assigned_number, sizeof(assigned_number)) == -1) {
            read_error = errno;
            close(pipe_descriptors[0]);
            report_meltdown(ipc, read_error == 0 ? EPIPE : read_error);
            _exit(EXIT_FAILURE);
        }
        close(pipe_descriptors[0]);
        *atomic_number = assigned_number;
        stop_requested = 0;
        seed_random();
        if (register_atom(ipc, getpid()) == -1) {
            report_meltdown(ipc, errno);
            _exit(EXIT_FAILURE);
        }
        return 1;
    }

    close(pipe_descriptors[0]);
    if (exact_write(pipe_descriptors[1], &second, sizeof(second)) == -1) {
        int saved_errno = errno;
        close(pipe_descriptors[1]);
        (void)kill(child, SIGTERM);
        report_meltdown(ipc, saved_errno);
        return -1;
    }
    close(pipe_descriptors[1]);
    *atomic_number = first;
    if (record_fission(ipc, first, second, absorb_percent) == -1) {
        report_meltdown(ipc, errno);
        return -1;
    }
    return 0;
}

int main(int argc, char *argv[])
{
    struct simulation_config config;
    struct ipc_context ipc;
    struct sigaction action;
    struct activation_message message;
    char config_error[256];
    int atomic_number;
    int initially_started;

    if (argc != 2) {
        fprintf(stderr, "Usage: %s ATOMIC_NUMBER\n", argv[0]);
        return EXIT_FAILURE;
    }
    if (load_config(&config, config_error, sizeof(config_error)) == -1) {
        fprintf(stderr, "Atom configuration error: %s\n", config_error);
        return EXIT_FAILURE;
    }
    atomic_number = parse_atomic_number(argv[1], config.max_atomic_number);
    if (atomic_number == -1) {
        fprintf(stderr, "Invalid atomic number: %s\n", argv[1]);
        return EXIT_FAILURE;
    }
    if (attach_ipc(&ipc, 1) == -1) {
        perror("Atom cannot attach to IPC resources");
        return EXIT_FAILURE;
    }

    memset(&action, 0, sizeof(action));
    action.sa_handler = handle_signal;
    sigemptyset(&action.sa_mask);
    (void)sigaction(SIGINT, &action, NULL);
    (void)sigaction(SIGTERM, &action, NULL);
    (void)signal(SIGCHLD, SIG_IGN);
    seed_random();

    if (register_atom(&ipc, getpid()) == -1) {
        report_meltdown(&ipc, errno);
        detach_ipc(&ipc);
        return EXIT_FAILURE;
    }
    if (lock_state(ipc.semaphore_id) == -1) {
        unregister_atom(&ipc, getpid());
        detach_ipc(&ipc);
        return EXIT_FAILURE;
    }
    initially_started = ipc.state->started;
    (void)unlock_state(ipc.semaphore_id);
    if (!initially_started) {
        if (semaphore_change(ipc.semaphore_id, READY_SEM, 1) == -1 ||
            semaphore_change(ipc.semaphore_id, START_SEM, -1) == -1) {
            unregister_atom(&ipc, getpid());
            detach_ipc(&ipc);
            return EXIT_FAILURE;
        }
    }

    while (!stop_requested && simulation_is_running(&ipc)) {
        ssize_t result = msgrcv(ipc.message_queue_id, &message,
                                sizeof(message) - sizeof(message.mtype), (long)getpid(), 0);
        if (result == -1) {
            if (errno == EINTR)
                continue;
            if (errno == EIDRM || errno == EINVAL)
                break;
            report_meltdown(&ipc, errno);
            break;
        }
        if (atomic_number <= config.min_atomic_number) {
            become_waste(&ipc);
            detach_ipc(&ipc);
            return EXIT_SUCCESS;
        }
        if (split_atom(&ipc, &atomic_number) == -1)
            break;
    }

    unregister_atom(&ipc, getpid());
    detach_ipc(&ipc);
    return EXIT_SUCCESS;
}
