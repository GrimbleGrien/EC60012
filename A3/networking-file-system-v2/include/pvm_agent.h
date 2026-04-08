#ifndef V2_PVM_AGENT_H
#define V2_PVM_AGENT_H

int pvm_agent_init(int enabled);
void pvm_agent_close(void);
void pvm_agent_publish(const char *event_name, const char *payload);
int pvm_agent_spawn_task(const char *task_name, const char *args);

#endif
