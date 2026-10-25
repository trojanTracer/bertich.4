/*
 * Created by Nicklaus Bertich on 10/20/26.
 */


/*
 *  Header Files
 */
#include <iostream>
#include <unistd.h>
#include <sys/wait.h>
#include <sys/shm.h>
#include <csignal>
#include <sched.h>
#include <sys/msg.h>
#include <deque>
using namespace std;


/*
 *  Function Prototypes
 */
void help();
int* createSharedMemory();
double incrementClock(int&, int&, int);
void deleteEntry(int, int&);
void launchUser(double, int, int);
void fillTable(pid_t, int, int);
void printTable(int, int, int);
void handler(int);
void printQueues();
void blockProcess(int, int, int);
int unblockProcess(int, int);
void printWait(int&, bool&);


/*
 *  Define the Process Control Table
 */
struct PCB {
    bool occupied;          //Boolean whether the spot is taken or not
    pid_t pid;              //Process id number
    int startSeconds;       //Simulated seconds of when the process starts... Estimate
    int startNano;          //Simulated nanoseconds of when the process starts.. Estimate
    int serviceTimeSecond;  //Total simulated seconds the process has been scheduled... Estimate
    int serviceTimeNano;    //Total simulated nanoseconds the process has been scheduled... Estimate
    int eventWaitSec;       //Simulated seconds until the process becomes unblocked
    int eventWaitNano;      //Simulated nanoseconds until the process becomes unblocked
    int blocked;            //Boolean whether the process is blocked or not
};


/*
 * Define a message buffer for OSS
 */
#define PERMS 0644

typedef struct msgbuffer {
    long mtype;
    int intData;
} msgbuffer;


/*
 *  Global Variables
 */
PCB processTable[20];    //Creates an array of process tables
int shm_id = -1;         //Shared memory id
int* CLOCK = nullptr;    //System clock pointer
string filename;         //The log file name variable
int msqid;               //ID of the message
FILE* outputFile;        //Pointer to the log file
deque<int> q0;           //Queue 0 with 25 ms time quanta. Holds the PID
deque<int> q1;           //Queue 1 with 50 ms time quanta. Holds the PID
deque<int> q2;           //Queue 2 with 100 ms time quanta. Holds the PID
int blocked[20];         //Array of blocked queue processes. Holds the PID
int logLines = 0;        //Hold the number of log lines
int overHeadTime[2];     //Hold the time OSS held the CPU [sec, ns]
int cpuTime[2];          //Hold the time a user process held the CPU [sec, ns]
int totalRunTimeSeconds, totalRunTimeNano;

//Change the normal block increment value here!!
int const CLOCKINCREMENT = 5e4; //50,000 nanoseconds


int main(int argc, char* argv[]) {
    //Used to hold and parse the command line arguments
    int option, proc = 0, simul = 0;
    double lifeTime = 0.0, iter = 0.0;


    /*
     *  Turn on alarm handler and set up alarm call
     */
    signal(SIGALRM, handler);
    signal(SIGINT, handler);
    alarm(1);

    /*
     *  Parse the command line arguments (-h -n -s -t -i)
     */
    //Check if no arguments are provided
    if (argc == 1) {
        printf("Use option -h for assistance\n");
        printf("Running oss with default arguments...\n");
    }

    while ((option = getopt(argc, argv, "hn:s:t:i:f:")) != -1) {
        switch (option) {
        case 'h':
            help();
            break;
        case 'n':
            proc = stoi(optarg);
            break;
        case 's':
            simul = stoi(optarg);
            break;
        case 't':
            lifeTime = stod(optarg);
            break;
        case 'i':
            iter = stod(optarg);
            break;
        case 'f':
            filename = optarg;
            break;
        default:
            printf("Use option -h for assistance\n");
            return 1;
            break;
        }
    }


    /*
     *  Input Validation
     */
    if (proc < 1 || proc > 20) {
        //Must be ran with a minimum of 1 process. Must not be ran with more than 20 processes.
        proc = 1;
    }
    if (simul < 1 || simul > 20) {
        //Must be ran with at least 1 process simultaneously. Must not be ran with more than 20 simultaneously.
        simul = 1;
    }
    if (lifeTime <= 0 || lifeTime > 20) {
        //Each user must for a positive amount of time. No user can run for more than 20 seconds.
        lifeTime = 0.5;
    }
    if (iter <= 0 || iter > 10) {
        //Interval has to be positive. Must not be more than 10 seconds
        iter = 0.2;
    }
    if (filename.empty()) {
        //No filename was provided
        filename = "output.txt";
    }


    /*
     *  Print starting parameters
     */
    cout << "OSS starting... \tPID: " << getpid() << "\tPPID: " << getppid() << endl;
    cout << "Called with:" << endl;
    cout << "-n " << proc << endl;
    cout << "-s " << simul << endl;
    cout << "-t " << lifeTime << endl;
    cout << "-i " << iter << endl;
    cout << "-f " << filename.c_str() << endl << endl;


    /*
     * Get a chunk of shared memory, initialize the clock, and open the file
     */
    CLOCK = createSharedMemory();
    int* sec = &CLOCK[0];
    int* nano = &CLOCK[1];
    *sec = *nano = 0;
    outputFile = fopen(filename.c_str(), "w");


    /*
     * Set-up the message queue for OSS
     */
    msgbuffer sndbuf;
    msgbuffer rcvbuf;
    key_t key;
    system("touch msgq.txt");

    // Get a key for our message queue
    if ((key = ftok("msgq.txt", 1)) == -1) {
        printf("Parent:... Error in ftok\n");
        signal(SIGTERM, handler);
    }

    // Create our message queue
    if ((msqid = msgget(key, PERMS | IPC_CREAT)) == -1) {
        printf("Parent:... Error in msgget\n");
        signal(SIGTERM, handler);
    }
    printf("OSS has created the message queue\n\n");


    /*
     *  Initially launch the limit number of processes
     */
    int count = 0; //Current number of processes running
    int total = 0; //Total number of processes that have launched

    //Launch the first user and fill PCB
    launchUser(lifeTime, *sec, *nano);
    incrementClock(*sec, *nano, 0);
    printTable(getpid(), *sec, *nano);
    count++;
    total++;

    //Determine the next launch time
    double nextLaunchTime = iter;

    //Continue launching until simul is reached abiding by the specified interval period
    while (count < simul && total < proc) {
        incrementClock(*sec, *nano, 0);
        fprintf(outputFile, "OSS: OSS spent %dns waiting to launch next process\n", CLOCKINCREMENT);

        if (*sec + *nano >= nextLaunchTime) {
            launchUser(lifeTime, *sec, *nano);
            incrementClock(*sec, *nano, 0);
            printTable(getpid(), *sec, *nano);
            count++;
            total++;

            //Update next launch window
            nextLaunchTime = *sec + *nano + iter;
        }
    }


    /*
     *  Continue to loop until until theres no more users to launch and all users have expired
     */
    //Calculate next time to print process table
    double printProcessTable = *sec + *nano + 0.5;

    int id = 0; //Hold the process id of next user to send message to
    int q = -1; //Hold the queue number that OSS is dispatching from
    int timeQuanta = 0;
    int index = 0;
    bool waitFlag = false;
    int waitTime = 0;

    while (total < proc || count > 0) {
        //Determine if a new user should be launched abiding by the rules
        if (count < simul && total < proc && *sec + *nano >= nextLaunchTime) {
            launchUser(lifeTime, *sec, *nano);
            incrementClock(*sec, *nano, 0);
            printTable(getpid(), *sec, *nano);
            count++;
            total++;

            //Update next launch window
            nextLaunchTime = *sec + *nano + iter;
        }


        //Determine if any blocked process should be changed to ready
        int const unblockFlag = unblockProcess(*sec, *nano);

        //Increment the clock
        if (unblockFlag && logLines < 10000) {
            fprintf(outputFile, "OSS: OSS spent %dns unblocking processes\n", CLOCKINCREMENT);
            logLines++;
            incrementClock(*sec, *nano, 0);
        }


        //Check if there is a process ready to run
        if (!q0.empty()) {
            id = q0.front();
            q0.pop_front();
            sndbuf.intData = 25;
            q = 0;
            if (waitFlag)
                printWait(waitTime, waitFlag);
        }
        else if (!q1.empty()) {
            id = q1.front();
            q1.pop_front();
            sndbuf.intData = 50;
            q = 1;
            if (waitFlag)
                printWait(waitTime, waitFlag);
        }
        else if (!q2.empty()) {
            id = q2.front();
            q2.pop_front();
            sndbuf.intData = 100;
            q = 2;
            if (waitFlag)
                printWait(waitTime, waitFlag);
        } else {
            waitFlag = true;
            waitTime += CLOCKINCREMENT;
            incrementClock(*sec, *nano, 0);
        }


        //There exists a process ready to run
        if (id != 0) {
            //Increment the processes schedule time in the process table
            for (auto& i : processTable) {
                if (i.pid == id)
                    break;
                index++;
            }
            processTable[index].serviceTimeNano += sndbuf.intData * 1e5;

            //Normalize clock when nanoseconds reaches/exceeds 1,000,000,000
            if (processTable[index].serviceTimeNano >= 1e9) {
                processTable[index].serviceTimeNano -= 1e9;
                processTable[index].serviceTimeSecond++;
            }

            //Send a message to the user process
            sndbuf.mtype = id;

            if (logLines < 10000) {
                fprintf(outputFile, "OSS: Dispatching process %d from q%d at time %d:%d\n", id, q, *sec,
                        *nano);
                fprintf(outputFile, "OSS: OSS spent %dns dispatching process %d\n", CLOCKINCREMENT, id);
                logLines += 2;
            }
            incrementClock(*sec, *nano, 0);

            printf("OSS sent process %d a time quanta of %.0fns\n", id, sndbuf.intData * 1e6);

            if (msgsnd(msqid, &sndbuf, sizeof(msgbuffer) - sizeof(long), 0) == -1) {
                printf("OSS failed to send message to user %d!\n", id);
                signal(SIGTERM, handler);
            }


            //Receive a message from the user process
            if (msgrcv(msqid, &rcvbuf, sizeof(msgbuffer) - sizeof(long), getpid(), 0) == -1) {
                printf("OSS failed to receive message from user %d!\n", id);
                signal(SIGTERM, handler);
            }
            timeQuanta = rcvbuf.intData;
            if (timeQuanta >= 0) {
                if (logLines < 10000) {
                    fprintf(outputFile, "OSS: Receiving that process with PID %d ran for %.0fns\n", id,
                            timeQuanta * 1e5);
                    logLines++;
                }
            }
            else {
                if (logLines < 10000) {
                    fprintf(outputFile, "OSS: Receiving that process with PID %d ran for %.0fns\n", id,
                            -timeQuanta * 1e5);
                    logLines++;
                }
            }
            printf("OSS received a message from user %d\n", id);


            //OSS determines what the user sent back
            if (timeQuanta == sndbuf.intData) {
                //User used its entire time quanta
                incrementClock(*sec, *nano, timeQuanta);


                //Putting process into next queue
                q++;

                if (q == 1) {
                    q1.push_back(id);
                    if (logLines < 10000) {
                        fprintf(outputFile, "OSS: Process %d used all of its time... Moving it to q1 queue\n", id);
                        logLines++;
                    }
                }
                else if (q == 2) {
                    q2.push_back(id);
                    if (logLines < 10000) {
                        fprintf(outputFile, "OSS: Process %d used all of its time... Moving it to q2 queue\n", id);
                        logLines++;
                    }
                }
                else {
                    q2.push_back(id);
                    if (logLines < 10000) {
                        fprintf(outputFile, "OSS: Process %d used all of its time... Keeping it in q2 queue\n", id);
                        logLines++;
                    }
                }

                printQueues();
            }
            else if (timeQuanta <= 0) {
                //User is going to terminate
                incrementClock(*sec, *nano, -timeQuanta);

                if (logLines < 10000) {
                    fprintf(outputFile, "OSS: User %d is planning to terminate\n", id);
                    logLines++;
                }
                printf("User %d is planning to terminate\n", id);

                wait(nullptr);
                deleteEntry(id, count);

                printQueues();
            }
            else {
                //User only used its partial time quanta and is going to block
                incrementClock(*sec, *nano, timeQuanta);

                if (logLines < 10000) {
                    fprintf(outputFile, "OSS: Process %d used only %.0fns and will block for %.0fns\n",
                        id, timeQuanta * 1e6, 200 * 1e6);
                    logLines++;
                }
                printf("At %d:%d user %d has planned to block until ", *sec, *nano, id);
                blockProcess(id, *sec, *nano);
            }


            //Reset id and index for next pass
            id = 0;
            index = 0;
        }


        //Output process table every half second of simulated time
        if (printProcessTable >= *sec + *nano) {
            printTable(getpid(), *sec, *nano);

            //Update next time interval
            printProcessTable = *sec + *nano + 0.5;
        }
    }


    /*
     *  Check if process table and queues are truly empty
     */
    bool tableFlag = false;
    for (auto& i : processTable)
        if (i.occupied)
            tableFlag = true;
    if (tableFlag) {
        printf("Process table is not empty!\n");
        signal(SIGTERM, handler);
    }
    if (!q0.empty() || !q1.empty() || !q2.empty()) {
        printf("Queues are not empty!\n");
        signal(SIGTERM, handler);
    }


    /*
     *  Determine statistics of CPU efficiency and print final summary
     */
    double cpuUtilization = (cpuTime[0] * 1e9 + cpuTime[1]) / (*sec * 1e9 + *nano);

    fprintf(outputFile, "\nOSS Terminating... \tPID: %d\tPPID: %d\n", getpid(), getppid());
    printf("\nOSS Terminating... \tPID: %d\tPPID: %d\n", getpid(), getppid());
    printf("%d user(s) were launched and terminated\n", total);

    fprintf(outputFile, "Syst clock ended at:  %.0fns\n", *sec * 1e9 + *nano);
    fprintf(outputFile, "Time OSS was on CPU:  %.0fns\n", overHeadTime[0] * 1e9 + overHeadTime[1]);
    fprintf(outputFile, "Time user was on CPU: %.0fns\n", cpuTime[0] * 1e9 + cpuTime[1]);
    fprintf(outputFile, "Total CPU utilization %.2f%%\n", cpuUtilization * 100);

    /*
     *  End of program
     */
    fclose(outputFile);
    shmdt(CLOCK);
    CLOCK = nullptr;
    shmctl(shm_id, IPC_RMID, nullptr);
    if (msgctl(msqid, IPC_RMID, nullptr) == -1) {
        printf("msgctl to get rid of queue in parent failed\n");
        exit(1);
    }
    return 0;
}


/*
 *  Function to print the entirety of the process table
 */
void printTable(int pid, int s, int ns) {
    int len;                  //Used along with the buffer
    static char buffer[4600]; //The buffer used to write into

    len = snprintf(buffer, sizeof(buffer),
                   "\nOSS PID: %d\t"
                   "SysClockSecs: %d\t"
                   "SysClockNano: %03d,%03d,%03d\n",
                   pid, s, ns / 1000000, ns / 1000 % 1000, ns % 1000);
    logLines++;

    len += snprintf(buffer + len, sizeof(buffer) - len, "-----Process Table-----\n"
                    "%-1s  %-4s  %-8s %-12s %-12s   %-18s   %-13s  %s %s %s\n",
                    "#", "Used", "PID", "StartS(est)", "StartN(est)", "ServiceTimeS(est)",
                    "ServiceTimeN(est)", "EventWaitS(est)", "EventWaitN(est)", "Blocked");
    logLines++;

    for (int i = 0; i < 20; i++) {
        if (processTable[i].occupied) {
            len += snprintf(buffer + len, sizeof(buffer) - len,
                            "%-1d  %-4d  %-8d %-12d %-12d   %-18d   %-18d %-15d %-15d %d\n",
                            i, processTable[i].occupied, processTable[i].pid, processTable[i].startSeconds,
                            processTable[i].startNano, processTable[i].serviceTimeSecond,
                            processTable[i].serviceTimeNano, processTable[i].eventWaitSec,
                            processTable[i].eventWaitNano, processTable[i].blocked);
            logLines++;
        }
    }
    len += snprintf(buffer + len, sizeof(buffer) - len, "\n");
    write(STDOUT_FILENO, buffer, len);
    if (logLines < 10000)
        fprintf(outputFile, "%s", buffer);
}


/*
 *  Function to fill the Process Control Block table
 */
void fillTable(pid_t ID, int startS, int startN) {
    //Find the first available process table slot
    int index = 0;
    while (processTable[index].occupied == true)
        index++;

    //Put information into first available process table slot
    processTable[index].occupied = true;
    processTable[index].pid = ID;
    processTable[index].startSeconds = startS;
    processTable[index].startNano = startN;

    processTable[index].serviceTimeSecond = 0;
    processTable[index].serviceTimeNano = 0;

    processTable[index].eventWaitSec = 0;
    processTable[index].eventWaitNano = 0;

    processTable[index].blocked = false;
}


/*
 *  Function that prints a helpful reminder of how to run this program
 */
void help() {
    cout << "The acceptable options and arguments are: " << endl;
    cout << "-h   \t    -> Displays this help message" << endl;
    cout << "-n ##\t    -> Specify the total number of processes to launch" << endl;
    cout << "-s ##\t    -> Specify the number of processes that can be running simultaneously" << endl;
    cout << "-t ##.##    -> Specify how long (in seconds) each user process run for" << endl;
    cout << "-i ##.##    -> Specify the minimum interval between user launches" << endl;
    cout << "-f   \t    -> Specify the file name to send OSS output" << endl;
    cout << "EXAMPLE USE CASE: \t ./oss -n 5 -s 2 -t 2.5 -i 0.4 -f output.txt" << endl;
}


/*
 *  Function to create a shared section of memory to be used by oss and user processes
 */
int* createSharedMemory() {
    const int BUFF_SZ = sizeof(int) * 2;

    int shm_key = ftok("oss.cpp", 0);
    if (shm_key == -1) {
        printf("Parent:... Error in ftok\n");
        exit(1);
    }

    shm_id = shmget(shm_key, BUFF_SZ, 0700 | IPC_CREAT);
    if (shm_id == -1) {
        printf("Parent:... Error in shmget\n");
        exit(1);
    }

    int* clock = (int*)shmat(shm_id, nullptr, 0);
    if (clock == nullptr) {
        printf("Parent:... Error in shmat\n");
        exit(1);
    }

    return clock;
}


/*
 *  Function to increment the clock
 *  Adjust the incrementation value in this function
 */
double incrementClock(int& seconds, int& nanoseconds, int user) {
    if (user == 0) {
        //User == 0 is OSS running on the CPU
        nanoseconds += CLOCKINCREMENT;
        overHeadTime[1] += CLOCKINCREMENT;
    }
    else {
        //User != 0 is a user process running on the CPU
        nanoseconds += user * 1e5;
        cpuTime[1] += user * 1e5;
    }


    //Normalize clock when nanoseconds reaches/exceeds 1,000,000,000
    if (nanoseconds >= 1e9) {
        nanoseconds -= 1e9;
        seconds++;
    }

    if (overHeadTime[1] >= 1e9) {
        overHeadTime[1] -= 1e9;
        overHeadTime[0]++;
    }

    if (cpuTime[1] >= 1e9) {
        cpuTime[1] -= 1e9;
        cpuTime[0]++;
    }

    return seconds + nanoseconds / 1e9;
}


/*
 *  Function to delete an entry in the process table
 */
void deleteEntry(int id, int& count) {
    int index = 0;

    //Find the index of the PID entry in the process table
    while (processTable[index].pid != id)
        index++;

    //Clear/free the PCB slot
    processTable[index].occupied = false;
    processTable[index].pid = 0;
    processTable[index].startSeconds = 0;
    processTable[index].startNano = 0;
    processTable[index].serviceTimeSecond = 0;
    processTable[index].serviceTimeNano = 0;
    processTable[index].eventWaitSec = 0;
    processTable[index].eventWaitNano = 0;
    processTable[index].blocked = false;

    count--;
}


/*
 *  Function to launch a user process
 */
void launchUser(double lifeTime, int seconds, int nanoseconds) {
    int lifeSeconds = static_cast<int>(lifeTime);
    int lifeNanoseconds = static_cast<int>((lifeTime - lifeSeconds) * 1e9);

    //Fork the oss process into a new user process
    pid_t userpid = fork();

    if (userpid == 0) {
        const string arg0 = "./user";
        const string arg1 = to_string(lifeSeconds);
        const string arg2 = to_string(lifeNanoseconds);

        execlp(arg0.c_str(), arg0.c_str(), arg1.c_str(), arg2.c_str(), (char*)0);
    }
    else if (userpid > 0) {
        //Attempt to get the parent to yield the cpu
        sched_yield();
    }
    else {
        cout << stderr << "\tExec failed, terminating..." << endl;
        signal(SIGTERM, handler);
    }

    //Each newly launched process gets put into the q0
    if (logLines < 10000) {
        fprintf(outputFile, "OSS: Generating process with PID %d and putting it in q0 at time %d:%d\n", userpid,
                seconds,
                nanoseconds);
        fprintf(outputFile, "OSS: OSS spent %dns launching a new process\n", CLOCKINCREMENT);
        logLines++;
    }
    q0.push_back(userpid);
    printQueues();

    fillTable(userpid, seconds, nanoseconds);
}


/*
 *  Function to kill all user processes in the process table and free up shared memory
 */
void handler(int sig) {
    printf("\n\n*** Process Termination ***\n");

    //Send kill signal to all users in the process table
    for (auto& i : processTable)
        if (i.occupied)
            kill(i.pid, sig);

    //Free up the shared memory
    shmdt(CLOCK);
    CLOCK = nullptr;
    shmctl(shm_id, IPC_RMID, nullptr);

    //Get rid of message queue
    if (msgctl(msqid, IPC_RMID, nullptr) == -1)
        printf("msgctl to get rid of queue in parent failed\n");

    //Close the log file
    fclose(outputFile);

    exit(1);
}


/*
 *  Function to print the three queues and the blocked list
 */
void printQueues() {
    if (logLines < 10000) {
        fprintf(outputFile, "\nOSS: q0[");
        for (int i : q0) {
            fprintf(outputFile, "%d,", i);
        }

        fprintf(outputFile, "]\tq1[");
        for (int i : q1) {
            fprintf(outputFile, "%d,", i);
        }

        fprintf(outputFile, "]\tq2[");
        for (int i : q2) {
            fprintf(outputFile, "%d,", i);
        }

        fprintf(outputFile, "]\tblocked[");
        for (int i = 0; i < 20; i++) {
            if (blocked[i] != 0)
                fprintf(outputFile, "%d,", blocked[i]);
        }

        fprintf(outputFile, "]\n\n");
        logLines++;
    }
}


/*
 *  Function to update process table for a blocked process
 */
void blockProcess(int id, int s, int n) {
    int index = 0;

    //Find the index of the PID entry in the process table
    while (processTable[index].pid != id)
        index++;

    processTable[index].blocked = 1;
    processTable[index].eventWaitSec = s;
    processTable[index].eventWaitNano = n + 200 * 1e6;

    //Normalize clock when nanoseconds reaches/exceeds 1,000,000,000
    if (processTable[index].eventWaitNano >= 1e9) {
        processTable[index].eventWaitNano -= 1e9;
        processTable[index].eventWaitSec++;
    }

    //Put blocked process into the queue
    blocked[index] = id;

    printf("%d:%d\n", processTable[index].eventWaitSec, processTable[index].eventWaitNano);

    printQueues();
}


/*
 *  Function to go through process table and and unblock processes that need to be unblocked
 */
int unblockProcess(int s, int n) {
    int flag = 0;

    for (int i = 0; i < 20; i++) {
        if (processTable[i].occupied && processTable[i].blocked) {
            if (s > processTable[i].eventWaitSec || s == processTable[i].eventWaitSec &&
                n >= processTable[i].eventWaitNano) {
                printf("OSS is unblocking process %d at %d:%d\n", processTable[i].pid, s, n);
                if (logLines < 10000) {
                    fprintf(outputFile, "OSS: Process %d has become unblocked\n", processTable[i].pid);
                    fprintf(outputFile, "OSS: Moving process %d from the blocked queue to q0\n", processTable[i].pid);
                    logLines++;
                }
                processTable[i].blocked = 0;
                processTable[i].eventWaitSec = 0;
                processTable[i].eventWaitNano = 0;

                //Put the process in q0 and remove from the blocked queue
                q0.push_back(processTable[i].pid);
                blocked[i] = 0;
                flag = 1;
            }
        }
    }
    if (flag)
        printQueues();

    return flag;
}


/*
 *  Function to print the total time OSS spent waiting to dispatch a process
 */
void printWait(int& time, bool& flag) {
    if (logLines < 10000) {
        fprintf(outputFile, "OSS: OSS spent a total of %dns waiting to dispatch a process\n", time);
        logLines++;
    }

    //Unset flag and time
    time = 0;
    flag = false;
}