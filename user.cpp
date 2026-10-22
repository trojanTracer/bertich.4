/*
 * Created by Nicklaus Bertich on 10/20/26.
 */


/*
 *  Header Files
 */
#include <iostream>
#include <unistd.h>
#include <sys/shm.h>
#include <cstdio>
#include <sys/msg.h>
#include <random>
#include <cmath>
using namespace std;


/*
 *  Function Prototypes
 */
int* attachSharedMemory();
void determineEndingTime(int&, int&);


/*
 * Define a message buffer for user
 */
#define PERMS 0644

typedef struct msgbuffer {
    long mtype;
    int intData;
} msgbuffer;


/*
 * Global variables
 */
static char buffer[512];
int len;


int main(int argc, char* argv[]) {
    msgbuffer sndbuf;
    msgbuffer rcvbuf;
    sndbuf.mtype = getppid();
    int msqid = 0;
    key_t key;

    //Immediately return if not called with 3 arguments
    if (argc != 3) {
        printf("User process must be called using 3 arguments\n");
        exit(1);
    }

    //Get a key for our message queue
    if ((key = ftok("msgq.txt", 1)) == -1) {
        printf("User:... Error in ftok\n");
        exit(1);
    }

    //Create our message queue
    if ((msqid = msgget(key, PERMS)) == -1) {
        printf("User:... Error in msgget\n");
        exit(1);
    }

    //Parse the arguments passed to the user
    int seconds = stoi(argv[1]);
    int nanoseconds = stoi(argv[2]);


    /*
     *  Print starting parameters
     */
    len = snprintf(buffer, sizeof(buffer),
                   "User started...\tPID: %d\tPPID: %d\n"
                   "Called with Interval:\t%d seconds\t%d nanoseconds\n\n",
                   getpid(), getppid(), seconds, nanoseconds);
    write(STDOUT_FILENO, buffer, len);

    //Determine the new ending time
    determineEndingTime(seconds, nanoseconds);


    /*
     *  Attach to shared memory segment
     */
    int* clock = attachSharedMemory();
    int* sec = &clock[0];
    int* nano = &clock[1];


    /*
     *  Calculate and print user termination time
     */
    int terminationSecs = *sec + seconds;
    int terminationNano = *nano + nanoseconds;
    if (terminationNano >= 1e9) {
        terminationNano -= 1e9;
        terminationSecs++;
    }

    len = snprintf(buffer, sizeof(buffer),
                   "User...\tPID: %d\tPPID: %d\n"
                   "SysClockSecs: %d\t SysClockNano: %03d,%03d,%03d\n"
                   "TermTimeSecs: %d\t TermTimeNano: %03d,%03d,%03d\n"
                   "--Just Starting\n\n",
                   getpid(), getppid(), *sec, *nano / 1000000, *nano / 1000 % 1000, *nano % 1000,
                   terminationSecs, terminationNano / 1000000, terminationNano / 1000 % 1000,
                   terminationNano % 1000);
    write(STDOUT_FILENO, buffer, len);


    /*
     *  Worker loop to send and receive messages until its termination time is reached
     */
    int randomOption = 0;
    int randomTime = 0;
    int timeQuanta = 0;

    //Initialize random engine generator
    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_int_distribution<> option(1, 5);

    while (true) {
        //Receive message from OSS
        if (msgrcv(msqid, &rcvbuf, sizeof(msgbuffer) - sizeof(long), getpid(), 0) == -1) {
            printf("User %d failed to receive message from OSS!\n", getpid());
            exit(1);
        }
        timeQuanta = rcvbuf.intData;
        printf("User %d received a time quanta of %.0fns\n\n", getpid(), timeQuanta * 1e5);

        //Check the clock and determine if its time to terminate or a process will reach its time with the quanta
        double currentTime = *sec * 1e9 + *nano;
        double terminationTime = terminationSecs * 1e9 + terminationNano;
        if (currentTime + timeQuanta * 1e5 >= terminationTime) {
            timeQuanta = abs((terminationTime - currentTime) / 1e5);
            break;
        }

        //Determine option 1 [80%] or option 2 [20%]
        randomOption = option(gen);

        if (randomOption == 3) {
            //Option 2... Send message back to OSS containing a partial random positive value and then block
            std::uniform_int_distribution<> time(0, timeQuanta);
            randomTime = time(gen);
            sndbuf.intData = randomTime;
            if (msgsnd(msqid, &sndbuf, sizeof(msgbuffer) - sizeof(long), 0) == -1) {
                printf("User %d failed to send message to OSS!\n", getpid());
                exit(1);
            }
        }
        else {
            //Option 1... Send message back to OSS containing the whole positive time quanta called with
            sndbuf.intData = timeQuanta;
            if (msgsnd(msqid, &sndbuf, sizeof(msgbuffer) - sizeof(long), 0) == -1) {
                printf("User %d failed to send message to OSS!\n", getpid());
                exit(1);
            }
        }

        //Print out normal message statement
        len = snprintf(buffer, sizeof(buffer),
                       "User...\tPID: %d\tPPID: %d\n"
                       "SysClockSecs: %d\t SysClockNano: %03d,%03d,%03d\n"
                       "TermTimeSecs: %d\t TermTimeNano: %03d,%03d,%03d\n"
                       "--Doing work\n\n",
                       getpid(), getppid(), *sec, *nano / 1000000, *nano / 1000 % 1000, *nano % 1000,
                       terminationSecs, terminationNano / 1000000, terminationNano / 1000 % 1000,
                       terminationNano % 1000);
        write(STDOUT_FILENO, buffer, len);
    }


    /*
     *  Print out the last message after the allotted time has elapsed
     */
    printf("User...\tPID: %d\tPPID: %d\n"
           "SysClockSecs: %d\t SysClockNano: %03d,%03d,%03d\n"
           "TermTimeSecs: %d\t TermTimeNano: %03d,%03d,%03d\n"
           "--Terminating\n\n",
           getpid(), getppid(), *sec, *nano / 1000000, *nano / 1000 % 1000, *nano % 1000,
           terminationSecs, terminationNano / 1000000, terminationNano / 1000 % 1000, terminationNano % 1000);


    /*
     *  Send final termination message to OSS
     */
    sndbuf.intData = (timeQuanta == 0) ? -1 : -timeQuanta;
    if (msgsnd(msqid, &sndbuf, sizeof(msgbuffer) - sizeof(long), 0) == -1) {
        printf("User %d failed to send message to OSS!\n", getpid());
        exit(1);
    }


    /*
     *  End of user process
     */
    shmdt(clock);
    return 0;
}


/*
 *  A function to attach a user process to the oss created shared memory
 */
int* attachSharedMemory() {
    const int BUFF_SZ = sizeof(int) * 2;

    int shm_key = ftok("oss.cpp", 0);
    if (shm_key == -1) {
        printf("User:... Error in ftok\n");
        exit(1);
    }

    int shm_id = shmget(shm_key, BUFF_SZ, 0700);
    if (shm_id == -1) {
        printf("User:... Error in shmget\n");
        exit(1);
    }

    int* clock = (int*)shmat(shm_id, nullptr, 0);
    if (clock == nullptr) {
        printf("User:... Error in shmat\n");
        exit(1);
    }

    return clock;
}


/*
 * A function to randomly determine the ending time of a user
 */
void determineEndingTime(int& s, int& ns) {
    //Initialize random engine generator
    std::random_device rd;
    std::mt19937 gen(rd());

    //Get new random seconds
    std::uniform_real_distribution<> dis(1, s);
    s = dis(gen);

    //Get new random nanoseconds
    if (ns != 0) {
        std::uniform_real_distribution<> dis2(1, ns);
        ns = dis2(gen);
    }
    else {
        std::uniform_real_distribution<> dis2(1, 999999999);
        ns = dis2(gen);
    }

    printf("User %d is now ending after %d second(s) and %d nanoseconds\n\n", getpid(), s, ns);
}
