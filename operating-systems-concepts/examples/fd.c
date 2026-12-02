#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>
#include <string.h>

/* This function does not care whether fd is a file, a terminal, or a pipe */
void writeLine(int fd, const char *msg){
    size_t len = strlen(msg);
    write(fd, msg, len);
}

int main(void) {
    const char *msg = "Hello via file descriptor!\n";

    /* 1. Write to terminal (stdout -> fd 1) */
    writeLine(STDOUT_FILENO, msg);

    /* 2. Write to a regular file using the exact same function */
    int fileFd = open("output.txt", O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fileFd >= 0) {
        writeLine(fileFd, msg);
        close(fileFd);
    }

    return 0;
}