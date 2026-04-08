#include "common.h"
#include "config.h"
#include "lock_manager.h"
#include "pvm_agent.h"
#include "platform.h"
#include "state_store.h"
#include "util.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static NmConfig g_cfg;
static StateStore *g_state = NULL;
static LockManager *g_locks = NULL;

typedef enum {
    ROUTE_MISS_NONE = 0,
    ROUTE_MISS_INDEX = 1,
    ROUTE_MISS_NODE_UNHEALTHY = 2,
    ROUTE_MISS_NO_HEALTHY_NODE = 3
} RouteMissReason;

static const char *route_miss_str(RouteMissReason reason) {
    switch (reason) {
        case ROUTE_MISS_INDEX:
            return "index_miss";
        case ROUTE_MISS_NODE_UNHEALTHY:
            return "node_unhealthy";
        case ROUTE_MISS_NO_HEALTHY_NODE:
            return "no_healthy_node";
        default:
            return "none";
    }
}

static int parse_mode(const char *s) {
    if (strcmp(s, "read") == 0) return LOCK_MODE_READ;
    return LOCK_MODE_WRITE;
}

static void respond_error(int sock, const char *req_id, ErrorCode code, const char *message) {
    char resp[MAX_JSON];
    snprintf(resp, sizeof(resp), "{\"request_id\":\"%s\",\"status\":\"error\",\"error_code\":%d,\"message\":\"%s\"}",
             req_id ? req_id : "", code, message ? message : "");
    send_frame(sock, resp);
}

static void respond_ok_route(int sock, const char *req_id, const NodeInfo *n, const char *token) {
    char resp[MAX_JSON];
    snprintf(resp, sizeof(resp), "{\"request_id\":\"%s\",\"status\":\"ok\",\"node_id\":\"%s\",\"host\":\"%s\",\"port\":%d,\"lock_token\":\"%s\"}",
             req_id, n->node_id, n->host, n->data_port, token ? token : "");
    send_frame(sock, resp);
}

static int choose_node_for_op(const char *op, const char *path, NodeInfo *node, RouteMissReason *reason) {
    *reason = ROUTE_MISS_NONE;

    if (strcmp(op, "create") == 0) {
        if (state_select_healthy_node(g_state, node) == 0) return 0;
        *reason = ROUTE_MISS_NO_HEALTHY_NODE;
        return -1;
    }

    if (state_select_node_for_path(g_state, path, node) == 0) return 0;

    FileIndexEntry entry;
    if (state_get_file(g_state, path, &entry) == 0) {
        NodeInfo indexed_node;
        if (state_get_node(g_state, entry.node_id, &indexed_node) == 0 && indexed_node.status != NODE_HEALTHY) {
            *reason = ROUTE_MISS_NODE_UNHEALTHY;
        } else {
            *reason = ROUTE_MISS_NO_HEALTHY_NODE;
        }
    } else {
        *reason = ROUTE_MISS_INDEX;
    }

    if (strcmp(op, "write") == 0) {
        if (state_select_healthy_node(g_state, node) == 0) return 0;
        *reason = ROUTE_MISS_NO_HEALTHY_NODE;
        return -1;
    }
    return -1;
}

static void handle_request(int sock, const char *req) {
    char op[MAX_OP_LEN] = {0};
    char req_id[MAX_ID_LEN] = {0};
    char path[MAX_PATH_LEN] = {0};
    char dest_path[MAX_PATH_LEN] = {0};
    char client_id[MAX_ID_LEN] = {0};
    char node_id[MAX_ID_LEN] = {0};
    char token_id[MAX_ID_LEN] = {0};
    char mode_str[32] = {0};

    parse_json_string(req, "op", op, sizeof(op));
    parse_json_string(req, "request_id", req_id, sizeof(req_id));

    if (strcmp(op, "register_node") == 0) {
        NodeInfo n;
        memset(&n, 0, sizeof(n));
        parse_json_string(req, "node_id", n.node_id, sizeof(n.node_id));
        parse_json_string(req, "host", n.host, sizeof(n.host));
        parse_json_string(req, "root_path", n.root_path, sizeof(n.root_path));
        parse_json_int(req, "data_port", &n.data_port);
        parse_json_int(req, "epoch", &n.epoch);
        state_register_node(g_state, &n);
        pvm_agent_publish("register_node", n.node_id);
        send_frame(sock, "{\"status\":\"ok\"}");
        return;
    }

    if (strcmp(op, "heartbeat") == 0) {
        parse_json_string(req, "node_id", node_id, sizeof(node_id));
        if (state_mark_heartbeat(g_state, node_id) != 0) {
            respond_error(sock, req_id, ERR_BAD_REQUEST, "unknown node");
            return;
        }
        send_frame(sock, "{\"status\":\"ok\"}");
        return;
    }

    if (strcmp(op, "release_lock") == 0) {
        parse_json_string(req, "token_id", token_id, sizeof(token_id));
        if (lock_manager_release(g_locks, token_id) != 0) {
            respond_error(sock, req_id, ERR_STALE_TOKEN, "invalid lock token");
            return;
        }
        send_frame(sock, "{\"status\":\"ok\"}");
        return;
    }

    if (strcmp(op, "validate_lock") == 0) {
        parse_json_string(req, "token_id", token_id, sizeof(token_id));
        parse_json_string(req, "path", path, sizeof(path));
        parse_json_string(req, "mode", mode_str, sizeof(mode_str));
        parse_json_string(req, "client_id", client_id, sizeof(client_id));
        int mode = parse_mode(mode_str);
        int ok = lock_manager_validate(g_locks, token_id, path, mode, client_id) == 0;
        char resp[128];
        snprintf(resp, sizeof(resp), "{\"status\":\"ok\",\"valid\":%s}", ok ? "true" : "false");
        send_frame(sock, resp);
        return;
    }

    if (strcmp(op, "update_file") == 0) {
        FileIndexEntry e;
        memset(&e, 0, sizeof(e));
        parse_json_string(req, "path", e.path, sizeof(e.path));
        parse_json_string(req, "node_id", e.node_id, sizeof(e.node_id));
        parse_json_ll(req, "size", &e.size);
        parse_json_ll(req, "mtime", &e.mtime);
        if (parse_json_int(req, "version", &e.version) != 0) e.version = 1;
        state_upsert_file(g_state, &e);
        send_frame(sock, "{\"status\":\"ok\"}");
        return;
    }

    if (strcmp(op, "remove_file") == 0) {
        parse_json_string(req, "path", path, sizeof(path));
        state_remove_file(g_state, path);
        send_frame(sock, "{\"status\":\"ok\"}");
        return;
    }

    if (strcmp(op, "route") == 0) {
        char user_op[32] = {0};
        parse_json_string(req, "user_op", user_op, sizeof(user_op));
        parse_json_string(req, "path", path, sizeof(path));
        parse_json_string(req, "dest_path", dest_path, sizeof(dest_path));
        parse_json_string(req, "client_id", client_id, sizeof(client_id));
        fprintf(stderr, "[NM][route] request op=%s path=%s client=%s\n", user_op, path, client_id);

        NodeInfo n;
        RouteMissReason miss_reason = ROUTE_MISS_NONE;
        if (choose_node_for_op(user_op, path, &n, &miss_reason) != 0) {
            fprintf(stderr, "[NM][route] miss op=%s path=%s reason=%s\n", user_op, path, route_miss_str(miss_reason));
            if (miss_reason == ROUTE_MISS_INDEX &&
                (strcmp(user_op, "read") == 0 || strcmp(user_op, "info") == 0 || strcmp(user_op, "delete") == 0 || strcmp(user_op, "copy") == 0)) {
                respond_error(sock, req_id, ERR_FILE_NOT_FOUND, "file not found");
            } else {
                respond_error(sock, req_id, ERR_NODE_UNHEALTHY, "no healthy storage node");
            }
            return;
        }

        LockMode lm = LOCK_MODE_READ;
        if (strcmp(user_op, "write") == 0 || strcmp(user_op, "create") == 0 || strcmp(user_op, "delete") == 0 || strcmp(user_op, "copy") == 0) {
            lm = LOCK_MODE_WRITE;
        }

        LockToken token;
        if (lock_manager_acquire(g_locks, path, lm, client_id, g_cfg.lock_wait_ms, g_cfg.lock_poll_ms, &token) != 0) {
            fprintf(stderr, "[NM][route] lock_timeout op=%s path=%s client=%s\n", user_op, path, client_id);
            respond_error(sock, req_id, ERR_LOCK_TIMEOUT, "could not acquire lock");
            return;
        }

        fprintf(stderr, "[NM][route] success op=%s path=%s node=%s token=%s\n", user_op, path, n.node_id, token.token_id);
        respond_ok_route(sock, req_id, &n, token.token_id);
        return;
    }

    respond_error(sock, req_id, ERR_BAD_REQUEST, "unsupported op");
}

static void *client_thread(void *arg) {
    int sock = *(int *)arg;
    free(arg);

    char req[MAX_JSON];
    if (recv_frame(sock, req, sizeof(req)) == 0) {
        handle_request(sock, req);
    }
    CLOSESOCKET(sock);
    return NULL;
}

static void *health_thread(void *arg) {
    (void)arg;
    int tick = 0;
    while (1) {
        safe_sleep_ms(g_cfg.health_heartbeat_interval_ms);
        lock_manager_expire_tokens(g_locks);
        state_health_tick(g_state);
        tick++;
        if (tick % 5 == 0) {
            state_snapshot_save(g_state);
        }
    }
    return NULL;
}

int main(int argc, char **argv) {
    const char *cfg_path = "configs/nm.yaml";
    if (argc > 1) cfg_path = argv[1];
    setvbuf(stdout, NULL, _IONBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);

    char err[256] = {0};
    if (load_nm_config(cfg_path, &g_cfg, err, sizeof(err)) != 0) {
        fprintf(stderr, "NM config error: %s\n", err);
        return 1;
    }

    pvm_agent_init(g_cfg.enable_pvm);

    g_state = state_store_create(&g_cfg);
    g_locks = lock_manager_create(g_cfg.lock_ttl_ms);
    if (!g_state || !g_locks) {
        fprintf(stderr, "NM init failed\n");
        return 1;
    }

    state_snapshot_load(g_state);

    int server = make_server_socket(g_cfg.bind.host, g_cfg.bind.port, 32);
    if (server < 0) {
        perror("nm bind/listen");
        return 1;
    }

    pthread_t ht;
    pthread_create(&ht, NULL, health_thread, NULL);
    pthread_detach(ht);

    printf("NM listening on %s:%d\n", g_cfg.bind.host, g_cfg.bind.port);

    while (1) {
        struct sockaddr_in caddr;
        socklen_t sl = sizeof(caddr);
        int cs = accept(server, (struct sockaddr *)&caddr, &sl);
        if (cs < 0) continue;

        int *arg = (int *)malloc(sizeof(int));
        *arg = cs;
        pthread_t th;
        if (pthread_create(&th, NULL, client_thread, arg) == 0) {
            pthread_detach(th);
        } else {
            CLOSESOCKET(cs);
            free(arg);
        }
    }

    CLOSESOCKET(server);
    state_store_destroy(g_state);
    lock_manager_destroy(g_locks);
    pvm_agent_close();
    return 0;
}
