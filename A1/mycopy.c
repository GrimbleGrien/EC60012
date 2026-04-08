#include <fcntl.h>
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>

char buffer[2048];

void copy(int old, int new)
{
    int cnt;
    while ((cnt = read(old, buffer, sizeof(buffer))) > 0)
        write(new, buffer, cnt);
}

int main(int argc, char *argv[])
{
    int fdold, fdnew;

    if (argc != 3) {
        fprintf(stderr, "Need 2 args to copy program!\n");
        exit(1);
    }

    fdold = open(argv[1], O_RDONLY);
    if (fdold == -1) {
        perror("open");
        exit(1);
    }

    fdnew = creat(argv[2], 0666);
    if (fdnew == -1) {
        perror("creat");
        exit(1);
    }

    copy(fdold, fdnew);
    exit(0);
}
