#include "config.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void copy_trunc(char *dst, int cap, const char *src) {
    if (cap <= 0) return;
    if (!src) {
        dst[0] = '\0';
        return;
    }
    int n = (int)strlen(src);
    if (n >= cap) n = cap - 1;
    memcpy(dst, src, (size_t)n);
    dst[n] = '\0';
}

static void trim(char *s) {
    int n = (int)strlen(s);
    while (n > 0 && (s[n - 1] == '\n' || s[n - 1] == '\r' || isspace((unsigned char)s[n - 1]))) {
        s[n - 1] = '\0';
        n--;
    }
    int i = 0;
    while (s[i] && isspace((unsigned char)s[i])) i++;
    if (i > 0) memmove(s, s + i, strlen(s + i) + 1);
}

static int split_kv(char *line, char *k, int kcap, char *v, int vcap) {
    char *colon = strchr(line, ':');
    if (!colon) return -1;
    *colon = '\0';
    copy_trunc(k, kcap, line);
    copy_trunc(v, vcap, colon + 1);
    trim(k);
    trim(v);
    if (v[0] == '"') {
        size_t len = strlen(v);
        if (len >= 2 && v[len - 1] == '"') {
            memmove(v, v + 1, len - 2);
            v[len - 2] = '\0';
        }
    }
    return 0;
}

static void set_nm_defaults(NmConfig *cfg) {
    memset(cfg, 0, sizeof(*cfg));
    snprintf(cfg->bind.host, sizeof(cfg->bind.host), "127.0.0.1");
    cfg->bind.port = 9000;
    cfg->bind.request_timeout_ms = 2000;
    cfg->health_heartbeat_interval_ms = 1000;
    cfg->health_miss_threshold = 3;
    cfg->health_stabilization_ticks = 2;
    cfg->lock_ttl_ms = 5000;
    cfg->lock_wait_ms = 2000;
    cfg->lock_poll_ms = 50;
    snprintf(cfg->wal_path, sizeof(cfg->wal_path), "state/nm.wal");
    snprintf(cfg->snapshot_path, sizeof(cfg->snapshot_path), "state/nm.snapshot");
    cfg->enable_pvm = 0;
}

static void set_ss_defaults(SsConfig *cfg) {
    memset(cfg, 0, sizeof(*cfg));
    snprintf(cfg->node_id, sizeof(cfg->node_id), "ss-1");
    snprintf(cfg->bind.host, sizeof(cfg->bind.host), "127.0.0.1");
    cfg->bind.port = 9101;
    cfg->nm.port = 9000;
    snprintf(cfg->nm.host, sizeof(cfg->nm.host), "127.0.0.1");
    snprintf(cfg->root_path, sizeof(cfg->root_path), "data/ss1");
    cfg->epoch = 1;
    cfg->heartbeat_interval_ms = 1000;
    cfg->request_timeout_ms = 2000;
    cfg->enable_pvm = 0;
}

static void set_client_defaults(ClientConfig *cfg) {
    memset(cfg, 0, sizeof(*cfg));
    snprintf(cfg->nm.host, sizeof(cfg->nm.host), "127.0.0.1");
    cfg->nm.port = 9000;
    cfg->request_timeout_ms = 2000;
    cfg->retry_count = 2;
    cfg->retry_backoff_ms = 150;
    snprintf(cfg->client_id, sizeof(cfg->client_id), "client-default");
}

int load_nm_config(const char *path, NmConfig *cfg, char *err, int err_cap) {
    set_nm_defaults(cfg);
    FILE *fp = fopen(path, "r");
    if (!fp) {
        snprintf(err, err_cap, "cannot open %s", path);
        return -1;
    }
    char line[512], section[64] = "";
    while (fgets(line, sizeof(line), fp)) {
        trim(line);
        if (!line[0] || line[0] == '#') continue;
        if (line[strlen(line) - 1] == ':') {
            copy_trunc(section, (int)sizeof(section), line);
            if (strlen(section) > 0) section[strlen(section) - 1] = '\0';
            trim(section);
            continue;
        }
        char k[128], v[256];
        if (split_kv(line, k, sizeof(k), v, sizeof(v)) != 0) continue;

        if (strcmp(section, "bind") == 0) {
            if (strcmp(k, "host") == 0) copy_trunc(cfg->bind.host, (int)sizeof(cfg->bind.host), v);
            else if (strcmp(k, "port") == 0) cfg->bind.port = atoi(v);
        } else if (strcmp(section, "health") == 0) {
            if (strcmp(k, "heartbeat_interval_ms") == 0) cfg->health_heartbeat_interval_ms = atoi(v);
            else if (strcmp(k, "miss_threshold") == 0) cfg->health_miss_threshold = atoi(v);
            else if (strcmp(k, "stabilization_ticks") == 0) cfg->health_stabilization_ticks = atoi(v);
        } else if (strcmp(section, "lock") == 0) {
            if (strcmp(k, "ttl_ms") == 0) cfg->lock_ttl_ms = atoi(v);
            else if (strcmp(k, "wait_ms") == 0) cfg->lock_wait_ms = atoi(v);
            else if (strcmp(k, "poll_ms") == 0) cfg->lock_poll_ms = atoi(v);
        } else if (strcmp(section, "storage") == 0) {
            if (strcmp(k, "wal_path") == 0) copy_trunc(cfg->wal_path, (int)sizeof(cfg->wal_path), v);
            else if (strcmp(k, "snapshot_path") == 0) copy_trunc(cfg->snapshot_path, (int)sizeof(cfg->snapshot_path), v);
        } else if (strcmp(section, "pvm") == 0) {
            if (strcmp(k, "enabled") == 0) cfg->enable_pvm = (strcmp(v, "true") == 0 || strcmp(v, "1") == 0);
        }
    }
    fclose(fp);

    if (cfg->bind.port <= 0 || cfg->bind.port > 65535) {
        snprintf(err, err_cap, "invalid nm bind port");
        return -1;
    }
    if (cfg->health_miss_threshold <= 0) {
        snprintf(err, err_cap, "invalid miss threshold");
        return -1;
    }
    return 0;
}

int load_ss_config(const char *path, SsConfig *cfg, char *err, int err_cap) {
    set_ss_defaults(cfg);
    FILE *fp = fopen(path, "r");
    if (!fp) {
        snprintf(err, err_cap, "cannot open %s", path);
        return -1;
    }
    char line[512], section[64] = "";
    while (fgets(line, sizeof(line), fp)) {
        trim(line);
        if (!line[0] || line[0] == '#') continue;
        if (line[strlen(line) - 1] == ':') {
            copy_trunc(section, (int)sizeof(section), line);
            if (strlen(section) > 0) section[strlen(section) - 1] = '\0';
            trim(section);
            continue;
        }
        char k[128], v[256];
        if (split_kv(line, k, sizeof(k), v, sizeof(v)) != 0) continue;

        if (strcmp(section, "node") == 0) {
            if (strcmp(k, "id") == 0) copy_trunc(cfg->node_id, (int)sizeof(cfg->node_id), v);
            else if (strcmp(k, "root_path") == 0) copy_trunc(cfg->root_path, (int)sizeof(cfg->root_path), v);
            else if (strcmp(k, "epoch") == 0) cfg->epoch = atoi(v);
        } else if (strcmp(section, "bind") == 0) {
            if (strcmp(k, "host") == 0) copy_trunc(cfg->bind.host, (int)sizeof(cfg->bind.host), v);
            else if (strcmp(k, "port") == 0) cfg->bind.port = atoi(v);
        } else if (strcmp(section, "nm") == 0) {
            if (strcmp(k, "host") == 0) copy_trunc(cfg->nm.host, (int)sizeof(cfg->nm.host), v);
            else if (strcmp(k, "port") == 0) cfg->nm.port = atoi(v);
        } else if (strcmp(section, "health") == 0) {
            if (strcmp(k, "heartbeat_interval_ms") == 0) cfg->heartbeat_interval_ms = atoi(v);
        } else if (strcmp(section, "pvm") == 0) {
            if (strcmp(k, "enabled") == 0) cfg->enable_pvm = (strcmp(v, "true") == 0 || strcmp(v, "1") == 0);
        }
    }
    fclose(fp);

    if (cfg->bind.port <= 0 || cfg->bind.port > 65535 || cfg->nm.port <= 0 || cfg->nm.port > 65535) {
        snprintf(err, err_cap, "invalid ss or nm port");
        return -1;
    }
    return 0;
}

int load_client_config(const char *path, ClientConfig *cfg, char *err, int err_cap) {
    set_client_defaults(cfg);
    FILE *fp = fopen(path, "r");
    if (!fp) {
        snprintf(err, err_cap, "cannot open %s", path);
        return -1;
    }
    char line[512], section[64] = "";
    while (fgets(line, sizeof(line), fp)) {
        trim(line);
        if (!line[0] || line[0] == '#') continue;
        if (line[strlen(line) - 1] == ':') {
            copy_trunc(section, (int)sizeof(section), line);
            if (strlen(section) > 0) section[strlen(section) - 1] = '\0';
            trim(section);
            continue;
        }
        char k[128], v[256];
        if (split_kv(line, k, sizeof(k), v, sizeof(v)) != 0) continue;

        if (strcmp(section, "nm") == 0) {
            if (strcmp(k, "host") == 0) copy_trunc(cfg->nm.host, (int)sizeof(cfg->nm.host), v);
            else if (strcmp(k, "port") == 0) cfg->nm.port = atoi(v);
        } else if (strcmp(section, "client") == 0) {
            if (strcmp(k, "request_timeout_ms") == 0) cfg->request_timeout_ms = atoi(v);
            else if (strcmp(k, "retry_count") == 0) cfg->retry_count = atoi(v);
            else if (strcmp(k, "retry_backoff_ms") == 0) cfg->retry_backoff_ms = atoi(v);
            else if (strcmp(k, "client_id") == 0) copy_trunc(cfg->client_id, (int)sizeof(cfg->client_id), v);
        }
    }
    fclose(fp);

    if (cfg->nm.port <= 0 || cfg->nm.port > 65535) {
        snprintf(err, err_cap, "invalid nm port");
        return -1;
    }
    return 0;
}
