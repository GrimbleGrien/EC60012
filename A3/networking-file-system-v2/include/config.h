#ifndef V2_CONFIG_H
#define V2_CONFIG_H

#include "common.h"

int load_nm_config(const char *path, NmConfig *cfg, char *err, int err_cap);
int load_ss_config(const char *path, SsConfig *cfg, char *err, int err_cap);
int load_client_config(const char *path, ClientConfig *cfg, char *err, int err_cap);

#endif
