#include <defs.h>
#include <taskman/semaphore.h>

#include <implement_me.h>

__global static struct taskman_handler semaphore_handler;

enum semaphore_op {
    SEMAPHORE_OP_DOWN,
    SEMAPHORE_OP_UP,
};

struct wait_data { 
    struct taskman_semaphore* semaphore;       //pointer to the semaphore structure
    enum semaphore_op op;                     //1 if semaphore_up, 0 if semaphore_down                 
};

static int impl(struct wait_data* wait_data) {
    // implement the semaphore logic here
    // do not forget to check the header file
    struct taskman_semaphore* sem = wait_data->semaphore;

    if (wait_data->op == SEMAPHORE_OP_DOWN) {
        return sem->count > 0;                 //If right, return 1, can decrease the sempahore
    } else {
        return sem->count < sem->max;          //If right, return 1, can increase the sempahore
    }
}

//Call when a task calls `taskman_wait`. Returns 0 if should wait (i.e., yield), 1 otherwise.
static int on_wait(struct taskman_handler* handler, void* stack, void* arg) {
    UNUSED(handler);
    UNUSED(stack);

    return impl((struct wait_data*)arg);
}

//Call regularly to check if a task which is already suspended can be resumed
static int can_resume(struct taskman_handler* handler, void* stack, void* arg) {
    UNUSED(handler);
    UNUSED(stack);

    return impl((struct wait_data*)arg);
}

static void loop(struct taskman_handler* handler) {
    UNUSED(handler);
}

/* END SOLUTION */

void taskman_semaphore_glinit() {
    semaphore_handler.name = "semaphore";
    semaphore_handler.on_wait = &on_wait;
    semaphore_handler.can_resume = &can_resume;
    semaphore_handler.loop = &loop;

    taskman_register(&semaphore_handler);
}

void taskman_semaphore_init(
    struct taskman_semaphore* semaphore,
    uint32_t initial,
    uint32_t max
) {
    semaphore->count = initial;
    semaphore->max = max;
}

//take a ressource
void __no_optimize taskman_semaphore_down(struct taskman_semaphore* semaphore) {

    //Create a wait_data structure locally
    struct wait_data wait_data = {
        .semaphore = semaphore,
        .op = SEMAPHORE_OP_DOWN,
    };

    while (semaphore->count == 0) {
        taskman_wait(&semaphore_handler, &wait_data);
    }

    semaphore->count--;
}

//free a resource
void __no_optimize taskman_semaphore_up(struct taskman_semaphore* semaphore) {

    //Create a wait_data structure
    struct wait_data wait_data = {
        .semaphore = semaphore,
        .op = SEMAPHORE_OP_UP,
    };

    while (semaphore->count >= semaphore->max) {
        taskman_wait(&semaphore_handler, &wait_data);
    }

    semaphore->count++;
}
