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

static void rebalance(struct ipc_context *ipc, const struct simulation_config *config)
{
    int block_percent;
    int absorb_percent;
    int64_t energy;
    int enabled;

    if (lock_state(ipc->semaphore_id) == -1)
        return;
    enabled = ipc->state->inhibitor_enabled;
    energy = ipc->state->available_energy;
    if (!enabled) {
        block_percent = 0;
        absorb_percent = 0;
    } else if (energy >= ((int64_t)config->energy_explode_threshold * 3) / 4) {
        block_percent = 75;
        absorb_percent = 70;
    } else if (energy >= config->energy_explode_threshold / 2) {
        block_percent = 55;
        absorb_percent = 55;
    } else if (energy >= config->energy_explode_threshold / 4) {
        block_percent = 35;
        absorb_percent = 40;
    } else {
        block_percent = 10;
        absorb_percent = 20;
    }

    if (block_percent != ipc->state->inhibitor_block_percent ||
        absorb_percent != ipc->state->inhibitor_absorb_percent) {
        ipc->state->inhibitor_block_percent = block_percent;
        ipc->state->inhibitor_absorb_percent = absorb_percent;
        ipc->state->inhibitor_adjustments++;
        if (enabled) {
            snprintf(ipc->state->inhibitor_action, ACTION_TEXT_MAX,
                     "balance #%" PRIu64 ": block %d%%, absorb %d%% at energy %" PRId64,
                     ipc->state->inhibitor_adjustments, block_percent, absorb_percent, energy);
        } else {
            snprintf(ipc->state->inhibitor_action, ACTION_TEXT_MAX, "Inhibitor disabled");
        }
    }
    (void)unlock_state(ipc->semaphore_id);
}

int main(void)
{
    struct simulation_config config;
    struct ipc_context ipc;
    struct sigaction action;
    char config_error[256];

    if (load_config(&config, config_error, sizeof(config_error)) == -1) {
        fprintf(stderr, "Inhibitor configuration error: %s\n", config_error);
        return EXIT_FAILURE;
    }
    if (attach_ipc(&ipc, 0) == -1) {
        perror("Inhibitor cannot attach to IPC resources");
        return EXIT_FAILURE;
    }
    memset(&action, 0, sizeof(action));
    action.sa_handler = handle_signal;
    sigemptyset(&action.sa_mask);
    (void)sigaction(SIGINT, &action, NULL);
    (void)sigaction(SIGTERM, &action, NULL);

    if (semaphore_change(ipc.semaphore_id, READY_SEM, 1) == -1 ||
        semaphore_change(ipc.semaphore_id, START_SEM, -1) == -1) {
        detach_ipc(&ipc);
        return EXIT_FAILURE;
    }

    while (!stop_requested && is_running(&ipc)) {
        rebalance(&ipc, &config);
        if (sleep_nanoseconds(250000000L) == -1) {
            report_meltdown(&ipc, errno);
            break;
        }
        if (stop_requested)
            break;
    }

    detach_ipc(&ipc);
    return EXIT_SUCCESS;
}
