#include "util.h"
#include "platform.h"

#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#ifndef _WIN32
#include <unistd.h>
#endif

static void ensure_socket_runtime(void) {
#ifdef _WIN32
    static int initialized = 0;
    if (!initialized) {
        WSADATA wsa;
        WSAStartup(MAKEWORD(2, 2), &wsa);
        initialized = 1;
    }
#endif
}

static int send_all(int sock, const char *buf, int len) {
    int sent = 0;
    while (sent < len) {
        int n = send(sock, buf + sent, len - sent, 0);
        if (n <= 0) return -1;
        sent += n;
    }
    return 0;
}

static int recv_all(int sock, char *buf, int len) {
    int got = 0;
    while (got < len) {
        int n = recv(sock, buf + got, len - got, 0);
        if (n <= 0) return -1;
        got += n;
    }
    return 0;
}

int make_server_socket(const char *host, int port, int backlog) {
    ensure_socket_runtime();
    int sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) return -1;

    int opt = 1;
#ifdef _WIN32
    setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, (const char *)&opt, sizeof(opt));
#else
    setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
#endif

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    addr.sin_addr.s_addr = inet_addr(host);

    if (bind(sock, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        CLOSESOCKET(sock);
        return -1;
    }
    if (listen(sock, backlog) < 0) {
        CLOSESOCKET(sock);
        return -1;
    }
    return sock;
}

int connect_to_endpoint(const char *host, int port, int timeout_ms) {
    ensure_socket_runtime();
    int sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) return -1;

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    addr.sin_addr.s_addr = inet_addr(host);

#ifdef _WIN32
    DWORD tv = (DWORD)timeout_ms;
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, (const char *)&tv, sizeof(tv));
    setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, (const char *)&tv, sizeof(tv));
#else
    struct timeval tv;
    tv.tv_sec = timeout_ms / 1000;
    tv.tv_usec = (timeout_ms % 1000) * 1000;
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
#endif

    if (connect(sock, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        CLOSESOCKET(sock);
        return -1;
    }
    return sock;
}

int send_frame(int sock, const char *payload) {
    uint32_t len = (uint32_t)strlen(payload);
    uint32_t nlen = htonl(len);
    if (send_all(sock, (const char *)&nlen, sizeof(nlen)) != 0) return -1;
    if (len == 0) return 0;
    return send_all(sock, payload, (int)len);
}

int recv_frame(int sock, char *out, int out_cap) {
    uint32_t nlen = 0;
    if (recv_all(sock, (char *)&nlen, sizeof(nlen)) != 0) return -1;
    uint32_t len = ntohl(nlen);
    if ((int)len >= out_cap) return -1;
    if (len > 0 && recv_all(sock, out, (int)len) != 0) return -1;
    out[len] = '\0';
    return 0;
}

int send_json_request(const char *host, int port, int timeout_ms, const char *json, char *response, int response_cap) {
    int sock = connect_to_endpoint(host, port, timeout_ms);
    if (sock < 0) return -1;
    if (send_frame(sock, json) != 0) {
        CLOSESOCKET(sock);
        return -1;
    }
    int rc = recv_frame(sock, response, response_cap);
    CLOSESOCKET(sock);
    return rc;
}

static const char *find_key(const char *json, const char *key) {
    char token[128];
    int wrote = snprintf(token, sizeof(token), "\"%s\"", key);
    if (wrote <= 0 || wrote >= (int)sizeof(token)) return NULL;
    return strstr(json, token);
}

int parse_json_string(const char *json, const char *key, char *out, int out_cap) {
    const char *k = find_key(json, key);
    if (!k) return -1;
    const char *colon = strchr(k, ':');
    if (!colon) return -1;
    const char *start = strchr(colon, '"');
    if (!start) return -1;
    start++;
    const char *end = strchr(start, '"');
    if (!end) return -1;
    int n = (int)(end - start);
    if (n >= out_cap) return -1;
    memcpy(out, start, n);
    out[n] = '\0';
    return 0;
}

int parse_json_int(const char *json, const char *key, int *value) {
    const char *k = find_key(json, key);
    if (!k) return -1;
    const char *colon = strchr(k, ':');
    if (!colon) return -1;
    *value = atoi(colon + 1);
    return 0;
}

int parse_json_ll(const char *json, const char *key, long long *value) {
    const char *k = find_key(json, key);
    if (!k) return -1;
    const char *colon = strchr(k, ':');
    if (!colon) return -1;
    *value = atoll(colon + 1);
    return 0;
}

int parse_json_bool(const char *json, const char *key, int *value) {
    const char *k = find_key(json, key);
    if (!k) return -1;
    const char *colon = strchr(k, ':');
    if (!colon) return -1;
    while (*colon == ':' || *colon == ' ' || *colon == '\t') colon++;
    if (strncmp(colon, "true", 4) == 0) {
        *value = 1;
        return 0;
    }
    if (strncmp(colon, "false", 5) == 0) {
        *value = 0;
        return 0;
    }
    return -1;
}

void now_iso8601(char *out, int cap) {
    time_t now = time(NULL);
    struct tm t;
#ifdef _WIN32
    gmtime_s(&t, &now);
#else
    gmtime_r(&now, &t);
#endif
    strftime(out, cap, "%Y-%m-%dT%H:%M:%SZ", &t);
}

void safe_sleep_ms(int ms) {
#ifdef _WIN32
    Sleep(ms);
#else
    usleep(ms * 1000);
#endif
}

void gen_id(char *out, int out_cap, const char *prefix) {
    static pthread_mutex_t m = PTHREAD_MUTEX_INITIALIZER;
    static unsigned long seq = 0;
    pthread_mutex_lock(&m);
    seq++;
    unsigned long local = seq;
    pthread_mutex_unlock(&m);
    long long t = (long long)time(NULL);
    snprintf(out, out_cap, "%s-%lld-%lu", prefix, t, local);
}

unsigned long simple_checksum_file(const char *path, int *ok) {
    FILE *fp = fopen(path, "rb");
    if (!fp) {
        *ok = 0;
        return 0;
    }
    unsigned long h = 5381;
    int c = 0;
    while ((c = fgetc(fp)) != EOF) {
        h = ((h << 5) + h) + (unsigned long)c;
    }
    fclose(fp);
    *ok = 1;
    return h;
}
