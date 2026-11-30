#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/tracing/tracing.h>

LOG_MODULE_REGISTER(homework, LOG_LEVEL_INF);

#define STACK_SIZE            2048
#define CONTROL_PRIORITY         3
#define MAINTENANCE_PRIORITY     4
#define EVENT_PERIOD_MS        250
#define MAINTENANCE_LOAD_US  45000
#define CONTROL_RESPONSE_GUARANTEE_MS 10U

struct control_event {
    uint32_t seq;
    uint32_t ready_ms;
};

K_MSGQ_DEFINE(control_queue, sizeof(struct control_event), 4, 4);
K_SEM_DEFINE(maintenance_start, 0, 1);

/* ================================================================== */
/*  Timer expiry: creates one control event                           */
/* ================================================================== */

static void event_timer_expiry(struct k_timer *timer)
{
    ARG_UNUSED(timer);

    static uint32_t seq;
    struct control_event event = {
        .seq = seq++,
        .ready_ms = k_uptime_get_32(),
    };

    /* Timer expiry runs in interrupt context, so never wait here. */
    int ret = k_msgq_put(&control_queue, &event, K_NO_WAIT);

    if (ret != 0) {
        return;
    }

    /* Both threads become ready when the timer interrupt returns. */
    k_sem_give(&maintenance_start);

    sys_trace_named_event("control_ready", event.seq, event.ready_ms);
}

K_TIMER_DEFINE(event_timer, event_timer_expiry, NULL);

/* ================================================================== */
/*  Control thread                                                   */
/* ================================================================== */

static void control_fn(void *p1, void *p2, void *p3)
{
    ARG_UNUSED(p1); ARG_UNUSED(p2); ARG_UNUSED(p3);
    uint32_t deadline_misses = 0;

    while (true) {
        struct control_event event;
        int ret = k_msgq_get(&control_queue, &event, K_FOREVER);

        if (ret != 0) {
            LOG_ERR("[CONTROL] receive failed: %d", ret);
            continue;
        }

        /*
         * The 10 ms guarantee is a response-start guarantee:
         * - start: timer expiry, timestamped in event.ready_ms (control_ready)
         * - end:   control_fn receives the dequeued event (control_received)
         *
         * This measures time to start handling the event, not the duration
         * of all control work. Full processing time would need a separate
         * timestamp when that work finishes.
         */
        uint32_t start_latency_ms = k_uptime_get_32() - event.ready_ms;
        sys_trace_named_event("control_received", event.seq, start_latency_ms);

        BUILD_ASSERT(CONTROL_RESPONSE_GUARANTEE_MS == 10U,
                     "control response-time guarantee must be 10 ms");

        /*
         * Start-latency comparison measured on FRDM-MCXN947
         *
         * Both tests used the same workload:
         *   event period       = 250 ms
         *   maintenance load   = 45 ms
         *   response-start deadline = 10 ms
         *
         * BEFORE: original priorities (control=7, maintenance=4)
         *
         *   seq=98:  start_latency=45 ms, deadline_miss_count=99
         *   seq=102: start_latency=45 ms, deadline_miss_count=103
         *
         * Maintenance had the higher priority and ran for 45 ms before
         * control received the event. Therefore, control exceeded its 10 ms
         * response-start deadline. Warning rate limiting hid three repeated
         * messages, but the counter still recorded every miss (99 increased
         * to 103).
         *
         * AFTER: corrected priorities (control=3, maintenance=4)
         *
         *   seq=112: start_latency=0 ms
         *   seq=114: start_latency=0 ms
         *   seq=118: start_latency=0 ms
         *
         * Control now has the higher priority and runs before maintenance.
         * Its measured start latency is 0 ms, within the 10 ms guarantee, and
         * no deadline-miss warnings occur. This does not measure full control
         * processing duration.
         */
        if (start_latency_ms > CONTROL_RESPONSE_GUARANTEE_MS) {
            deadline_misses++;
            LOG_WRN_RATELIMIT(
                "deadline_miss count=%u seq=%u start_latency_ms=%u deadline_miss_count=%u",
                deadline_misses, event.seq, start_latency_ms, deadline_misses);
        } else {
                LOG_INF("[CONTROL] event_received seq=%u start_latency_ms=%u",
                    event.seq, start_latency_ms);
        }
    }
}

/* ================================================================== */
/*  Background maintenance thread                                    */
/* ================================================================== */

static void maintenance_fn(void *p1, void *p2, void *p3)
{
    ARG_UNUSED(p1); ARG_UNUSED(p2); ARG_UNUSED(p3);

    while (true) {
        k_sem_take(&maintenance_start, K_FOREVER);

        /* This work is important, but it has no short deadline. */
        k_busy_wait(MAINTENANCE_LOAD_US);
    }
}

K_THREAD_DEFINE(control, STACK_SIZE, control_fn,
                NULL, NULL, NULL, CONTROL_PRIORITY, 0, 0);

K_THREAD_DEFINE(maintenance, STACK_SIZE, maintenance_fn,
                NULL, NULL, NULL, MAINTENANCE_PRIORITY, 0, 0);

/* Original-priority kernel-shell inspection on the board:
 * - maintenance: priority 4, pending, stack usage 12%
 * - control: priority 7, pending, stack usage 17%
 * - shell_uart: priority 14, queued, stack usage 55%
 * - logging: priority 14, pending, stack usage 64%
 * - idle: priority 15, stack usage 37%
 *
 * Stack headroom is healthy. In the original configuration, the observed
 * 45 ms response-start misses were caused by maintenance_fn's busy wait
 * delaying control from receiving the queued event within 10 ms.
 */

int main(void)
{
    LOG_INF("=== L6 Homework: Runtime Investigation ===");
    LOG_INF("Control work must start within %u ms",
            CONTROL_RESPONSE_GUARANTEE_MS);
    LOG_INF("Inspect, measure, trace, explain, and correct the delay");

    k_timer_start(&event_timer, K_MSEC(500), K_MSEC(EVENT_PERIOD_MS));

    return 0;
}
