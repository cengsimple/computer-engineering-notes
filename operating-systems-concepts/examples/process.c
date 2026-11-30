#include <stdlib.h>
#include <stdio.h>
#include <unistd.h>
#include <sys/wait.h>

// Global variable: Because each process has its own virtual address space,
// this variable is independently duplicated for each process after fork().
int globalCounter = 100;

int main() {
    printf("Main pid number: %d | globalCounter: %d\n", getpid(), globalCounter);
    
    //Lopp to create 2 child process
    for (size_t i = 1; i <= 2; i++)
    {
        pid_t pid = fork();
        if(pid < 0) {
            perror("For error occured");
            exit(EXIT_FAILURE);
        }
        else if(pid == 0) {
            // THIS BLOCK IS EXECUTED ONLY BY THE CHILD PROCESS.
            // The child process modifies the copy in its own isolated memory space.
            globalCounter += (i * 10);
            int localVar = i * 3;
            
            printf("  -> [Child %d] PID: %d, Parent PID: %d | globalCounter: %d, localVar: %d\n",
                   i, getpid(), getppid(), globalCounter, localVar);

            // Once the child finishes its task, it must call exit() so it does not
            // continue the loop and spawn unintended child processes of its own.
            exit(EXIT_SUCCESS);
        }
    }

    for (size_t i = 0; i < 2; i++)
    {
        wait(NULL);
    }
    
    // Because child processes modified their own isolated copies, the parent's value remains unchanged.
    printf("[Parent] All children finished. PID: %d | Final globalCounter: %d\n",
           getpid(), globalCounter);
    
    return 0;
}