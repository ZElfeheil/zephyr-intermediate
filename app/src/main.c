#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/atomic.h>

LOG_MODULE_REGISTER(demo, LOG_LEVEL_DBG);

#define STACK_SIZE 1024
#define PRIO_WORKER 5
#define ITERATIONS 1000U
#define WORKER_COUNT 2U

/* Counter used by the mutex-protected run. */
static uint32_t shared_counter;
K_MUTEX_DEFINE(counter_mutex);
/* Atomic accesses, but deliberately not an atomic read-modify-write. */
static atomic_t unprotected_counter;
/* Define semaphore*/
static K_SEM_DEFINE(workers_done, 0, WORKER_COUNT);
/*Define worker thread stack size*/
K_THREAD_STACK_DEFINE(worker_a_stack, STACK_SIZE);
K_THREAD_STACK_DEFINE(worker_b_stack, STACK_SIZE);

static struct k_thread worker_a;
static struct k_thread worker_b;

void increment_counter(void *p1, void *p2, void *p3)
{
    const char *name = p1;

    for (uint32_t i = 0U; i < ITERATIONS; i++) {
        k_mutex_lock(&counter_mutex, K_FOREVER);
        shared_counter++;
        k_mutex_unlock(&counter_mutex);
    }

    LOG_INF("%s finished", name);
    k_sem_give(&workers_done);
}

static void increment_counter_unprotected(void *p1, void *p2, void *p3)
{
    const char *name = p1;

    ARG_UNUSED(p2);
    ARG_UNUSED(p3);

    for (uint32_t i = 0U; i < ITERATIONS; i++) {
        /*
         * Each load and store is atomic, but the pair is not one operation.
         * Yielding here lets the peer read the same old value before either
         * worker stores, so both store old_value + 1 and one increment is lost.
         */
        atomic_val_t old_value = atomic_get(&unprotected_counter);
        k_yield();
        atomic_set(&unprotected_counter, old_value + 1);
    }

    LOG_INF("%s finished", name);
    k_sem_give(&workers_done);
}

int main(void)
{
    const uint32_t expected = WORKER_COUNT * ITERATIONS;
    uint32_t protected_result;
    uint32_t unprotected_result;

    LOG_INF("=== Mutex-protected counter demo ===");
    LOG_INF("Two priority-%d threads each increment %u times", PRIO_WORKER,
            ITERATIONS);

    k_thread_create(&worker_a, worker_a_stack, STACK_SIZE, increment_counter,
                    "worker A", NULL, NULL, PRIO_WORKER, 0, K_NO_WAIT);
    k_thread_create(&worker_b, worker_b_stack, STACK_SIZE, increment_counter,
                    "worker B", NULL, NULL, PRIO_WORKER, 0, K_NO_WAIT);

    k_sem_take(&workers_done, K_FOREVER);
    k_sem_take(&workers_done, K_FOREVER);
    k_thread_join(&worker_a, K_FOREVER);
    k_thread_join(&worker_b, K_FOREVER);

    protected_result = shared_counter;
    LOG_INF("[protected] expected=%u actual=%u lost_updates=%u",
            expected, protected_result, expected - protected_result);

    atomic_set(&unprotected_counter, 0);
    LOG_INF("Starting unprotected read-yield-write run");

    k_thread_create(&worker_a, worker_a_stack, STACK_SIZE,
                    increment_counter_unprotected, "worker A", NULL, NULL,
                    PRIO_WORKER, 0, K_NO_WAIT);
    k_thread_create(&worker_b, worker_b_stack, STACK_SIZE,
                    increment_counter_unprotected, "worker B", NULL, NULL,
                    PRIO_WORKER, 0, K_NO_WAIT);

    k_sem_take(&workers_done, K_FOREVER);
    k_sem_take(&workers_done, K_FOREVER);
    k_thread_join(&worker_a, K_FOREVER);
    k_thread_join(&worker_b, K_FOREVER);

    unprotected_result = (uint32_t)atomic_get(&unprotected_counter);
    LOG_INF("[unprotected] expected=%u actual=%u lost_updates=%u",
            expected, unprotected_result, expected - unprotected_result);
    LOG_INF("A mutex makes each increment indivisible; separate read/write steps "
            "do not.");

    return 0;
}
