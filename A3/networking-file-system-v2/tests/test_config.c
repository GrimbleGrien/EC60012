#include "config.h"

#include <stdio.h>

int main(void) {
    NmConfig nm;
    SsConfig ss;
    ClientConfig c;
    char err[256] = {0};

    if (load_nm_config("configs/nm.yaml", &nm, err, sizeof(err)) != 0) {
        fprintf(stderr, "nm config failed: %s\n", err);
        return 1;
    }
    if (load_ss_config("configs/ss.yaml", &ss, err, sizeof(err)) != 0) {
        fprintf(stderr, "ss config failed: %s\n", err);
        return 1;
    }
    if (load_client_config("configs/client.yaml", &c, err, sizeof(err)) != 0) {
        fprintf(stderr, "client config failed: %s\n", err);
        return 1;
    }

    if (nm.bind.port <= 0 || ss.bind.port <= 0 || c.nm.port <= 0) {
        fprintf(stderr, "invalid parsed values\n");
        return 1;
    }

    printf("test_config: PASS\n");
    return 0;
}
