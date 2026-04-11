#include "common.h"
#include "config.h"
#include "pvm_agent.h"
#include "platform.h"
#include "util.h"

#include <dirent.h>
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static SsConfig g_cfg;

static int safe_copy(char *dst, size_t cap, const char *src) {
    size_t n = strlen(src);
    if (n >= cap) return -1;
    memcpy(dst, src, n);
    dst[n] = '\0';
    return 0;
}

static int path_join2(const char *a, const char *b, char *out, size_t cap) {
    size_t a_len = strlen(a);
    size_t b_len = strlen(b);
    int need_sep = (a_len > 0 && a[a_len - 1] != '/');
    size_t total = a_len + (size_t)need_sep + b_len + 1;
    if (total > cap) return -1;

    memcpy(out, a, a_len);
    size_t pos = a_len;
    if (need_sep) out[pos++] = '/';
    memcpy(out + pos, b, b_len);
    out[pos + b_len] = '\0';
    return 0;
}

static int join_root(const char *rel, char *out, size_t cap) {
    if (!rel || !out || cap == 0) return -1;
    while (*rel == '/') rel++;
    if (*rel == '\0') return -1;
    return path_join2(g_cfg.root_path, rel, out, cap);
}

static int make_tmp_path(const char *dst, char *tmp, size_t cap) {
    size_t n = strlen(dst);
    if (n + 5 > cap) return -1;
    memcpy(tmp, dst, n);
    memcpy(tmp + n, ".tmp", 5);
    return 0;
}

static int ensure_root_dir(void) {
    struct stat st;
    if (stat(g_cfg.root_path, &st) == 0 && S_ISDIR(st.st_mode)) return 0;
    return MKDIR(g_cfg.root_path, 0777);
}

static int nm_call(const char *json, char *resp, int cap) {
    return send_json_request(g_cfg.nm.host, g_cfg.nm.port, g_cfg.request_timeout_ms, json, resp, cap);
}

static int nm_register_node(void) {
    char req[MAX_JSON], resp[MAX_JSON];
    snprintf(req, sizeof(req),
             "{\"op\":\"register_node\",\"request_id\":\"reg-1\",\"node_id\":\"%s\",\"host\":\"%s\",\"data_port\":%d,\"root_path\":\"%s\",\"epoch\":%d}",
             g_cfg.node_id, g_cfg.bind.host, g_cfg.bind.port, g_cfg.root_path, g_cfg.epoch);
    return nm_call(req, resp, sizeof(resp));
}

static int nm_heartbeat(void) {
    char req[MAX_JSON], resp[MAX_JSON];
    snprintf(req, sizeof(req), "{\"op\":\"heartbeat\",\"request_id\":\"hb\",\"node_id\":\"%s\"}", g_cfg.node_id);
    return nm_call(req, resp, sizeof(resp));
}

static int nm_validate(const char *token, const char *path, const char *mode, const char *client_id) {
    char req[MAX_JSON], resp[MAX_JSON];
    snprintf(req, sizeof(req), "{\"op\":\"validate_lock\",\"request_id\":\"val\",\"token_id\":\"%s\",\"path\":\"%s\",\"mode\":\"%s\",\"client_id\":\"%s\"}",
             token, path, mode, client_id);
    if (nm_call(req, resp, sizeof(resp)) != 0) return -1;
    int valid = 0;
    if (parse_json_bool(resp, "valid", &valid) != 0) return -1;
    return valid ? 0 : -1;
}

static int nm_update_file(const char *path) {
    char abs[MAX_PATH_LEN];
    if (join_root(path, abs, sizeof(abs)) != 0) return -1;

    struct stat st;
    if (stat(abs, &st) != 0) return -1;
    char req[MAX_JSON], resp[MAX_JSON];
    snprintf(req, sizeof(req), "{\"op\":\"update_file\",\"request_id\":\"upd\",\"path\":\"%s\",\"node_id\":\"%s\",\"size\":%lld,\"mtime\":%lld,\"version\":1}",
             path, g_cfg.node_id, (long long)st.st_size, (long long)st.st_mtime);
    if (nm_call(req, resp, sizeof(resp)) != 0) return -1;
    return 0;
}

static void nm_remove_file(const char *path) {
    char req[MAX_JSON], resp[MAX_JSON];
    snprintf(req, sizeof(req), "{\"op\":\"remove_file\",\"request_id\":\"rm\",\"path\":\"%s\"}", path);
    nm_call(req, resp, sizeof(resp));
}

static void json_escape(const char *in, char *out, int cap) {
    int j = 0;
    for (int i = 0; in[i] && j + 2 < cap; i++) {
        if (in[i] == '"' || in[i] == '\\') {
            out[j++] = '\\';
            out[j++] = in[i];
        } else if (in[i] == '\n') {
            out[j++] = '\\';
            out[j++] = 'n';
        } else if (in[i] == '\r') {
            out[j++] = '\\';
            out[j++] = 'r';
        } else {
            out[j++] = in[i];
        }
    }
    out[j] = '\0';
}

static size_t decode_escapes(const char *in, char *out, size_t cap) {
    size_t j = 0;
    for (size_t i = 0; in[i] != '\0' && j + 1 < cap; i++) {
        if (in[i] == '\\' && in[i + 1] != '\0') {
            i++;
            if (in[i] == 'n') out[j++] = '\n';
            else if (in[i] == 'r') out[j++] = '\r';
            else if (in[i] == 't') out[j++] = '\t';
            else if (in[i] == '\\') out[j++] = '\\';
            else {
                out[j++] = '\\';
                if (j + 1 < cap) out[j++] = in[i];
            }
        } else {
            out[j++] = in[i];
        }
    }
    out[j] = '\0';
    return j;
}

static void reindex_recursive(const char *abs_dir, const char *rel_dir, int *scanned, int *upserted, int *failed) {
    DIR *d = opendir(abs_dir);
    if (!d) {
        (*failed)++;
        return;
    }

    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;

        char abs_path[MAX_PATH_LEN];
        char rel_path[MAX_PATH_LEN];
        if (path_join2(abs_dir, ent->d_name, abs_path, sizeof(abs_path)) != 0) {
            (*failed)++;
            continue;
        }
        if (rel_dir[0] == '\0') {
            if (safe_copy(rel_path, sizeof(rel_path), ent->d_name) != 0) {
                (*failed)++;
                continue;
            }
        } else {
            if (path_join2(rel_dir, ent->d_name, rel_path, sizeof(rel_path)) != 0) {
                (*failed)++;
                continue;
            }
        }

        struct stat st;
        if (stat(abs_path, &st) != 0) {
            (*failed)++;
            continue;
        }

        if (S_ISDIR(st.st_mode)) {
            reindex_recursive(abs_path, rel_path, scanned, upserted, failed);
        } else if (S_ISREG(st.st_mode)) {
            (*scanned)++;
            if (nm_update_file(rel_path) == 0) (*upserted)++;
            else (*failed)++;
        }
    }
    closedir(d);
}

static void reindex_existing_files(void) {
    int scanned = 0, upserted = 0, failed = 0;
    reindex_recursive(g_cfg.root_path, "", &scanned, &upserted, &failed);
    fprintf(stderr, "[SS] reindex scanned=%d upserted=%d failed=%d\n", scanned, upserted, failed);
}

static int copy_atomic(const char *src, const char *dst, unsigned long *checksum) {
    FILE *in = fopen(src, "rb");
    if (!in) return -1;

    char tmp[MAX_PATH_LEN];
    if (make_tmp_path(dst, tmp, sizeof(tmp)) != 0) {
        fclose(in);
        return -1;
    }
    FILE *out = fopen(tmp, "wb");
    if (!out) {
        fclose(in);
        return -1;
    }

    unsigned long h = 5381;
    char buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0) {
        for (size_t i = 0; i < n; i++) h = ((h << 5) + h) + (unsigned long)(unsigned char)buf[i];
        if (fwrite(buf, 1, n, out) != n) {
            fclose(in);
            fclose(out);
            remove(tmp);
            return -1;
        }
    }

    fclose(in);
    fclose(out);

    remove(dst);
    if (rename(tmp, dst) != 0) {
        remove(tmp);
        return -1;
    }
    *checksum = h;
    return 0;
}

static void handle_data_request(int sock, const char *req) {
    char op[MAX_OP_LEN] = {0}, path[MAX_PATH_LEN] = {0}, dest[MAX_PATH_LEN] = {0}, data[MAX_DATA] = {0};
    char token[MAX_ID_LEN] = {0}, client_id[MAX_ID_LEN] = {0};
    parse_json_string(req, "op", op, sizeof(op));
    parse_json_string(req, "path", path, sizeof(path));
    parse_json_string(req, "dest_path", dest, sizeof(dest));
    parse_json_string(req, "data", data, sizeof(data));
    parse_json_string(req, "lock_token", token, sizeof(token));
    parse_json_string(req, "client_id", client_id, sizeof(client_id));

    char abs[MAX_PATH_LEN], absd[MAX_PATH_LEN];
    if (join_root(path, abs, sizeof(abs)) != 0) {
        send_frame(sock, "{\"status\":\"error\",\"error_code\":204,\"message\":\"path too long\"}");
        return;
    }
    if (dest[0] != '\0' && join_root(dest, absd, sizeof(absd)) != 0) {
        send_frame(sock, "{\"status\":\"error\",\"error_code\":204,\"message\":\"destination path too long\"}");
        return;
    }

    if (strcmp(op, "READ") == 0 || strcmp(op, "INFO") == 0) {
        if (nm_validate(token, path, "read", client_id) != 0) {
            send_frame(sock, "{\"status\":\"error\",\"error_code\":203,\"message\":\"stale token\"}");
            return;
        }
    } else {
        if (nm_validate(token, path, "write", client_id) != 0) {
            send_frame(sock, "{\"status\":\"error\",\"error_code\":203,\"message\":\"stale token\"}");
            return;
        }
    }

    if (strcmp(op, "READ") == 0) {
        enum { READ_LIMIT = 16000 };
        FILE *fp = fopen(abs, "rb");
        if (!fp) {
            send_frame(sock, "{\"status\":\"error\",\"error_code\":106,\"message\":\"not found\"}");
            return;
        }
        char buf[READ_LIMIT + 1];
        size_t n = fread(buf, 1, READ_LIMIT, fp);
        buf[n] = '\0';
        fclose(fp);
        char esc[(READ_LIMIT * 2) + 1];
        json_escape(buf, esc, sizeof(esc));
        char resp[MAX_JSON];
        int wrote = snprintf(resp, sizeof(resp), "{\"status\":\"ok\",\"data\":\"%s\"}", esc);
        if (wrote < 0 || wrote >= (int)sizeof(resp)) {
            send_frame(sock, "{\"status\":\"error\",\"error_code\":500,\"message\":\"response too large\"}");
            return;
        }
        send_frame(sock, resp);
        return;
    }

    if (strcmp(op, "WRITE_APPEND") == 0) {
        FILE *fp = fopen(abs, "ab");
        if (!fp) {
            send_frame(sock, "{\"status\":\"error\",\"error_code\":101,\"message\":\"open failed\"}");
            return;
        }
        char decoded[MAX_DATA];
        size_t n = decode_escapes(data, decoded, sizeof(decoded));
        fwrite(decoded, 1, n, fp);
        fclose(fp);
        (void)nm_update_file(path);
        send_frame(sock, "{\"status\":\"ok\",\"message\":\"write successful\"}");
        return;
    }

    if (strcmp(op, "INFO") == 0) {
        struct stat st;
        if (stat(abs, &st) != 0) {
            send_frame(sock, "{\"status\":\"error\",\"error_code\":105,\"message\":\"stat failed\"}");
            return;
        }
        char resp[512];
        snprintf(resp, sizeof(resp), "{\"status\":\"ok\",\"size\":%lld,\"permissions\":%o,\"mtime\":%lld}",
                 (long long)st.st_size, st.st_mode & 0777, (long long)st.st_mtime);
        send_frame(sock, resp);
        return;
    }

    if (strcmp(op, "CREATE") == 0) {
        FILE *fp = fopen(abs, "rb");
        if (fp) {
            fclose(fp);
            send_frame(sock, "{\"status\":\"error\",\"error_code\":104,\"message\":\"already exists\"}");
            return;
        }
        fp = fopen(abs, "wb");
        if (!fp) {
            send_frame(sock, "{\"status\":\"error\",\"error_code\":102,\"message\":\"create failed\"}");
            return;
        }
        fclose(fp);
        (void)nm_update_file(path);
        send_frame(sock, "{\"status\":\"ok\",\"message\":\"create successful\"}");
        return;
    }

    if (strcmp(op, "DELETE") == 0) {
        if (remove(abs) != 0) {
            send_frame(sock, "{\"status\":\"error\",\"error_code\":103,\"message\":\"delete failed\"}");
            return;
        }
        nm_remove_file(path);
        send_frame(sock, "{\"status\":\"ok\",\"message\":\"delete successful\"}");
        return;
    }

    if (strcmp(op, "COPY") == 0) {
        unsigned long checksum = 0;
        if (copy_atomic(abs, absd, &checksum) != 0) {
            send_frame(sock, "{\"status\":\"error\",\"error_code\":101,\"message\":\"copy failed\"}");
            return;
        }
        (void)nm_update_file(dest);
        char resp[256];
        snprintf(resp, sizeof(resp), "{\"status\":\"ok\",\"checksum\":%lu}", checksum);
        send_frame(sock, resp);
        return;
    }

    send_frame(sock, "{\"status\":\"error\",\"error_code\":204,\"message\":\"unsupported op\"}");
}

static void *conn_thread(void *arg) {
    int sock = *(int *)arg;
    free(arg);

    char req[MAX_JSON];
    if (recv_frame(sock, req, sizeof(req)) == 0) {
        handle_data_request(sock, req);
    }
    CLOSESOCKET(sock);
    return NULL;
}

static void *heartbeat_thread(void *arg) {
    (void)arg;
    while (1) {
        if (nm_heartbeat() != 0) {
            fprintf(stderr, "[SS] heartbeat failed nm=%s:%d\n", g_cfg.nm.host, g_cfg.nm.port);
        }
        safe_sleep_ms(g_cfg.heartbeat_interval_ms);
    }
    return NULL;
}

int main(int argc, char **argv) {
    const char *cfg_path = "configs/ss.yaml";
    if (argc > 1) cfg_path = argv[1];
    setvbuf(stdout, NULL, _IONBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);

    char err[256] = {0};
    if (load_ss_config(cfg_path, &g_cfg, err, sizeof(err)) != 0) {
        fprintf(stderr, "SS config error: %s\n", err);
        return 1;
    }

    if (ensure_root_dir() != 0) {
        perror("create root dir");
        return 1;
    }

    pvm_agent_init(g_cfg.enable_pvm);

    if (nm_register_node() != 0) fprintf(stderr, "[SS] register failed nm=%s:%d\n", g_cfg.nm.host, g_cfg.nm.port);
    else fprintf(stderr, "[SS] register ok node=%s nm=%s:%d\n", g_cfg.node_id, g_cfg.nm.host, g_cfg.nm.port);

    reindex_existing_files();

    pthread_t hb;
    pthread_create(&hb, NULL, heartbeat_thread, NULL);
    pthread_detach(hb);

    int server = make_server_socket(g_cfg.bind.host, g_cfg.bind.port, 32);
    if (server < 0) {
        perror("ss bind/listen");
        return 1;
    }

    printf("SS[%s] listening on %s:%d root=%s\n", g_cfg.node_id, g_cfg.bind.host, g_cfg.bind.port, g_cfg.root_path);

    while (1) {
        struct sockaddr_in caddr;
        socklen_t sl = sizeof(caddr);
        int cs = accept(server, (struct sockaddr *)&caddr, &sl);
        if (cs < 0) continue;
        int *arg = (int *)malloc(sizeof(int));
        *arg = cs;
        pthread_t th;
        if (pthread_create(&th, NULL, conn_thread, arg) == 0) {
            pthread_detach(th);
        } else {
            CLOSESOCKET(cs);
            free(arg);
        }
    }

    CLOSESOCKET(server);
    pvm_agent_close();
    return 0;
}
