# Final Project: High-Concurrency Client-Server Network Service System

## I. Project Goals

Develop a client-server network system with high-concurrency processing capability, a custom communication protocol, and fault-tolerance mechanisms. The main goal is to demonstrate mastery of low-level operating system mechanisms (processes/threads/inter-process communication) and software architecture design capability.

## II. Technical Specifications

Client (stress testing and simulation):

* Must use a multi-threaded architecture.
* Must be capable of stress testing, able to simulate at least 100 concurrent connections sending requests to the server to verify the server's load capacity.
* Bonus item: provide latency and throughput statistics.

Server (core service):

* Must use a multi-process architecture to handle connections (e.g., Preforking or Master-Worker pattern).
* Must implement IPC (Inter-Process Communication) mechanisms (e.g., Shared Memory, Message Queue, Pipe, Unix Domain Socket) for data exchange or state synchronization between processes (e.g., counting total service requests, managing shared cache data).

Communication protocol (protocol design):

* Strictly prohibited from using existing application-layer protocols such as HTTP or WebSocket.
* Must define its own application-layer protocol and explicitly specify the Payload structure (including Header and Body).
* Example structure: [Packet Length (4 bytes)] + [OpCode (2 bytes)] + [Checksum] + [Data Content].

Architecture design (software architecture):

* Modularization and library packaging: common functionality (e.g., Socket wrapper, protocol parsing, logging system) must be packaged as static libraries (`.a`) or dynamic libraries (`.so`), shared by the client and server.

## III. Service Scenarios (choose one or define your own)

The server must provide a service with real business logic. Examples:

* Image processing service: the client sends binary image files; the server hands the images to worker processes via IPC for filter application or recognition processing, then returns the results.
* Real-time transaction system: simulate bank deposits and withdrawals. When multiple processes access account balances concurrently, IPC and locking mechanisms must be used to ensure data consistency (ACID).
* IoT/map state synchronization: multiple clients upload location coordinates; the server aggregates these coordinates and broadcasts updates to other clients.

## IV. Security and Reliability (Quality Attributes)

The design rationale must be explained in the documentation, and runtime screenshots must be provided as evidence.

Security (choose at least one, not limited to):

* Integrity check: add a checksum or CRC (Cyclic Redundancy Check) mechanism to packets to prevent transmission errors.
* Encryption: implement simple encryption on the payload (e.g., XOR, AES) to prevent plaintext transmission.
* Authentication: implement a simple login handshake process.

Reliability (choose at least one, not limited to):

* Keep-Alive/Heartbeat: detect disconnections and support automatic reconnection.
* Graceful Shutdown: ensure the server can safely shut down all processes and release IPC resources when receiving a system signal (e.g., SIGINT).
* Timeout Handling: handle scenarios such as network congestion or server busy states (request timeout).

## V. Teamwork and Submission Requirements

Individual contribution: each team member must be responsible for developing at least one functional module (specify the division of work in README).

Version control: source code must be hosted on GitHub.

Build system: the project must include a Makefile (or CMakeLists.txt) to facilitate compilation and testing by the instructor/TA.
