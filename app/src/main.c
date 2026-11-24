/*
 * Lecture 3 - Homework Starter Code
 *
 * GOAL: Convert a polling loop to an event-driven workqueue architecture.
 *
 * The starter code works but is INEFFICIENT.
 * polling_thread wakes every 10ms to check a flag.
 * sensor_sim fires every 100ms - that's 10 wasted wake-ups per event.
 *
 *
 * ================================================================
 * TASKS
 * ================================================================
 *
 * TASK 1 (starter - already works, just run it):
 *   Run the starter. Count wake-ups vs real events in the log.
 *   Expected: ~10 wake-ups per sensor event. Confirm this.
 *
 * TASK 2 (implement):
 *   Replace polling_thread with a k_work handler.
 *   sensor_sim should call k_work_submit() instead of setting a flag.
 *   The handler should do what polling_thread currently does.
 *
 *   Steps:
 *   - Define a work item with K_WORK_DEFINE
 *   - Write the handler function
 *   - In sensor_sim: call k_work_submit() (remove k_sem_give + flag)
 *   - Remove the polling_thread entirely
 *
 * TASK 3 (verify):
 *   Add k_uptime_get_32() to your handler's LOG_INF.
 *   Confirm handler runs only when sensor_sim fires (every ~100ms).
 *   No unnecessary wake-ups.
 *
 * BONUS (debounce):
 *   Change sensor_sim to fire 5 events within 20ms (not 1 per 100ms).
 *   Use k_work_reschedule with 30ms delay so only ONE handler
 *   call occurs after the burst - not 5.
 *   Log the reschedule timestamps to confirm the burst collapses.
 *
 * ================================================================
 */

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <stdbool.h>

LOG_MODULE_REGISTER(homework, LOG_LEVEL_DBG);

#define STACK_SIZE    1024
#define SENSOR_MS     100    /* sensor fires every 100ms */
#define POLL_MS       10     /* polling consumer checks every 10ms */
#define EVENT_COUNT   10     /* total sensor events to produce */

#define BURST_COUNT   5     /* number of rapid events in a burst */
#define BURST_MS      20    /* duration of the burst in ms */
#define DEBOUNCE_MS   30    /* debounce delay for work reschedule */


/* ================================================================
 * STARTER CODE -- inefficient polling version
 * Run this first, then replace with workqueue in Task 2.
 * ================================================================ */

/*
 * Polling baseline measured on qemu_cortex_m3:
 * QEMU's 10 ms clock resolution causes sleep rounding
 *
 * Sensor events:       10
 * Processed events:    10
 * Total wake-ups:      55
 * Wasted wake-ups:     45 (81%)
 *
 * Each processed event required one useful wake-up:
 *     wasted = total_wakeups - total_processed
 *            = 55 - 10
 *            = 45
 *
 * The workqueue implementation removes this periodic polling. Its
 * handler runs only when a real sensor event submits or reschedules work.
 */

/* Statistics */
static int total_events;
static int total_wakeups;
static int total_processed;
static uint32_t last_sensor_tick;
static int last_sensor_event;
K_SEM_DEFINE(debounce_done, 0, 1);
 /* ================================================================*/
 /* TASKS Replace polling_thread with a k_work handler */
 /* ================================================================*/

//  static void sensor_work_handler(struct k_work *work)
// {
//     total_processed++;
//     LOG_INF("[CONSUMER] processed event %d  wakeups_so_far=%d  tick=%u",
//             total_processed, k_uptime_get_32(), k_thread_name_get(k_current_get()));
// }

// // Define the work item for the sensor
// K_WORK_DEFINE(sensor_work, sensor_work_handler);

 /* ================================================================*/
 /* Bonus debounce five events within 20 ms using k_work_reschedule*/
 /* ================================================================*/
static void debounce_work_handler(struct k_work *work)
{
    uint32_t handler_tick = k_uptime_get_32();
    ARG_UNUSED(work);
    total_processed++;

    LOG_INF("[Debounced-Handler] event=%d processed=%d wakeups=%d "
            "sensor_tick=%u handler_tick=%u delay=%u",
            last_sensor_event, total_processed, total_wakeups,
            last_sensor_tick, handler_tick, handler_tick - last_sensor_tick);

    if (total_processed == EVENT_COUNT) {
        k_sem_give(&debounce_done);
    }
}

// Define the work item for the debounce work
K_WORK_DELAYABLE_DEFINE(debounce_work, debounce_work_handler);

/* ------------------------------------------------------------------ */
/*  sensor_sim - fires EVENT_COUNT events, 100ms apart               */
/* ------------------------------------------------------------------ */

static void sensor_sim_fn(void *p1, void *p2, void *p3)
{
    for (int i = 0; i < EVENT_COUNT; i++) {
        /*
         * BONUS: Replace the single k_msleep(SENSOR_MS) above with
         * a burst of 5 rapid events, then use k_work_reschedule in
         * the handler to collapse them to one execution.
         */
        for (int j = 0; j < BURST_COUNT; j++) {
            total_events++;
            last_sensor_tick = k_uptime_get_32();
	    last_sensor_event = total_events;

            LOG_INF("[SENSOR] burst=%d event=%d total=%d tick=%u"
                " -> rescheduling (+%dms)",
                i + 1,
                j + 1,
                last_sensor_event,
                last_sensor_tick,
                DEBOUNCE_MS);
            k_work_reschedule(&debounce_work, K_MSEC(DEBOUNCE_MS));
            k_msleep(BURST_MS / BURST_COUNT);
        }
        if (i + 1 < EVENT_COUNT) {
            k_msleep(SENSOR_MS);
        }
    }

    LOG_INF("[SENSOR] Burst finished. Waiting for handler to fire...");
}

/* ------------------------------------------------------------------ */
/*  polling_thread - checks flag every 10ms                          */
/*                                                                     */
/*  TASK 2: Replace this entire function + thread with a k_work       */
/*  handler. The handler body is the same as what's inside the        */
/*  if (sensor_flag) block below.                                      */
/* ------------------------------------------------------------------ */

/* ------------------------------------------------------------------ */
/*  Threads                                                             */
/*                                                                     */
/*  TASK 2: Remove the polling_thread define. Add a K_WORK_DEFINE     */
/*  for your handler here instead.                                     */
/* ------------------------------------------------------------------ */

K_THREAD_DEFINE(sensor_thread,  STACK_SIZE, sensor_sim_fn, NULL, NULL, NULL, 5, 0, 0);

/* ================================================================
 * TASK 2 PLACEHOLDER - implement your solution here
 *
 * Uncomment and fill in:
 *
 * static void sensor_handler(struct k_work *work)
 * {
 *     ARG_UNUSED(work);
 *     total_processed++;
 *     LOG_INF("[HANDLER] processed event %d  tick=%u",
 *             total_processed, k_uptime_get_32());
 * }
 *
 * K_WORK_DEFINE(sensor_work, sensor_handler);
 *
 * BONUS PLACEHOLDER - for debounce:
 *
 * K_WORK_DELAYABLE_DEFINE(debounce_work, sensor_handler);
 * In sensor_sim: k_work_reschedule(&debounce_work, K_MSEC(30));
 * ================================================================ */

int main(void)
{
    LOG_INF("=== L3 Homework: Bonus ===");
    k_sem_take(&debounce_done, K_FOREVER);
    LOG_INF("[SUMMARY] Produced: %d | Processed: %d | Wasted Wake-ups: 0",
            total_events, total_processed);

    return 0;
}
