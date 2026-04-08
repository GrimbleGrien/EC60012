#ifndef V2_STATE_STORE_H
#define V2_STATE_STORE_H

#include "common.h"

typedef struct StateStore StateStore;

StateStore *state_store_create(const NmConfig *cfg);
void state_store_destroy(StateStore *s);

int state_register_node(StateStore *s, const NodeInfo *node);
int state_mark_heartbeat(StateStore *s, const char *node_id);
int state_select_node_for_path(StateStore *s, const char *path, NodeInfo *out_node);
int state_select_healthy_node(StateStore *s, NodeInfo *out_node);
int state_get_node(StateStore *s, const char *node_id, NodeInfo *out_node);
int state_upsert_file(StateStore *s, const FileIndexEntry *entry);
int state_remove_file(StateStore *s, const char *path);
int state_get_file(StateStore *s, const char *path, FileIndexEntry *out_entry);
void state_health_tick(StateStore *s);

int state_snapshot_save(StateStore *s);
int state_snapshot_load(StateStore *s);
int state_wal_append(StateStore *s, const char *line);

#endif
