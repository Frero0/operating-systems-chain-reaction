#include "file.h"

#include <ctype.h>
#include <sys/select.h>

static volatile sig_atomic_t simulation_finished = 0;

static void handle_finished(int signal_number)
{
    (void)signal_number;
    simulation_finished = 1;
}

static int ask_yes_no(const char *question)
{
    char answer[32];

    for (;;) {
        printf("%s [y/n] ", question);
        fflush(stdout);
        if (fgets(answer, sizeof(answer), stdin) == NULL)
            return 0;
        if (tolower((unsigned char)answer[0]) == 'y')
            return 1;
        if (tolower((unsigned char)answer[0]) == 'n')
            return 0;
        printf("Please enter y or n.\n");
    }
}

static void set_inhibitor(struct ipc_context *ipc, int enabled)
{
    if (lock_state(ipc->semaphore_id) == -1)
        return;
    ipc->state->inhibitor_enabled = enabled;
    (void)unlock_state(ipc->semaphore_id);
    printf("Inhibitor %s.\n", enabled ? "enabled" : "disabled");
}

static void print_status(struct ipc_context *ipc)
{
    if (lock_state(ipc->semaphore_id) == -1)
        return;
    printf("Status: atoms=%d, energy=%" PRId64 ", inhibitor=%s, fissions=%" PRIu64 "\n",
           ipc->state->active_atoms, ipc->state->available_energy,
           ipc->state->inhibitor_enabled ? "on" : "off", ipc->state->total_fissions);
    (void)unlock_state(ipc->semaphore_id);
}

static void request_manual_stop(struct ipc_context *ipc)
{
    pid_t master_pid;

    if (lock_state(ipc->semaphore_id) == -1)
        return;
    if (ipc->state->termination_reason == TERMINATION_NONE)
        ipc->state->termination_reason = TERMINATION_MANUAL;
    ipc->state->running = 0;
    master_pid = ipc->state->master_pid;
    (void)unlock_state(ipc->semaphore_id);
    if (master_pid > 1)
        (void)kill(master_pid, SIGINT);
}

int main(void)
{
    struct ipc_context ipc;
    struct sigaction action;
    char command[64];
    int input_closed = 0;
    int should_start;

    if (attach_ipc(&ipc, 0) == -1) {
        fprintf(stderr, "No simulation is waiting. Start ./master first.\n");
        return EXIT_FAILURE;
    }
    memset(&action, 0, sizeof(action));
    action.sa_handler = handle_finished;
    sigemptyset(&action.sa_mask);
    (void)sigaction(SIGUSR1, &action, NULL);
    setvbuf(stdout, NULL, _IONBF, 0);

    if (lock_state(ipc.semaphore_id) == -1) {
        detach_ipc(&ipc);
        return EXIT_FAILURE;
    }
    ipc.state->console_pid = getpid();
    printf("Connected to master PID %d.\n", ipc.state->master_pid);
    (void)unlock_state(ipc.semaphore_id);

    should_start = ask_yes_no("Start the chain-reaction simulation?");
    if (should_start)
        set_inhibitor(&ipc, ask_yes_no("Enable the inhibitor at startup?"));
    else
        request_manual_stop(&ipc);

    if (semaphore_change(ipc.semaphore_id, CONSOLE_SEM, 1) == -1) {
        detach_ipc(&ipc);
        return EXIT_FAILURE;
    }
    if (!should_start) {
        while (!simulation_finished)
            (void)sleep_nanoseconds(100000000L);
        detach_ipc(&ipc);
        return EXIT_SUCCESS;
    }

    printf("Commands: on, off, status, quit.\n> ");
    while (!simulation_finished) {
        fd_set read_set;
        struct timeval timeout;
        int selected;

        if (input_closed) {
            (void)sleep_nanoseconds(100000000L);
            continue;
        }
        FD_ZERO(&read_set);
        FD_SET(STDIN_FILENO, &read_set);
        timeout.tv_sec = 0;
        timeout.tv_usec = 250000;
        selected = select(STDIN_FILENO + 1, &read_set, NULL, NULL, &timeout);
        if (selected == -1) {
            if (errno == EINTR)
                continue;
            perror("select");
            break;
        }
        if (selected == 0)
            continue;
        if (fgets(command, sizeof(command), stdin) == NULL) {
            input_closed = 1;
            continue;
        }
        command[strcspn(command, "\r\n")] = '\0';
        if (strcmp(command, "on") == 0)
            set_inhibitor(&ipc, 1);
        else if (strcmp(command, "off") == 0)
            set_inhibitor(&ipc, 0);
        else if (strcmp(command, "status") == 0)
            print_status(&ipc);
        else if (strcmp(command, "quit") == 0) {
            request_manual_stop(&ipc);
            input_closed = 1;
            continue;
        } else if (command[0] != '\0') {
            printf("Unknown command. Use on, off, status, or quit.\n");
        }
        if (!simulation_finished)
            printf("> ");
    }

    printf("\nConsole disconnected: the simulation has ended.\n");
    detach_ipc(&ipc);
    return EXIT_SUCCESS;
}
