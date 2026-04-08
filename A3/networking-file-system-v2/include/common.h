#ifndef V2_COMMON_H
#define V2_COMMON_H

#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <time.h>

#define MAX_PATH_LEN 1024
#define MAX_ID_LEN 128
#define MAX_HOST_LEN 128
#define MAX_OP_LEN 64
#define MAX_ERR_LEN 128
#define MAX_JSON 65536
#define MAX_DATA 32768

typedef enum {
    NODE_HEALTHY = 0,
    NODE_SUSPECT = 1,
    NODE_UNHEALTHY = 2,
    NODE_RECOVERING = 3
} NodeStatus;

typedef struct {
    char node_id[MAX_ID_LEN];
    char host[MAX_HOST_LEN];
    int data_port;
    char root_path[MAX_PATH_LEN];
    NodeStatus status;
    int epoch;
    int missed_heartbeats;
    int stabilization_left;
    time_t last_heartbeat_ts;
} NodeInfo;

typedef struct {
    char path[MAX_PATH_LEN];
    char node_id[MAX_ID_LEN];
    long long size;
    long long mtime;
    int version;
} FileIndexEntry;

typedef enum {
    LOCK_MODE_READ = 1,
    LOCK_MODE_WRITE = 2
} LockMode;

typedef struct {
    char token_id[MAX_ID_LEN];
    char path[MAX_PATH_LEN];
    LockMode mode;
    char owner_client_id[MAX_ID_LEN];
    long long expires_at;
} LockToken;

typedef enum {
    STATUS_OK = 0,
    STATUS_ERROR = 1
} ResponseStatus;

typedef enum {
    ERR_NONE = 0,
    ERR_ERROR_OPENING_FILE = 101,
    ERR_ERROR_CREATING_FILE = 102,
    ERR_ERROR_DELETING_FILE = 103,
    ERR_FILE_ALREADY_EXISTS = 104,
    ERR_ERROR_GETTING_FILE_INFO = 105,
    ERR_FILE_NOT_FOUND = 106,
    ERR_NODE_UNHEALTHY = 201,
    ERR_LOCK_TIMEOUT = 202,
    ERR_STALE_TOKEN = 203,
    ERR_BAD_REQUEST = 204,
    ERR_INTERNAL = 500
} ErrorCode;

typedef struct {
    char host[MAX_HOST_LEN];
    int port;
    int request_timeout_ms;
    int retry_count;
    int retry_backoff_ms;
} EndpointConfig;

typedef struct {
    EndpointConfig bind;
    int health_heartbeat_interval_ms;
    int health_miss_threshold;
    int health_stabilization_ticks;
    char wal_path[MAX_PATH_LEN];
    char snapshot_path[MAX_PATH_LEN];
    int lock_ttl_ms;
    int lock_wait_ms;
    int lock_poll_ms;
    int enable_pvm;
} NmConfig;

typedef struct {
    char node_id[MAX_ID_LEN];
    EndpointConfig bind;
    EndpointConfig nm;
    char root_path[MAX_PATH_LEN];
    int epoch;
    int heartbeat_interval_ms;
    int request_timeout_ms;
    int enable_pvm;
} SsConfig;

typedef struct {
    EndpointConfig nm;
    int request_timeout_ms;
    int retry_count;
    int retry_backoff_ms;
    char client_id[MAX_ID_LEN];
} ClientConfig;

#endif
