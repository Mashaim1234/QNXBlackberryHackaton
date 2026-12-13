# ChronoGuard X

**A QNX command firewall for a simulated autonomous mobile robot.** ChronoGuard X evaluates each motion request for authenticity, freshness, and current machine conditions. A separate supervisor process owns the simulated actuator and stops motion when its authorization expires or a hazard appears.

[GitHub repository](https://github.com/Mashaim1234/QNXBlackberryHackaton) · [YouTube demo](https://youtu.be/6MTcuxIlZj0) · [Project report (PDF)](ChronoGuard-X-Project-Report.pdf)

![ChronoGuard X architecture. The producer sends signed commands through QNX IPC to the supervisor, which gates motion using command policy and machine telemetry.](docs/assets/architecture.svg)

## Run on QNX 8.0

The project was cross-compiled on an x86-64 Ubuntu host with **QNX SDP 8.0**, **`q++ -Vgcc_ntox86_64`**, C++17, and OpenSSL 3 `libcrypto`. The compiled program ran on **QNX OS 8.0 x86-64 in QEMU**. Get the SDP and QNX guest image tooling through QNX Everywhere. [QNX Everywhere](https://qnx.software/en/developers/get-started/qnx-everywhere) · [QNX image generator](https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.utilities/topic/m/mkqnximage.html)

From the root of this repository on Ubuntu, install the host tools if needed, source the installed SDP, and build. Adjust the SDP path to match your installation.

Clone with `git clone https://github.com/Mashaim1234/QNXBlackberryHackaton.git`.

```bash
sudo apt install make qemu-system-x86 qemu-utils openssh-client
source "$HOME/qnx800/qnxsdp-env.sh"
make -C chronoguard-x
bash qnx-smoke/run.sh --local-qemu ./chronoguard-x/chronoguard-x --verify
```

The runner builds a temporary QNX image with `mkqnximage`, boots it, starts the binary over SSH, and cleans up on exit. The local launcher needs TCP port `18022` on `127.0.0.1`. To use an existing QNX 8.0 target with SSH access, replace `--local-qemu` with its `username@host`.

`--verify` runs 19 scenarios, the two-process IPC check, and two autonomous watchdog stop checks. A successful run ends with `PASS: ChronoGuard X verification`.

## Live demo

```bash
bash qnx-smoke/run.sh --local-qemu ./chronoguard-x/chronoguard-x --showcase
```

The showcase prints the benchmark, then starts the live terminal console with a fresh supervisor session.

| At the `ipc>` prompt | Expected result |
| --- | --- |
| `tamper` | Invalid authentication tag |
| `expire` | Expired command |
| `replay` | The first command is accepted and the duplicate is rejected |
| `move 500`, wait two seconds, then `status` | The watchdog stopped simulated motion at `0 mm/s` when an obstacle appeared |
| `move 500`, wait one second, then `timing` | The report contains obstacle-to-stop and lease-expiry-to-stop measurements |
| `quit` | `PASS: ChronoGuard X showcase` |

Use `--ipc-live` for the live console alone, or `--ipc-benchmark` for the benchmark alone. Running the binary with no arguments runs the 19 scenarios.

## Browser dashboard

After building the QNX application, start the local dashboard from the repository root.

```bash
python3 dashboard/serve.py ./chronoguard-x/chronoguard-x
```

Open **http://127.0.0.1:8765** in the Ubuntu browser. The dashboard boots the QNX target and uses the QEMU serial console to display the supervisor's decisions, robot state, and watchdog interventions. [Live dashboard capture](docs/assets/dashboard-live.png)

## Benchmark results

On QNX 8.0 in QEMU, the benchmark completed 401 decisions and ended at `0 mm/s`. It accepted 100 moves and a final stop, and rejected 100 attempts of each of three kinds.

![Benchmark outcomes. 101 accepted, 100 replayed commands rejected, 100 tampered commands rejected, 100 expired commands rejected.](docs/assets/benchmark-outcomes.svg)

The executable reports p50, p95, p99, and maximum command round-trip latency, plus maximum processing time measured inside the supervisor. Capture the output of your run if you need numerical latency results. Host load and emulation affect the reported values.

## QNX implementation

- [Native IPC and watchdog loop](chronoguard-x/src/qnx_ipc_demo.cpp) creates the supervisor channel and attaches the producer using `ChannelCreate` and `ConnectAttach`. `MsgSend`, `MsgReceive`, and `MsgReply` transport command decisions. `TimerTimeout` bounds IPC waits and lets the supervisor check its watchdog during producer silence. [QNX message receive API](https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.lib_ref/topic/m/msgreceive.html) · [QNX timeout API](https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.lib_ref/topic/t/timertimeout.html)
- [Authentication and wire format](chronoguard-x/src/authenticator.cpp) uses HMAC-SHA256 over a [fixed byte representation](chronoguard-x/src/wire.cpp). Each demo session generates a fresh shared key and session ID.
- [Supervisor](chronoguard-x/src/supervisor.cpp) and [policies](chronoguard-x/src/policies.cpp) enforce sequence, command lifetime, speed limits, telemetry freshness, and machine state. [The machine interface](chronoguard-x/include/machine.hpp) isolates actuator and telemetry access.
- [Benchmark](chronoguard-x/src/ipc_benchmark.cpp) measures actual QNX command exchanges with a deterministic mix of inputs. [Build rules](chronoguard-x/Makefile) select the QNX toolchain and link `libcrypto`.

The prototype uses simulated sensors and motion. The producer emulates commands an autonomy stack might issue. Physical integration, formal timing guarantees, and safety certification are outside the project scope.

## Project documents

- [Devpost project description](docs/DEVPOST.md)
- [Software requirements specification](docs/SRS.md)
- [Submission checklist and video outline](docs/SUBMISSION.md)
- [Use-case diagram](docs/assets/use-cases.svg), [activity diagram](docs/assets/activity.svg), and [watchdog timeline](docs/assets/watchdog-timeline.svg)
- [Detailed repository component diagram](docs/assets/repository-component-diagram.png)
- [MIT License](LICENSE) for this project's source and documentation. QNX SDP, QNX OS, OpenSSL and QEMU are separate dependencies under their own terms.
