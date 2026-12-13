# ChronoGuard X software requirements specification

## Purpose and scope

ChronoGuard X mediates motion commands for a simulated autonomous mobile robot on QNX OS 8.0. The command producer represents an external planner. The supervisor owns the simulated actuator, checks signed requests, and evaluates local sensor state. The demonstration uses one producer and one supervisor process on the same QNX x86-64 guest.

## Interface and dependencies

| Interface | Contract |
| --- | --- |
| Command IPC | A fixed 77-byte packet contains a 4-byte format marker, 16-byte session ID, 8-byte sequence, 8-byte monotonic issue time in milliseconds, 4-byte lifetime in milliseconds, 1-byte action, 4-byte speed in mm/s, and a 32-byte HMAC-SHA256 tag. Multibyte integers use big-endian order. |
| Reply | A QNX message reply carries the decision. The supervisor rejects malformed requests and messages from a process other than the paired producer. |
| Status | The demo exposes read-only speed, simulated obstacle state, last watchdog intervention, and timing counters. Status requests leave command counters unchanged. |
| Machine interface | The supervisor reads sensor and interlock state and writes the simulated speed. |
| Platform | QNX OS 8.0 x86-64 in QEMU. Build with QNX SDP 8.0, `q++ -Vgcc_ntox86_64`, C++17, and OpenSSL 3 `libcrypto`. |

## Functional requirements and verification

| ID | Requirement | Verification in this release |
| --- | --- | --- |
| FR-01 | The supervisor shall authenticate signed command bytes and require the current session ID. | `tampered`, `wrong-session`, `--verify` |
| FR-02 | The supervisor shall reject future-issued or expired commands and lifetimes outside 1–1,000 ms. | `future`, `expired`, `invalid-ttl`, live `expire` |
| FR-03 | The supervisor shall reject duplicate or out-of-order sequence numbers. A fresh authenticated command consumes its sequence before action and safety policy evaluation. | `replay`, `rejected-replay`, `--ipc-benchmark` |
| FR-04 | The supervisor shall accept `Stop` with a speed of zero and restrict positive motion requests to 1–1,000 mm/s in the simulator. | `safe`, `stop`, `unknown-action`, `overspeed` |
| FR-05 | The supervisor shall gate motion on a closed interlock, healthy sensors, telemetry aged under 100 ms, a clear path, and an inactive emergency stop. It shall reject future-dated telemetry. | `interlock`, `sensor-fault`, `stale-telemetry`, `obstacle`, `estop` |
| FR-06 | The supervisor shall stop active simulated motion when the lease expires or the safety conditions cease to hold. It shall require a new accepted motion command to resume. | `watchdog`, `watchdog-obstacle`, `--verify`, live `move 500` and `status` |
| FR-07 | The QNX supervisor shall service the watchdog when the producer sends no messages. | `--verify` checks the full stop before the next status request for both a simulated obstacle and an expired lease. |
| FR-08 | The program shall expose simulated speed, stop reasons and timing, and distinct producer and supervisor process IDs in the IPC demo. | `--showcase`, live `status` and `timing` |

## Timing and security requirements

| ID | Requirement | Verification and scope |
| --- | --- | --- |
| NFR-01 | The application shall apply a millisecond-resolution 5 ms decision gate before actuation for commands reaching that stage. | The `decision-deadline` case injects a clock delay and verifies the rejection and stopped speed. |
| NFR-02 | The QNX receive loop shall set a 10 ms receive timeout to service its watchdog during IPC inactivity. | `--verify` checks watchdog autonomy. `--showcase` reports observed stop delays. Actual wake-up timing depends on scheduling. |
| NFR-03 | The demo shall generate a fresh session ID and HMAC key per run and compare authentication tags with OpenSSL's constant-time comparison. | Inspect `demo_peer.cpp` and `authenticator.cpp`. The demo producer and supervisor share credentials established at startup. |
| NFR-04 | The benchmark shall record command round-trip p50, p95, p99, and maximum time, and report the maximum supervisor processing time. | `--ipc-benchmark` checks 401 decisions and final simulated speed of zero. The result characterizes the observed emulated run. |

## Deployment boundaries

The prototype assumes a trusted supervisor process and trusted local telemetry. The demo producer holds the shared HMAC key. Machine state and actuation are simulated. A hardware deployment would need independently specified equipment limits, fault handling, key lifecycle and process isolation, and hardware timing and safety validation.
