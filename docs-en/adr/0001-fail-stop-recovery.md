# ADR-0001: Fail-Stop Recovery for Interrupted Transactions

- Status: Accepted
- Date: 2026-12-12

## Background

The server uses a multi-process architecture: the master process creates shared memory and the listener, and forks multiple server processes to handle connections. If a server process dies during a transaction, shared memory may be left in a state where "the WAL has been written but the state has only been partially applied." At that point, letting other processes continue serving would require deciding whether to complete or roll back the interrupted transaction and handling the robust mutex's `EOWNERDEAD`.

Full ACID requires recoverability after a crash, with no duplicate debits or partial transfers.

## Decision

Adopt fail-stop recovery:

1. The master process supervises all server processes; upon receiving `SIGCHLD` or detecting an unexpected exit, it stops the remaining server processes.
2. The master stops accepting new connections and waits for or forcibly terminates existing server processes.
3. The master reloads the snapshot, replays records in the WAL that were fully committed, and ignores an incomplete tail.
4. The master rebuilds the shared memory state, re-forks server processes, and resumes service.

The transaction commit rule remains unchanged: the WAL record is written first and `fdatasync`ed, applied to shared memory only after it succeeds, and only then is the ACK returned.

## Consequences

- Correctness is easy to verify: there is only one recovery path, so there is no need to handle the many intermediate states of "continuing service after a single process dies."
- Service is briefly interrupted: from detecting a death until rebuilding finishes, clients receive connection errors or timeouts and must retry themselves.
- The master must be reliable: the master must not die during a transaction or recovery; a master failure is treated as a failure of the entire service and is restarted by an external supervisor (Docker restart policy or systemd).
- Crash tests are required: send `kill -9` before the WAL write, after `fdatasync`, while applying to shared memory, and before returning the ACK, and verify recovery results and idempotency.
- Clients must carry `(client_id, request_id)`; on retry, the server returns the cached result without executing the transaction again.

## Rejected Alternatives

**Idempotent redo / rollback**: the next server process to acquire the robust mutex completes or rolls back the interrupted transaction based on the WAL and per-account `last_txid`, without service interruption. This alternative offers better availability, but requires handling more intermediate states, lock owner death, partial application, and concurrent recovery, with high implementation and testing costs. If future requirements change to continuous service, re-evaluate with a new ADR.
