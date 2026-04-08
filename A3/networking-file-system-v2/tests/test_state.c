#include "state_store.h"

#include <stdio.h>
#include <string.h>

int main(void) {
    NmConfig cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.health_heartbeat_interval_ms = 1000;
    cfg.health_miss_threshold = 2;
    cfg.health_stabilization_ticks = 1;
    snprintf(cfg.wal_path, sizeof(cfg.wal_path), "state/test_nm.wal");
    snprintf(cfg.snapshot_path, sizeof(cfg.snapshot_path), "state/test_nm.snapshot");

    StateStore *s = state_store_create(&cfg);
    if (!s) return 1;

    NodeInfo n;
    memset(&n, 0, sizeof(n));
    snprintf(n.node_id, sizeof(n.node_id), "n1");
    snprintf(n.host, sizeof(n.host), "127.0.0.1");
    n.data_port = 9101;
    snprintf(n.root_path, sizeof(n.root_path), "data/ss1");
    n.epoch = 1;

    state_register_node(s, &n);
    state_mark_heartbeat(s, "n1");
    state_health_tick(s);

    FileIndexEntry f;
    memset(&f, 0, sizeof(f));
    snprintf(f.path, sizeof(f.path), "alpha");
    snprintf(f.node_id, sizeof(f.node_id), "n1");
    f.size = 12;
    f.mtime = 99;
    f.version = 1;
    state_upsert_file(s, &f);

    if (state_snapshot_save(s) != 0) {
        fprintf(stderr, "snapshot save failed\n");
        return 1;
    }

    FileIndexEntry out;
    if (state_get_file(s, "alpha", &out) != 0) {
        fprintf(stderr, "get file failed\n");
        return 1;
    }

    if (strcmp(out.node_id, "n1") != 0) {
        fprintf(stderr, "wrong node mapping\n");
        return 1;
    }

    state_store_destroy(s);
    printf("test_state: PASS\n");
    return 0;
}
