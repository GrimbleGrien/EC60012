#include "pvm_agent.h"

#include <stdio.h>
#include <string.h>

static int g_enabled = 0;

int pvm_agent_init(int enabled) {
    g_enabled = enabled ? 1 : 0;
    if (g_enabled) {
        fprintf(stderr, "[pvm_agent] PVM mode enabled (compatibility stub).\\n");
    }
    return 0;
}

void pvm_agent_close(void) {
    if (g_enabled) {
        fprintf(stderr, "[pvm_agent] closed\\n");
    }
}

void pvm_agent_publish(const char *event_name, const char *payload) {
    if (!g_enabled) return;
    fprintf(stderr, "[pvm_event] %s :: %s\\n", event_name, payload ? payload : "");
}

int pvm_agent_spawn_task(const char *task_name, const char *args) {
    if (!g_enabled) return 0;
    fprintf(stderr, "[pvm_spawn] task=%s args=%s\\n", task_name ? task_name : "", args ? args : "");
    return 0;
}
