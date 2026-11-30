#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>

int sharedCounter = 0;
pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

void* threadWorker(void* arg) {
    // Retrieve the thread identifier passed as an argument
    int threadId = *(int*)arg;

    // THREAD-PRIVATE STACK: 'local_counter' is allocated on each thread's own stack.
    // Other threads cannot directly access or corrupt this local variable.
    int localCounter = 0;

    for (size_t i = 0; i < 100000; i++)
    {
        // Local variables belong solely to this thread; no synchronization is required.
        localCounter++;

        // To prevent a Race Condition when incrementing the shared variable,
        // we protect the critical section using a mutex lock.
        pthread_mutex_lock(&lock);
        sharedCounter++;
        pthread_mutex_unlock(&lock);
    }

    printf("  -> [Thread %d] Finished | localCounter (Stack): %d | sharedCounter (Snapshot): %d\n",
           threadId, localCounter, sharedCounter);

    return NULL;
}

int main() {
    pthread_t threads[2];
    int threadIds[2] = {1,2};

    printf("[Main] Creating threads... Initial sharedCounter: %d\n", sharedCounter);
    
    // Create 2 threads; each will execute the threadWorker function
    for (size_t i = 0; i < 2; i++)
    {
        if (pthread_create(&threads[i], NULL, threadWorker, &threadIds[i]) != 0) {
            perror("Pthread creation error");
            exit(EXIT_FAILURE);
        }
    }

    // The main thread waits for both created threads to complete their work (join).
    // Without joining, main() could return early and terminate the entire process and its threads.
    for (size_t i = 0; i < 2; i++)
    {
        pthread_join(threads[i], NULL);
    }

    // Release mutex resources
    pthread_mutex_destroy(&lock);

    // Since both threads incremented the same shared_counter 100,000 times, the final result is 200,000.
    printf("[Main] All threads finished. Final sharedCounter: %d\n", sharedCounter);

    return 0;
}