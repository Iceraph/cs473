#include <assert.h>
#include <cache.h>
#include <defs.h>
#include <locks.h>
#include <taskman/taskman.h>

#include <implement_me.h>

/// @brief Maximum number of wait handlers.
#define TASKMAN_NUM_HANDLERS 32

/// @brief Maximum number of scheduled tasks.
#define TASKMAN_NUM_TASKS 128

/// @brief Maximum total stack size.
#define TASKMAN_STACK_SIZE (256 << 10)

#define TASKMAN_LOCK_ID 2

#define TASKMAN_LOCK()             \
    do {                           \
        get_lock(TASKMAN_LOCK_ID); \
    } while (0)

#define TASKMAN_RELEASE()              \
    do {                               \
        release_lock(TASKMAN_LOCK_ID); \
    } while (0)

__global static struct {
    /// @brief Wait handlers.
    struct taskman_handler* handlers[TASKMAN_NUM_HANDLERS];

    /// @brief Number of wait handlers;
    size_t handlers_count;

    /// @brief Stack area. Contains multiple independent stacks.
    uint8_t stack[TASKMAN_STACK_SIZE];

    /// @brief Stack offset (for the next allocation).
    size_t stack_offset;

    /// @brief Scheduled tasks.
    void* tasks[TASKMAN_NUM_TASKS];

    /// @brief Number of tasks scheduled.
    size_t tasks_count;

    /// @brief True if the task manager should stop.
    uint32_t should_stop;
} taskman;

/**
 * @brief Extra information attached to the coroutine used by the task manager.
 *
 */
struct task_data {
    struct {
        /// @brief Handler
        /// @note NULL if waiting on `coro_yield`.
        struct taskman_handler* handler;

        /// @brief Argument to the wait handler
        void* arg;
    } wait;

    /// @brief 1 if running, 0 otherwise.
    int running;
};

void taskman_glinit() {
    taskman.handlers_count = 0;
    taskman.stack_offset = 0;
    taskman.tasks_count = 0;
    taskman.should_stop = 0;
}

void* taskman_spawn(coro_fn_t coro_fn, void* arg, size_t stack_sz) {
    // use die_if_not() statements to handle error conditions (like no memory)
    die_if_not(coro_fn != NULL);
    TASKMAN_LOCK();
    die_if_not(taskman.tasks_count < TASKMAN_NUM_TASKS);

    // (1) allocate stack space for the new task
    void* stack = &taskman.stack[taskman.stack_offset];
    taskman.stack_offset += stack_sz;
    TASKMAN_RELEASE();

    // (2) initialize the coroutine and struct task_data
    coro_init(stack, stack_sz, coro_fn, arg);

    struct task_data* task_data = coro_data(stack);
    task_data->wait.handler = NULL;  // NULL => reprise sans condition (premier tour)
    task_data->wait.arg = NULL;
    task_data->running = 0;

    TASKMAN_LOCK();
    // (3) register the coroutine in the tasks array
    taskman.tasks[taskman.tasks_count] = stack;
    taskman.tasks_count++;
    TASKMAN_RELEASE();

    return stack;
}
    

void taskman_loop() {
    while (!taskman.should_stop) {
        // (a) Call the `loop` functions of all the wait handlers.
        TASKMAN_LOCK();
        for (size_t i = 0; i < taskman.handlers_count; i++) {
            struct taskman_handler* h = taskman.handlers[i];
            //If the handler has a loop function, call it.
            if (h->loop != NULL) {
                h->loop(h);
            }
        }
        TASKMAN_RELEASE();

        // (b) Iterate over all the tasks, and resume them if.
        for (size_t i = 0; i < taskman.tasks_count; i++) {
            TASKMAN_LOCK();
            void* stack = taskman.tasks[i];
            struct task_data* task_data = coro_data(stack);

            if (coro_completed(stack, NULL) || task_data->running) { // allow to skip the task if it is already running by another Core
                TASKMAN_RELEASE(); // otherwise skipped
                continue;
            }
            // The task is not complete.
            
            struct taskman_handler* h = task_data->wait.handler;

            int resume = (h == NULL) || h->can_resume(h, stack, task_data->wait.arg);
            
            //the waiting handler says it can be resumed.
            if (resume) {
                task_data->running = 1;
                TASKMAN_RELEASE();
                coro_resume(stack);
                task_data->running = 0; // A lock isn't really needed, in worst case it will write 0 twice
            }
            else {
                TASKMAN_RELEASE();
            }
        }
    }   
}

void taskman_stop() {
    TASKMAN_LOCK();
    taskman.should_stop = 1;
    TASKMAN_RELEASE();
}

void taskman_register(struct taskman_handler* handler) {
    die_if_not(handler != NULL);
    TASKMAN_LOCK();
    die_if_not(taskman.handlers_count < TASKMAN_NUM_HANDLERS);

    taskman.handlers[taskman.handlers_count] = handler;
    taskman.handlers_count++;
    TASKMAN_RELEASE();
}

//Called by a coroutine to wait for a condition to be met. The handler is used to check if the condition is met.
void taskman_wait(struct taskman_handler* handler, void* arg) {
    void* stack = coro_stack();
    struct task_data* task_data = coro_data(stack);

    // Call handler on_wait() which return 1 -> no yield (no need to wait)
    if (handler != NULL && handler->on_wait(handler, stack, arg)) {
        task_data->wait.handler = NULL;
        task_data->wait.arg = NULL;
        return;
    }

    // Update the wait field of the task_data.
    task_data->wait.handler = handler;
    task_data->wait.arg = arg;

    // Yield, because we have to wait for the handler to say we can resume.
    coro_yield();

}

void taskman_yield() {
    taskman_wait(NULL, NULL);
}

void taskman_return(void* result) {
    coro_return(result);
}
