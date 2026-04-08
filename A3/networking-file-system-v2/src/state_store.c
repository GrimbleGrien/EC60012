#include "state_store.h"
#include "platform.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

typedef struct NodeNode {
    NodeInfo n;
    struct NodeNode *next;
} NodeNode;

typedef struct FileNode {
    FileIndexEntry f;
    struct FileNode *next;
} FileNode;

struct StateStore {
    NmConfig cfg;
    pthread_mutex_t mu;
    NodeNode *nodes;
    FileNode *files;
    int rr_counter;
};

static void ensure_parent_dir(const char *path) {
    char tmp[MAX_PATH_LEN];
    snprintf(tmp, sizeof(tmp), "%s", path);
    char *slash = strrchr(tmp, '/');
    if (!slash) return;
    *slash = '\0';
    if (tmp[0]) MKDIR(tmp, 0777);
}

static NodeNode *find_node(StateStore *s, const char *node_id) {
    NodeNode *n = s->nodes;
    while (n) {
        if (strcmp(n->n.node_id, node_id) == 0) return n;
        n = n->next;
    }
    return NULL;
}

static FileNode *find_file(StateStore *s, const char *path) {
    FileNode *f = s->files;
    while (f) {
        if (strcmp(f->f.path, path) == 0) return f;
        f = f->next;
    }
    return NULL;
}

StateStore *state_store_create(const NmConfig *cfg) {
    StateStore *s = (StateStore *)calloc(1, sizeof(StateStore));
    if (!s) return NULL;
    s->cfg = *cfg;
    pthread_mutex_init(&s->mu, NULL);
    return s;
}

void state_store_destroy(StateStore *s) {
    if (!s) return;
    NodeNode *n = s->nodes;
    while (n) {
        NodeNode *x = n->next;
        free(n);
        n = x;
    }
    FileNode *f = s->files;
    while (f) {
        FileNode *x = f->next;
        free(f);
        f = x;
    }
    pthread_mutex_destroy(&s->mu);
    free(s);
}

int state_wal_append(StateStore *s, const char *line) {
    ensure_parent_dir(s->cfg.wal_path);
    FILE *fp = fopen(s->cfg.wal_path, "a");
    if (!fp) return -1;
    fprintf(fp, "%s\n", line);
    fclose(fp);
    return 0;
}

int state_snapshot_save(StateStore *s) {
    ensure_parent_dir(s->cfg.snapshot_path);
    FILE *fp = fopen(s->cfg.snapshot_path, "w");
    if (!fp) return -1;

    pthread_mutex_lock(&s->mu);
    NodeNode *n = s->nodes;
    while (n) {
        fprintf(fp, "NODE|%s|%s|%d|%s|%d|%d|%d|%d|%lld\n",
                n->n.node_id, n->n.host, n->n.data_port, n->n.root_path,
                (int)n->n.status, n->n.epoch, n->n.missed_heartbeats, n->n.stabilization_left,
                (long long)n->n.last_heartbeat_ts);
        n = n->next;
    }
    FileNode *f = s->files;
    while (f) {
        fprintf(fp, "FILE|%s|%s|%lld|%lld|%d\n", f->f.path, f->f.node_id, f->f.size, f->f.mtime, f->f.version);
        f = f->next;
    }
    pthread_mutex_unlock(&s->mu);

    fclose(fp);
    return 0;
}

int state_snapshot_load(StateStore *s) {
    FILE *fp = fopen(s->cfg.snapshot_path, "r");
    if (!fp) return 0;

    char line[2048];
    while (fgets(line, sizeof(line), fp)) {
        if (strncmp(line, "NODE|", 5) == 0) {
            NodeInfo n;
            memset(&n, 0, sizeof(n));
            long long hb = 0;
            sscanf(line, "NODE|%127[^|]|%127[^|]|%d|%1023[^|]|%d|%d|%d|%d|%lld",
                   n.node_id, n.host, &n.data_port, n.root_path, (int *)&n.status, &n.epoch,
                   &n.missed_heartbeats, &n.stabilization_left, &hb);
            n.last_heartbeat_ts = (time_t)hb;
            state_register_node(s, &n);
        } else if (strncmp(line, "FILE|", 5) == 0) {
            FileIndexEntry e;
            memset(&e, 0, sizeof(e));
            sscanf(line, "FILE|%1023[^|]|%127[^|]|%lld|%lld|%d", e.path, e.node_id, &e.size, &e.mtime, &e.version);
            state_upsert_file(s, &e);
        }
    }
    fclose(fp);
    return 0;
}

int state_register_node(StateStore *s, const NodeInfo *node) {
    pthread_mutex_lock(&s->mu);
    NodeNode *n = find_node(s, node->node_id);
    if (!n) {
        n = (NodeNode *)calloc(1, sizeof(NodeNode));
        n->next = s->nodes;
        s->nodes = n;
    }
    n->n = *node;
    n->n.status = NODE_RECOVERING;
    n->n.stabilization_left = s->cfg.health_stabilization_ticks;
    n->n.missed_heartbeats = 0;
    n->n.last_heartbeat_ts = time(NULL);
    pthread_mutex_unlock(&s->mu);

    char line[2048];
    snprintf(line, sizeof(line), "REGISTER|%s|%s|%d|%s|%d", node->node_id, node->host, node->data_port, node->root_path, node->epoch);
    state_wal_append(s, line);
    return 0;
}

int state_mark_heartbeat(StateStore *s, const char *node_id) {
    pthread_mutex_lock(&s->mu);
    NodeNode *n = find_node(s, node_id);
    if (!n) {
        pthread_mutex_unlock(&s->mu);
        return -1;
    }
    n->n.last_heartbeat_ts = time(NULL);
    n->n.missed_heartbeats = 0;
    if (n->n.status == NODE_UNHEALTHY) {
        n->n.status = NODE_RECOVERING;
        n->n.stabilization_left = s->cfg.health_stabilization_ticks;
    }
    pthread_mutex_unlock(&s->mu);

    char line[512];
    snprintf(line, sizeof(line), "HEARTBEAT|%s", node_id);
    state_wal_append(s, line);
    return 0;
}

int state_select_node_for_path(StateStore *s, const char *path, NodeInfo *out_node) {
    pthread_mutex_lock(&s->mu);
    FileNode *f = find_file(s, path);
    if (!f) {
        pthread_mutex_unlock(&s->mu);
        return -1;
    }
    NodeNode *n = find_node(s, f->f.node_id);
    if (!n || n->n.status != NODE_HEALTHY) {
        pthread_mutex_unlock(&s->mu);
        return -1;
    }
    *out_node = n->n;
    pthread_mutex_unlock(&s->mu);
    return 0;
}

int state_select_healthy_node(StateStore *s, NodeInfo *out_node) {
    pthread_mutex_lock(&s->mu);
    int count = 0;
    NodeNode *n = s->nodes;
    while (n) {
        if (n->n.status == NODE_HEALTHY) count++;
        n = n->next;
    }
    if (count == 0) {
        pthread_mutex_unlock(&s->mu);
        return -1;
    }

    int pick = s->rr_counter++ % count;
    int i = 0;
    n = s->nodes;
    while (n) {
        if (n->n.status == NODE_HEALTHY) {
            if (i == pick) {
                *out_node = n->n;
                pthread_mutex_unlock(&s->mu);
                return 0;
            }
            i++;
        }
        n = n->next;
    }
    pthread_mutex_unlock(&s->mu);
    return -1;
}

int state_get_node(StateStore *s, const char *node_id, NodeInfo *out_node) {
    pthread_mutex_lock(&s->mu);
    NodeNode *n = find_node(s, node_id);
    if (!n) {
        pthread_mutex_unlock(&s->mu);
        return -1;
    }
    *out_node = n->n;
    pthread_mutex_unlock(&s->mu);
    return 0;
}

int state_upsert_file(StateStore *s, const FileIndexEntry *entry) {
    pthread_mutex_lock(&s->mu);
    FileNode *f = find_file(s, entry->path);
    if (!f) {
        f = (FileNode *)calloc(1, sizeof(FileNode));
        f->next = s->files;
        s->files = f;
    }
    f->f = *entry;
    pthread_mutex_unlock(&s->mu);

    char line[2048];
    snprintf(line, sizeof(line), "UPSERT_FILE|%s|%s|%lld|%lld|%d", entry->path, entry->node_id, entry->size, entry->mtime, entry->version);
    state_wal_append(s, line);
    return 0;
}

int state_remove_file(StateStore *s, const char *path) {
    pthread_mutex_lock(&s->mu);
    FileNode *prev = NULL;
    FileNode *f = s->files;
    while (f) {
        if (strcmp(f->f.path, path) == 0) {
            if (prev) prev->next = f->next;
            else s->files = f->next;
            free(f);
            pthread_mutex_unlock(&s->mu);
            char line[2048];
            snprintf(line, sizeof(line), "REMOVE_FILE|%s", path);
            state_wal_append(s, line);
            return 0;
        }
        prev = f;
        f = f->next;
    }
    pthread_mutex_unlock(&s->mu);
    return -1;
}

int state_get_file(StateStore *s, const char *path, FileIndexEntry *out_entry) {
    pthread_mutex_lock(&s->mu);
    FileNode *f = find_file(s, path);
    if (!f) {
        pthread_mutex_unlock(&s->mu);
        return -1;
    }
    *out_entry = f->f;
    pthread_mutex_unlock(&s->mu);
    return 0;
}

void state_health_tick(StateStore *s) {
    pthread_mutex_lock(&s->mu);
    NodeNode *n = s->nodes;
    time_t now = time(NULL);
    while (n) {
        if (now - n->n.last_heartbeat_ts > (time_t)(s->cfg.health_heartbeat_interval_ms * s->cfg.health_miss_threshold / 1000)) {
            n->n.missed_heartbeats++;
            if (n->n.missed_heartbeats >= s->cfg.health_miss_threshold) {
                n->n.status = NODE_UNHEALTHY;
            } else {
                n->n.status = NODE_SUSPECT;
            }
        } else if (n->n.status == NODE_RECOVERING) {
            if (n->n.stabilization_left > 0) n->n.stabilization_left--;
            if (n->n.stabilization_left <= 0) n->n.status = NODE_HEALTHY;
        } else {
            n->n.status = NODE_HEALTHY;
        }
        n = n->next;
    }
    pthread_mutex_unlock(&s->mu);
}
