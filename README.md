# Operating Systems – Project 4: CPU Scheduling and Multilevel Feedback Queues (MLFQ)

## Project Information

| Attribute | Details |
|---|---|
| Author | Nicklaus Bertich |
| Date Started | October 20, 2026 |
| Course | CMP SCI 4760 – Operating Systems |
| Development Environment | CLion |
| Target Environment | Linux |
| Programming Language | C++ |
| Scripting Language | Bash |
| Build System | Makefile |
| Version Control | Git |

## Project Overview

This project extends the operating system simulator developed in previous projects by implementing a Multilevel Feedback Queue (MLFQ) CPU scheduling algorithm.

The operating system simulator (`oss`) dynamically manages multiple child processes (`user`) through three priority-based scheduling queues. Each queue provides a different time quantum, allowing process priority to be adjusted according to execution behavior.

Processes may consume their entire allocated time quantum, become blocked due to a simulated I/O interruption, or terminate upon satisfying their execution requirements.

The system incorporates message-based interprocess communication, simulated clock management, process state transitions, scheduling overhead, CPU utilization statistics, and detailed execution logging.

Automated regression testing was also incorporated to identify intermittent execution failures and evaluate system reliability.

## Project Purpose

The purpose of this project is to simulate CPU scheduling within an operating system through the implementation of a Multilevel Feedback Queue (MLFQ) scheduling algorithm.

Building upon the process management and interprocess communication mechanisms established in previous projects, the operating system simulator dynamically assigns processes to three priority queues with varying time quantum allocations based on process execution behavior.

Additionally, the project demonstrates process state transitions, priority adjustment, simulated I/O interruptions, blocked process management, and CPU time allocation.

The simulated system clock accounts for process execution, scheduling overhead, and CPU idle time. Detailed system logging and performance statistics are incorporated to evaluate scheduling behavior and overall CPU utilization.

## Key Features

- Multilevel Feedback Queue (MLFQ) CPU scheduling.
- Three priority-based scheduling queues.
- Variable time quantum allocations.
- Round-robin scheduling within individual priority queues.
- Dynamic process priority adjustment.
- Simulated process state transitions.
- Randomized process execution requirements.
- Simulated I/O interruptions.
- Blocked process management and recovery.
- Bidirectional interprocess communication using System V message queues.
- Centralized simulated system clock maintained in shared memory.
- Process management using Process Control Blocks (PCBs).
- Scheduling overhead and CPU idle time tracking.
- CPU utilization statistics.
- Detailed scheduling and execution logging.
- Automated regression testing using Bash.
- Signal-based termination and IPC resource cleanup.

## System Architecture

The project consists of two primary executables, a shared memory segment, a System V message queue, and multiple scheduling queues.

### OSS – Operating System Simulator

The `oss` executable acts as the central operating system simulator and CPU scheduler.

Its responsibilities include:

- Parsing command-line arguments.
- Allocating and initializing shared memory.
- Creating and managing the message queue.
- Maintaining the simulated system clock.
- Creating and launching child processes.
- Maintaining Process Control Blocks.
- Managing priority-based ready queues.
- Managing blocked processes.
- Selecting eligible processes for execution.
- Allocating time quanta based on process priority.
- Processing execution responses from child processes.
- Adjusting process priorities.
- Tracking scheduling overhead and CPU idle time.
- Recording system activity.
- Calculating CPU utilization.
- Terminating child processes and releasing IPC resources.

### User – Child Process

The `user` executable represents an individual process operating within the simulated environment.

Each child process is responsible for:

- Receiving its execution requirements.
- Attaching to shared memory.
- Accessing the message queue.
- Waiting for a scheduling message from OSS.
- Receiving an assigned time quantum.
- Simulating CPU execution.
- Determining whether to consume its entire time quantum, become blocked, or terminate.
- Returning execution information to OSS.
- Terminating when its execution requirements have been satisfied.

Child processes simulate CPU execution by calculating and reporting time consumption rather than performing computational workloads for the duration of their assigned time quantum.

## Scheduling Algorithm

### Multilevel Feedback Queue (MLFQ)

The scheduling algorithm consists of three ready queues with different priority levels and time quantum allocations.

| Queue | Priority | Time Quantum | Time Quantum (ns) |
|---|---|---:|---:|
| Q0 | Highest | 25 ms | 25,000,000 |
| Q1 | Intermediate | 50 ms | 50,000,000 |
| Q2 | Lowest | 100 ms | 100,000,000 |

Newly created processes are placed in Q0.

During each scheduling decision, OSS selects the process at the front of the highest-priority nonempty queue.

Processes within the same priority queue are scheduled in a round-robin manner.

### Dynamic Priority Adjustment

Process priority is adjusted according to execution behavior.

| Process Behavior | Scheduling Decision |
|---|---|
| Newly created process | Insert at the back of Q0 |
| Consumes entire Q0 time quantum | Demote to Q1 |
| Consumes entire Q1 time quantum | Demote to Q2 |
| Consumes entire Q2 time quantum | Return to the back of Q2 |
| Experiences an I/O interruption | Move to the blocked queue |
| Completes an I/O interruption | Return to the back of Q0 |
| Terminates | Remove from the system |

This approach provides shorter scheduling intervals for higher-priority processes while allowing lower-priority processes to execute for longer periods.

### Scheduling Flow

The scheduler follows a recurring execution cycle:

1. Determine whether a new process should be launched.
2. Update the process table when a process is created.
3. Examine blocked processes and determine whether any are ready to resume execution.
4. Select a process from the highest-priority nonempty ready queue.
5. Send the selected process its assigned time quantum.
6. Receive the process execution response.
7. Advance the simulated system clock.
8. Update process metadata and scheduling statistics.
9. Move the process to the appropriate queue or remove it from the system.
10. Repeat until all processes have completed.

Only one process occupies the simulated running state at any given time.

## Process State Management

The simulator manages several process states throughout execution.

| State | Description |
|---|---|
| New | Process has been created and is entering the system |
| Ready | Process is waiting in a scheduling queue |
| Running | Process has been selected and assigned a time quantum |
| Blocked | Process is waiting for a simulated I/O event |
| Terminated | Process has completed execution and is removed from the system |

### Process State Transitions

```text
New ──────────────> Ready
                      |
                      v
                   Running ────────> Terminated
                    |   |
                    |   v
                    | Blocked
                    |   |
                    v   v
                     Ready
```

Processes transition between these states according to scheduling decisions, time quantum consumption, simulated I/O events, and termination conditions.

### Blocked Process Management

Each scheduled process has a 20% probability of experiencing a simulated I/O interruption when it has not otherwise satisfied its execution requirements.

When a process becomes blocked:

1. The process consumes a randomly determined portion of its assigned time quantum.
2. The process reports its consumed CPU time to OSS.
3. OSS calculates the process's unblock time.
4. The process is placed in the blocked queue.
5. The process remains blocked for 200 simulated milliseconds.
6. Once the unblock time is reached, the process is returned to Q0.

This mechanism simulates the behavior of processes that temporarily relinquish the CPU while waiting for I/O operations.

### Queue Implementation

The scheduling queues are implemented using the C++ Standard Library `std::deque` container.

Initially, the implementation utilized `std::queue`. However, its restricted interface did not provide the iterator access necessary for certain queue management operations.

The transition to `std::deque` provided greater flexibility through:

- Efficient insertion and removal at either end.
- Sequential traversal using iterators.
- Access to individual queue elements.
- Flexible scheduling and blocked process management.
- Improved queue inspection and logging.

## Interprocess Communication

OSS and its child processes communicate through a System V message queue.

The message queue provides a mechanism for dispatching processes, allocating time quanta, and receiving execution results.

| System Call | Purpose |
|---|---|
| `msgget()` | Creates or accesses a message queue |
| `msgsnd()` | Sends scheduling and execution messages |
| `msgrcv()` | Receives scheduling and execution messages |
| `msgctl()` | Performs message queue control and removal operations |

### Message-Based Scheduling

OSS sends an integer representing the assigned time quantum in nanoseconds to the selected process.

The process responds with an integer representing its simulated execution behavior.

| Response | Interpretation |
|---|---|
| Positive value equal to the assigned quantum | Process consumed its entire time quantum |
| Positive value smaller than the assigned quantum | Process consumed part of its time quantum and became blocked |
| Negative value | Process terminated after consuming the absolute value of the reported CPU time |
| Zero | Process terminated without consuming additional CPU time |

For example, if OSS assigns a time quantum of 25,000,000 nanoseconds:

| Response | Result |
|---|---|
| `25000000` | Entire time quantum consumed |
| `10000000` | Process blocked after consuming 10 ms |
| `-5000000` | Process terminated after consuming 5 ms |
| `0` | Process terminated without consuming additional CPU time |

The explicit handling of zero as a termination response was introduced to resolve an intermittent communication deadlock discovered during testing.

## Shared Memory – Simulated System Clock

The simulated system clock remains accessible to OSS and all active child processes through shared memory.

| Component | Description |
|---|---|
| Seconds | Number of elapsed simulated seconds |
| Nanoseconds | Fractional component of simulated time |

Unlike previous projects, the simulated clock is advanced according to specific system activities rather than a fixed increment per iteration.

Clock advancement accounts for:

- CPU time consumed by scheduled processes.
- Scheduling and dispatch overhead.
- Process table updates.
- Queue management operations.
- Blocked process recovery.
- CPU idle time.

OSS maintains exclusive responsibility for modifying the simulated system clock.

This approach provides a more representative simulation of operating system activity and CPU utilization.

## Process Control Blocks (PCBs)

OSS maintains a process table containing Process Control Blocks that store scheduling-related information.

Each PCB tracks information such as:

| Field | Description |
|---|---|
| Occupied | Indicates whether the process table entry is in use |
| PID | Process identifier |
| Start Seconds | Simulated seconds at process creation |
| Start Nanoseconds | Simulated nanoseconds at process creation |
| Service Time Seconds | Accumulated simulated CPU service time in seconds |
| Service Time Nanoseconds | Accumulated simulated CPU service time in nanoseconds |
| Event Wait Seconds | Scheduled unblock time in seconds |
| Event Wait Nanoseconds | Scheduled unblock time in nanoseconds |
| Blocked | Indicates whether the process is waiting for an event |

The process table provides the information necessary to manage process execution, scheduling decisions, blocked process recovery, and resource reclamation.

## CPU Utilization and Performance Statistics

The simulator tracks CPU execution time and total simulated system time to evaluate scheduling efficiency.

CPU utilization is calculated using the following relationship:

```text
CPU Utilization (%) = (Total Process CPU Time / Total Simulated System Time) × 100
```

Total simulated system time includes productive process execution, operating system overhead, and idle time.

| Metric | Description |
|---|---|
| CPU Service Time | Time consumed by scheduled processes |
| Scheduling Overhead | Time attributed to scheduling and dispatch operations |
| CPU Idle Time | Time during which no process is ready for execution |
| Total Simulated Time | Total elapsed time within the simulated environment |
| CPU Utilization | Percentage of simulated time spent executing processes |

These statistics provide insight into scheduling behavior and the relationship between productive execution and operating system overhead.

## System Logging

OSS records detailed scheduling and execution information to standard output and a configurable log file.

Logged information includes:

- Process creation events.
- Process table contents.
- Ready queue contents.
- Blocked queue contents.
- Scheduling decisions.
- Process dispatch events.
- Assigned time quanta.
- CPU time consumed by processes.
- Process priority adjustments.
- Process blocking and unblocking events.
- Process termination events.
- Scheduling overhead.
- CPU idle time.
- Final CPU utilization statistics.

An additional logging optimization consolidates consecutive periods of CPU inactivity into a single log entry, reducing unnecessary output while preserving relevant timing information.

## Operating System Concepts

| Concept | Application |
|---|---|
| CPU Scheduling | Selecting processes for simulated CPU execution |
| Multilevel Feedback Queues | Dynamically adjusting process priorities |
| Round-Robin Scheduling | Rotating processes within individual priority queues |
| Time Quantum | Allocating bounded CPU execution intervals |
| Process State Management | Managing ready, running, blocked, and terminated processes |
| I/O Interruptions | Simulating temporary process blocking |
| Interprocess Communication | Coordinating execution through shared memory and message queues |
| Process Synchronization | Exchanging scheduling and execution messages |
| Process Control Blocks | Maintaining scheduling-related process metadata |
| Simulated Time | Accounting for CPU execution and operating system activity |
| CPU Utilization | Measuring productive execution relative to total simulated time |
| Scheduling Overhead | Accounting for operating system management operations |
| Deadlock | Identifying and resolving indefinite communication waits |
| Resource Management | Allocating and releasing IPC resources |
| Automated Testing | Evaluating reliability through repeated execution |
| System Logging | Recording scheduling behavior and execution statistics |

## Compilation

Compile the project by executing the following command from the project directory:

```bash
make
```

The Makefile generates the following executables:

- `oss` – Central operating system simulator and CPU scheduler.
- `user` – Child process executable.

To remove generated executables and object files:

```bash
make clean
```

## Execution

### Command-Line Syntax

```bash
./oss [-h] [-n proc] [-s simul] [-t timelimit] [-i interval] [-f logfile]
```

### Command-Line Arguments

| Argument | Description |
|---|---|
| `-h` | Displays the help message |
| `-n` | Total number of child processes to launch |
| `-s` | Maximum number of simultaneously active child processes |
| `-t` | Upper bound for randomized process CPU execution requirements, in simulated seconds |
| `-i` | Minimum simulated time between process launches, in seconds |
| `-f` | Specifies the system log file |

### Example Execution

```bash
./oss -n 3 -s 2 -t 4.3 -i 0.6 -f log.txt
```

This configuration instructs OSS to:

- Launch a total of three child processes.
- Allow no more than two child processes to remain active simultaneously.
- Generate randomized CPU execution requirements with an upper bound of 4.3 simulated seconds.
- Enforce a minimum simulated interval of 0.6 seconds between process launches.
- Schedule processes using the Multilevel Feedback Queue algorithm.
- Record system activity in `log.txt`.
- Report CPU utilization upon completion.

## Project Challenges and Solutions

### Message Queue Return Value Interpretation

**Challenge**

During initial message queue testing, child processes consistently reported a
