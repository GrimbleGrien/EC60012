#include "lock_manager.h"

#include "util.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef struct TokenEntry {
    LockToken token;
    struct TokenEntry *next;
} TokenEntry;

struct LockManager {
    pthread_mutex_t mu;
    TokenEntry *tokens;
    int token_ttl_ms;
};

static long long now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    return (long long)ts.tv_sec * 1000LL + (ts.tv_nsec / 1000000LL);
}

LockManager *lock_manager_create(int token_ttl_ms) {
    LockManager *lm = (LockManager *)calloc(1, sizeof(LockManager));
    if (!lm) return NULL;
    pthread_mutex_init(&lm->mu, NULL);
    lm->token_ttl_ms = token_ttl_ms;
    return lm;
}

void lock_manager_destroy(LockManager *lm) {
    if (!lm) return;
    TokenEntry *t = lm->tokens;
    while (t) {
        TokenEntry *n = t->next;
        free(t);
        t = n;
    }
    pthread_mutex_destroy(&lm->mu);
    free(lm);
}

void lock_manager_expire_tokens(LockManager *lm) {
    long long n = now_ms();
    pthread_mutex_lock(&lm->mu);
    TokenEntry *prev = NULL;
    TokenEntry *cur = lm->tokens;
    while (cur) {
        if (cur->token.expires_at < n) {
            if (prev) prev->next = cur->next;
            else lm->tokens = cur->next;
            TokenEntry *tmp = cur;
            cur = cur->next;
            free(tmp);
            continue;
        }
        prev = cur;
        cur = cur->next;
    }
    pthread_mutex_unlock(&lm->mu);
}

static void prune_expired_tokens_locked(LockManager *lm, long long now) {
    TokenEntry *prev = NULL;
    TokenEntry *cur = lm->tokens;
    while (cur) {
        if (cur->token.expires_at < now) {
            if (prev) prev->next = cur->next;
            else lm->tokens = cur->next;
            TokenEntry *tmp = cur;
            cur = cur->next;
            free(tmp);
            continue;
        }
        prev = cur;
        cur = cur->next;
    }
}

static int has_conflict_locked(LockManager *lm, const char *path, LockMode mode) {
    TokenEntry *cur = lm->tokens;
    while (cur) {
        if (strcmp(cur->token.path, path) == 0) {
            if (cur->token.mode == LOCK_MODE_WRITE || mode == LOCK_MODE_WRITE) {
                return 1;
            }
        }
        cur = cur->next;
    }
    return 0;
}

int lock_manager_acquire(LockManager *lm, const char *path, LockMode mode, const char *owner, int wait_ms, int poll_ms, LockToken *out) {
    long long deadline = now_ms() + wait_ms;
    while (now_ms() <= deadline) {
        pthread_mutex_lock(&lm->mu);
        prune_expired_tokens_locked(lm, now_ms());
        if (!has_conflict_locked(lm, path, mode)) {
            TokenEntry *te = (TokenEntry *)calloc(1, sizeof(TokenEntry));
            gen_id(te->token.token_id, sizeof(te->token.token_id), "lock");
            snprintf(te->token.path, sizeof(te->token.path), "%s", path);
            te->token.mode = mode;
            snprintf(te->token.owner_client_id, sizeof(te->token.owner_client_id), "%s", owner);
            te->token.expires_at = now_ms() + lm->token_ttl_ms;
            te->next = lm->tokens;
            lm->tokens = te;
            pthread_mutex_unlock(&lm->mu);

            *out = te->token;
            return 0;
        }
        pthread_mutex_unlock(&lm->mu);
        safe_sleep_ms(poll_ms);
    }
    return -1;
}

int lock_manager_release(LockManager *lm, const char *token_id) {
    pthread_mutex_lock(&lm->mu);
    TokenEntry *prev = NULL;
    TokenEntry *cur = lm->tokens;
    while (cur) {
        if (strcmp(cur->token.token_id, token_id) == 0) {
            if (prev) prev->next = cur->next;
            else lm->tokens = cur->next;
            free(cur);
            pthread_mutex_unlock(&lm->mu);
            return 0;
        }
        prev = cur;
        cur = cur->next;
    }
    pthread_mutex_unlock(&lm->mu);
    return -1;
}

int lock_manager_validate(LockManager *lm, const char *token_id, const char *path, LockMode mode, const char *owner) {
    long long n = now_ms();
    pthread_mutex_lock(&lm->mu);
    TokenEntry *cur = lm->tokens;
    while (cur) {
        if (strcmp(cur->token.token_id, token_id) == 0) {
            int ok = (strcmp(cur->token.path, path) == 0 && cur->token.mode == mode && strcmp(cur->token.owner_client_id, owner) == 0 && cur->token.expires_at >= n);
            pthread_mutex_unlock(&lm->mu);
            return ok ? 0 : -1;
        }
        cur = cur->next;
    }
    pthread_mutex_unlock(&lm->mu);
    return -1;
}
