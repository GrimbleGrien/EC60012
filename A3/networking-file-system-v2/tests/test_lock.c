#include "lock_manager.h"

#include <stdio.h>
#include <string.h>

int main(void) {
    LockManager *lm = lock_manager_create(5000);
    if (!lm) return 1;

    LockToken t1;
    if (lock_manager_acquire(lm, "a.txt", LOCK_MODE_WRITE, "c1", 200, 20, &t1) != 0) {
        fprintf(stderr, "acquire write failed\n");
        return 1;
    }

    LockToken t2;
    if (lock_manager_acquire(lm, "a.txt", LOCK_MODE_READ, "c2", 100, 20, &t2) == 0) {
        fprintf(stderr, "unexpected read lock while write held\n");
        return 1;
    }

    if (lock_manager_validate(lm, t1.token_id, "a.txt", LOCK_MODE_WRITE, "c1") != 0) {
        fprintf(stderr, "validate failed\n");
        return 1;
    }

    if (lock_manager_release(lm, t1.token_id) != 0) {
        fprintf(stderr, "release failed\n");
        return 1;
    }

    if (lock_manager_acquire(lm, "a.txt", LOCK_MODE_READ, "c2", 200, 20, &t2) != 0) {
        fprintf(stderr, "acquire read failed\n");
        return 1;
    }

    lock_manager_release(lm, t2.token_id);
    lock_manager_destroy(lm);
    printf("test_lock: PASS\n");
    return 0;
}
