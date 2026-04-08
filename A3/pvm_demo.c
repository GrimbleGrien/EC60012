/* Minimal PVM C demo: master spawns a child and exchanges a message.
 * Build: g++ pvm_demo.c -o pvm_demo -L$PVM_ROOT/lib/$PVM_ARCH -lpvm3
 * Run:   pvm  (then in console) spawn pvm_demo
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <pvm3.h>

static FILE *open_log(void) {
    FILE *log = fopen("/workspace/pvm_demo.log", "a");
    if (!log) log = fopen("/tmp/pvm_demo.log", "a");
    return log;
}

static void log_line(const char *msg) {
    FILE *log = open_log();
    if (!log) return;
    struct timeval tv;
    gettimeofday(&tv, NULL);
    struct tm *tm = localtime(&tv.tv_sec);
    char ts[64];
    if (tm) {
        strftime(ts, sizeof(ts), "%Y-%m-%d %H:%M:%S", tm);
    } else {
        snprintf(ts, sizeof(ts), "unknown-time");
    }
    fprintf(log, "[%s.%03ld] %s\n", ts, tv.tv_usec / 1000, msg);
    fclose(log);
}

int main(int argc, char **argv) {
    int mytid = pvm_mytid();
    if (mytid < 0) {
        fprintf(stderr, "pvm_mytid failed\n");
        return 1;
    }

    const char *arg0 = (argc > 0 && argv[0]) ? argv[0] : "";
    const char *arg1 = (argc > 1 && argv[1]) ? argv[1] : "";
    int is_child = (strcmp(arg0, "child") == 0) || (strcmp(arg1, "child") == 0);

    if (is_child) {
        // Child: receive and reply
        int parent = pvm_parent();
        if (parent == PvmNoParent) {
            fprintf(stderr, "child has no parent\n");
            pvm_exit();
            return 1;
        }
        {
            char line[256];
            snprintf(line, sizeof(line), "child started (tid %d, parent %d, argc=%d, arg0='%s', arg1='%s')",
                     mytid, parent, argc, arg0, arg1);
            log_line(line);
        }

        struct timeval tv;
        tv.tv_sec = 5;
        tv.tv_usec = 0;
        int msgbuf = pvm_trecv(parent, 1, &tv);
        if (msgbuf <= 0) {
            {
                char line[128];
                snprintf(line, sizeof(line), "child timed out waiting for message from parent %d", parent);
                log_line(line);
            }
            printf("child timed out waiting for message from parent %d\n", parent);
            fflush(stdout);
            pvm_exit();
            return 1;
        }
        char buf[128];
        pvm_upkstr(buf);
        {
            char line[256];
            snprintf(line, sizeof(line), "child got message: %s", buf);
            log_line(line);
        }
        printf("child got message: %s\n", buf);
        fflush(stdout);

        const char *reply = "hello from child";
        pvm_initsend(PvmDataDefault);
        pvm_pkstr((char*)reply);
        pvm_send(parent, 2);
    } else {
        // Prevent master storms if this binary is repeatedly spawned
        const char *lock_path = "/tmp/pvm_demo.master.lock";
        int lock_fd = open(lock_path, O_CREAT | O_EXCL | O_WRONLY, 0600);
        if (lock_fd < 0) {
            char line[128];
            snprintf(line, sizeof(line), "master already running (errno=%d); exiting", errno);
            log_line(line);
            pvm_exit();
            return 0;
        }
        close(lock_fd);

        // Master: log start and spawn one child (this same program with "child" arg)
        {
            char line[128];
            snprintf(line, sizeof(line), "master started (tid %d, argc=%d)", mytid, argc);
            log_line(line);
        }

        // Spawn child
        int child_tid = 0;
        char prog[] = "/workspace/pvm_demo";
        char where[] = "";
        char *args[] = {(char*)"child", NULL};
        int spawned = pvm_spawn(prog, args, 0, where, 1, &child_tid);
        if (spawned != 1) {
            fprintf(stderr, "pvm_spawn failed: %d\n", spawned);
            pvm_exit();
            return 1;
        }
        {
            char line[128];
            snprintf(line, sizeof(line), "master spawned child tid %d", child_tid);
            log_line(line);
        }

        const char *msg = "hello from master";
        pvm_initsend(PvmDataDefault);
        pvm_pkstr((char*)msg);
        int send_rc = pvm_send(child_tid, 1);
        if (send_rc < 0) {
            {
                char line[128];
                snprintf(line, sizeof(line), "master send failed: %d", send_rc);
                log_line(line);
            }
            fprintf(stderr, "master send failed: %d\n", send_rc);
            pvm_exit();
            return 1;
        }

        // Receive reply
        struct timeval tv2;
        tv2.tv_sec = 5;
        tv2.tv_usec = 0;
        int replybuf = pvm_trecv(child_tid, 2, &tv2);
        if (replybuf <= 0) {
            {
                char line[128];
                snprintf(line, sizeof(line), "master timed out waiting for reply from child %d", child_tid);
                log_line(line);
            }
            printf("master timed out waiting for reply from child %d\n", child_tid);
            fflush(stdout);
            pvm_exit();
            return 1;
        }
        char reply[128] = {0};
        int upk = pvm_upkstr(reply);
        {
            char line[256];
            snprintf(line, sizeof(line), "master got reply (upk=%d): %s", upk, reply);
            log_line(line);
        }
        printf("master got reply (upk=%d): %s\n", upk, reply);
        fflush(stdout);

        // Release master lock
        unlink(lock_path);
    }

    pvm_exit();
    return 0;
}
