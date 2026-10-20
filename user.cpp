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
    msgbuffer buf;
    msgbuffer rvcbuf;
    buf.mtype = getppid();
    int msqid = 0;
    key_t key;

    //Immediately return if not called with 3 arguments
    if (argc != 3) {
        cout << "User process must be called using 3 arguments" << endl;
        exit(1);
    }

    //Get a key for our message queue
    if ((key = ftok("msgq.txt", 1)) == -1) {
        cout << "User:... Error in ftok" << endl;
        exit(1);
    }

    //Create our message queue
    if ((msqid = msgget(key, PERMS)) == -1) {
        cout << "User:... Error in msgget" << endl;
        exit(1);
    }
    len = snprintf(buffer, sizeof(buffer),
                   "User %d has access to the queue\n\n", getpid());
    write(STDOUT_FILENO, buffer, len);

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
    double terminationTime = terminationSecs + terminationNano / 1e9;

    len = snprintf(buffer, sizeof(buffer),
                   "User...\tPID: %d\tPPID: %d\n"
                   "SysClockSecs: %d\t SysClockNano: %03d,%03d,%03d\n"
                   "TermTimeSecs: %d\t TermTimeNano: %03d,%03d,%03d\n"
                   "--Just Starting\n\n",
                   getpid(), getppid(), *sec, *nano / 1000000, *nano / 1000 % 1000, *nano % 1000,
                   terminationSecs, terminationNano / 1000000, terminationNano / 1000 % 1000, terminationNano % 1000);
    write(STDOUT_FILENO, buffer, len);


    /*
     *  Worker loop to send and receive messages until its termination time is reached
     */
    //Initialize random engine generator
    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_real_distribution<> dis(1, 5);
    int randomNumber = 0;
    double currentTime = *sec + *nano / 1e9;
    int timeQuanta = 0;

    while (true) {
        //Receive message from OSS
        timeQuanta = msgrcv(msqid, &rvcbuf, sizeof(msgbuffer), getpid(), 0);
        if (timeQuanta == -1) {
            cout << "User " << getpid() << " failed to receive message from OSS!" << endl;
            exit(1);
        }
        cout << "User " << getpid() << " received a time quanta of " << timeQuanta << endl << endl;

        //Check the clock
        currentTime = *sec + *nano / 1e9;

        //Determine if it is time to terminate
        if (currentTime > terminationTime)
            break;

        //Determine option 1 [80%] or option 2 [20%]
        // randomNumber = dis(gen);
        if (randomNumber == 3) {
            //Option 2... Send message back to OSS containing a partial positive value
            buf.mtype = getppid();
            buf.intData = (terminationTime - currentTime) * 1e9;
            if (msgsnd(msqid, &buf, sizeof(msgbuffer) - sizeof(long), 0) == -1) {
                cout << "User " << getpid() << " failed to send message to OSS!" << endl;
                exit(1);
            }
        } else {
            //Option 1... Send message back to OSS containing the whole positive value called with
            //Send message back to OSS
            buf.mtype = getppid();
            buf.intData = 1;
            if (msgsnd(msqid, &buf, sizeof(msgbuffer) - sizeof(long), 0) == -1) {
                cout << "User " << getpid() << " failed to send message to OSS!" << endl;
                exit(1);
            }
        }

        //Print out message statement
        len = snprintf(buffer, sizeof(buffer),
                       "User...\tPID: %d\tPPID: %d\n"
                       "SysClockSecs: %d\t SysClockNano: %03d,%03d,%03d\n"
                       "TermTimeSecs: %d\t TermTimeNano: %03d,%03d,%03d\n"
                       " message(s) sent since starting\n\n",
                       getpid(), getppid(), *sec, *nano / 1000000, *nano / 1000 % 1000, *nano % 1000,
                       terminationSecs, terminationNano / 1000000, terminationNano / 1000 % 1000,
                       terminationNano % 1000);
        write(STDOUT_FILENO, buffer, len);
    }


    /*
     *  Print out the last message after the allotted time has elapsed
     */
    len = snprintf(buffer, sizeof(buffer),
                   "User...\tPID: %d\tPPID: %d\n"
                   "SysClockSecs: %d\t SysClockNano: %03d,%03d,%03d\n"
                   "TermTimeSecs: %d\t TermTimeNano: %03d,%03d,%03d\n"
                   "--Terminating after sending final message to OSS after received messages\n\n",
                   getpid(), getppid(), *sec, *nano / 1000000, *nano / 1000 % 1000, *nano % 1000,
                   terminationSecs, terminationNano / 1000000, terminationNano / 1000 % 1000, terminationNano % 1000);
    write(STDOUT_FILENO, buffer, len);


    /*
     *  Send final termination message to OSS
     */
    buf.intData = 0;
    if (msgsnd(msqid, &buf, sizeof(msgbuffer) - sizeof(long), 0) == -1) {
        cout << "User " << getpid() << " failed to send message to OSS!" << endl;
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
        cout << "User:... Error in ftok" << endl;
        exit(1);
    }

    int shm_id = shmget(shm_key, BUFF_SZ, 0700);
    if (shm_id == -1) {
        cout << "User:... Error in shmget" << endl;
        exit(1);
    }

    int* clock = (int*)shmat(shm_id, nullptr, 0);
    if (clock == nullptr) {
        cout << "User:... Error in shmat" << endl;
        exit(1);
    }

    return clock;
}


/*
 * A function to randomly determine the ending time of a user
 */
void determineEndingTime(int &s, int &ns) {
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
    } else {
        std::uniform_real_distribution<> dis2(1, 999999999);
        ns = dis2(gen);
    }


    len = snprintf(buffer, sizeof(buffer),
                   "User %d is now ending after %d second(s) and %d nanoseconds\n\n", getpid(), s, ns);
    write(STDOUT_FILENO, buffer, len);
}