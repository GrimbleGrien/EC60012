#ifndef V2_LOCK_MANAGER_H
#define V2_LOCK_MANAGER_H

#include "common.h"

typedef struct LockManager LockManager;

LockManager *lock_manager_create(int token_ttl_ms);
void lock_manager_destroy(LockManager *lm);
int lock_manager_acquire(LockManager *lm, const char *path, LockMode mode, const char *owner, int wait_ms, int poll_ms, LockToken *out);
int lock_manager_release(LockManager *lm, const char *token_id);
int lock_manager_validate(LockManager *lm, const char *token_id, const char *path, LockMode mode, const char *owner);
void lock_manager_expire_tokens(LockManager *lm);

#endif
