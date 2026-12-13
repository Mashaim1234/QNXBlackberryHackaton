# ChronoGuard X

A QNX command firewall that checks who sent a robot command, whether it arrived on time, and whether the robot can safely execute it.

| Devpost field | Suggested entry |
| --- | --- |
| Category | Robotics & Medical |
| Built with | C++17, QNX SDP 8.0, QNX OS 8.0, QNX native IPC, OpenSSL 3, QEMU |
| Source repository | [ChronoGuard X on GitHub](https://github.com/Mashaim1234/QNXBlackberryHackaton) |
| Git clone URL | `https://github.com/Mashaim1234/QNXBlackberryHackaton.git` |
| Demonstration video | [ChronoGuard X on YouTube](https://youtu.be/6MTcuxIlZj0) |

## Problem

An autonomous mobile robot can receive a motion command that was altered, repeated, or delivered after its useful lifetime. Even a genuine, timely command can become unsafe if an obstacle enters its path after motion begins. A command producer, including an AI planner, needs a supervisor that can evaluate current conditions and stop motion on its own.

## What it does

ChronoGuard X puts a C++ supervisor between a command producer and a simulated mobile robot. The supervisor verifies the command's HMAC-SHA256 tag and session, checks its timestamp and sequence, and enforces a speed limit and machine-state rules. It then returns a reasoned decision to the producer. The simulator shows the resulting speed and latest watchdog intervention.

An accepted move grants a time-limited authorization. The watchdog stops simulated motion if the authorization expires or if fresh telemetry reports an unsafe condition. After the path clears, a new valid command is needed to move again. The live console lets judges reproduce tampering, expiration, replay, and an obstacle-triggered stop.

## How it uses QNX

We cross-compiled with QNX SDP 8.0 on Ubuntu and ran the compiled program on x86-64 QNX OS 8.0 inside QEMU. `chronoguard-x/src/qnx_ipc_demo.cpp` uses native QNX channels and `MsgSend`, `MsgReceive`, and `MsgReply` to separate command production from supervision. `TimerTimeout` lets the supervisor service the watchdog during producer silence. The showcase displays the distinct process IDs, the supervisor's decisions, and the simulated stop.

## What we verified

The 19 built-in scenarios passed. The two-process check verified QNX IPC and the autonomous watchdog. The timing check confirmed an obstacle stop and a lease-expiry stop before the producer made its next status request. In the 401-command benchmark, 101 commands were accepted and 300 were rejected as expired, tampered, or replayed. The simulator ended at 0 mm/s. The program reports latency percentiles for the QNX 8.0 in QEMU environment.

## Scope and next step

This is a robot simulation. It demonstrates the boundary where an autonomy stack could hand commands to a supervisor. A future hardware version would need a real sensor and actuator integration, separate key provisioning, and system-specific timing and safety validation. Development used AI-assisted coding and documentation, with QNX runtime validation by the team.

The repository README provides build and demo commands. `docs/SRS.md` contains the software requirements and their verification checks.
