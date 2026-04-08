#ifndef V2_UTIL_H
#define V2_UTIL_H

#include "common.h"

int make_server_socket(const char *host, int port, int backlog);
int connect_to_endpoint(const char *host, int port, int timeout_ms);
int send_frame(int sock, const char *payload);
int recv_frame(int sock, char *out, int out_cap);
int send_json_request(const char *host, int port, int timeout_ms, const char *json, char *response, int response_cap);
int parse_json_string(const char *json, const char *key, char *out, int out_cap);
int parse_json_int(const char *json, const char *key, int *value);
int parse_json_ll(const char *json, const char *key, long long *value);
int parse_json_bool(const char *json, const char *key, int *value);
void now_iso8601(char *out, int cap);
void safe_sleep_ms(int ms);
void gen_id(char *out, int out_cap, const char *prefix);
unsigned long simple_checksum_file(const char *path, int *ok);

#endif
