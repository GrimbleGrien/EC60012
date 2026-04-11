#include "common.h"
#include "config.h"
#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static ClientConfig g_cfg;

static void clear_stdin_line(void) {
    int ch;
    while ((ch = getchar()) != '\n' && ch != EOF) {
    }
}

static void trim_newline(char *s) {
    size_t n = strlen(s);
    if (n > 0 && s[n - 1] == '\n') s[n - 1] = '\0';
}

static int nm_call(const char *req, char *resp, int cap) {
    return send_json_request(g_cfg.nm.host, g_cfg.nm.port, g_cfg.request_timeout_ms, req, resp, cap);
}

static void release_lock(const char *token_id) {
    char req[512], resp[512];
    snprintf(req, sizeof(req), "{\"op\":\"release_lock\",\"request_id\":\"release\",\"token_id\":\"%s\"}", token_id);
    if (nm_call(req, resp, sizeof(resp)) != 0) {
        printf("Warning: failed to release lock token %s\n", token_id);
    }
}

static int route_request(const char *user_op, const char *path, const char *dest, char *host, int *port, char *token) {
    char req[MAX_JSON], resp[MAX_JSON], req_id[MAX_ID_LEN];
    gen_id(req_id, sizeof(req_id), "req");

    snprintf(req, sizeof(req),
             "{\"op\":\"route\",\"request_id\":\"%s\",\"user_op\":\"%s\",\"path\":\"%s\",\"dest_path\":\"%s\",\"client_id\":\"%s\"}",
             req_id, user_op, path, dest ? dest : "", g_cfg.client_id);

    if (nm_call(req, resp, sizeof(resp)) != 0) return -1;

    char status[32] = {0};
    if (parse_json_string(resp, "status", status, sizeof(status)) != 0) return -1;
    if (strcmp(status, "ok") != 0) {
        int ec = 0;
        parse_json_int(resp, "error_code", &ec);
        printf("NM route error: %d\n", ec);
        return -1;
    }

    if (parse_json_string(resp, "host", host, MAX_HOST_LEN) != 0) return -1;
    if (parse_json_int(resp, "port", port) != 0) return -1;
    if (parse_json_string(resp, "lock_token", token, MAX_ID_LEN) != 0) return -1;
    return 0;
}

static int ss_call(const char *host, int port, const char *req, char *resp, int cap) {
    return send_json_request(host, port, g_cfg.request_timeout_ms, req, resp, cap);
}

static void perform_operation(const char *user_op, const char *path, const char *dest, const char *data) {
    char host[MAX_HOST_LEN] = {0};
    int port = 0;
    char token[MAX_ID_LEN] = {0};

    int routed = -1;
    for (int attempt = 0; attempt <= g_cfg.retry_count; attempt++) {
        routed = route_request(user_op, path, dest, host, &port, token);
        if (routed == 0) break;
        safe_sleep_ms(g_cfg.retry_backoff_ms);
    }
    if (routed != 0) {
        printf("Failed to route request\n");
        return;
    }

    const char *ss_op = "INFO";
    if (strcmp(user_op, "read") == 0) ss_op = "READ";
    else if (strcmp(user_op, "write") == 0) ss_op = "WRITE_APPEND";
    else if (strcmp(user_op, "create") == 0) ss_op = "CREATE";
    else if (strcmp(user_op, "delete") == 0) ss_op = "DELETE";
    else if (strcmp(user_op, "copy") == 0) ss_op = "COPY";

    char req[MAX_JSON], resp[MAX_JSON];
    snprintf(req, sizeof(req),
             "{\"op\":\"%s\",\"path\":\"%s\",\"dest_path\":\"%s\",\"data\":\"%s\",\"lock_token\":\"%s\",\"client_id\":\"%s\"}",
             ss_op, path, dest ? dest : "", data ? data : "", token, g_cfg.client_id);

    if (ss_call(host, port, req, resp, sizeof(resp)) != 0) {
        printf("Storage request failed\n");
        release_lock(token);
        return;
    }

    char status[32] = {0};
    parse_json_string(resp, "status", status, sizeof(status));
    if (strcmp(status, "ok") == 0) {
        if (strcmp(ss_op, "READ") == 0) {
            char out[MAX_DATA * 2] = {0};
            if (parse_json_string(resp, "data", out, sizeof(out)) == 0) {
                printf("Read data: %s\n", out);
            } else {
                printf("Read successful\n");
            }
        } else if (strcmp(ss_op, "INFO") == 0) {
            int perm = 0;
            long long size = 0;
            parse_json_ll(resp, "size", &size);
            parse_json_int(resp, "permissions", &perm);
            printf("Info: size=%lld bytes permissions=%o\n", size, perm);
        } else {
            printf("Operation successful\n");
        }
    } else {
        int ec = 0;
        parse_json_int(resp, "error_code", &ec);
        printf("Operation failed with code %d\n", ec);
    }

    release_lock(token);
}

int main(int argc, char **argv) {
    const char *cfg_path = "configs/client.yaml";
    if (argc > 1) cfg_path = argv[1];
    setvbuf(stdout, NULL, _IONBF, 0);

    char err[256] = {0};
    if (load_client_config(cfg_path, &g_cfg, err, sizeof(err)) != 0) {
        fprintf(stderr, "Client config error: %s\n", err);
        return 1;
    }

    while (1) {
        int choice = 0;
        char path[MAX_PATH_LEN] = {0};
        char dest[MAX_PATH_LEN] = {0};
        char data[MAX_DATA] = {0};

        printf("\n1.Read 2.Write 3.Info 4.Create 5.Delete 6.Copy 7.Exit\nEnter choice: ");
        if (scanf("%d", &choice) != 1) {
            printf("Invalid input. Enter a number from 1 to 7.\n");
            clear_stdin_line();
            continue;
        }
        if (choice == 7) break;

        printf("Enter file path: ");
        if (scanf("%1023s", path) != 1) {
            printf("Invalid path input.\n");
            clear_stdin_line();
            continue;
        }

        if (choice == 2) {
            printf("Enter append data (use \\\\n for newline): ");
            clear_stdin_line();
            if (!fgets(data, sizeof(data), stdin)) {
                printf("Invalid data input.\n");
                continue;
            }
            trim_newline(data);
            perform_operation("write", path, "", data);
        } else if (choice == 6) {
            printf("Enter destination path: ");
            if (scanf("%1023s", dest) != 1) {
                printf("Invalid destination input.\n");
                clear_stdin_line();
                continue;
            }
            perform_operation("copy", path, dest, "");
        } else if (choice == 1) {
            perform_operation("read", path, "", "");
        } else if (choice == 3) {
            perform_operation("info", path, "", "");
        } else if (choice == 4) {
            perform_operation("create", path, "", "");
        } else if (choice == 5) {
            perform_operation("delete", path, "", "");
        } else {
            printf("Invalid choice\n");
        }
    }
    return 0;
}
