# QNX Global Hackathon submission checklist

The deadline is **15 December 2026 at 2:00 p.m. EST**, which is **16 December 2026 at 12:00 a.m. Pakistan Standard Time**. [Official QNX Global Hackathon rules](https://qnx.devpost.com/rules)

## What goes into Devpost

| Item | Project status and final action |
| --- | --- |
| One category | Select **Robotics & Medical** for the simulated mobile robot and its timing and safety checks. |
| Public open-source repository | The existing GitHub repository is public. Its default branch lacked the root README, license, and QEMU runner at review. Publish the package contents at the repository root and check that the README, detected license, and runner are visible from the public page. Enter that repository URL on Devpost. [Project repository](https://github.com/Mashaim1234/QNXBlackberryHackaton) |
| Open-source license | The package includes MIT, with `ChronoGuard X contributors` as the copyright credit. Confirm the team holds the rights and approves that license before publishing. |
| Working QNX project and instructions | The package includes C++ source, the QNX build, and a QEMU runner. The team previously validated `--verify`, `--ipc-benchmark`, and `--showcase` on QNX 8.0 in QEMU. |
| Project description | Paste the [Devpost description](DEVPOST.md) into the project form. The [SRS](SRS.md) is a supporting repository document. The public event rules list a project description as the submission item. |
| Public YouTube demo URL | Record the actual QNX 8.0 run, aim for under three minutes, set the video to Public, and paste its URL in Devpost. Use original footage and narration and any third-party material you have permission to use. |
| Project form | Complete the required fields in the signed-in form, enter the repository and YouTube links, and submit before the deadline. Check entrant eligibility, including the minimum age of 18 at entry, and the authorized representative if entering as a team. Keep the repository accessible through judging. |

The [official rules](https://qnx.devpost.com/rules) also describe English-language or translation requirements and the optional codelab/tutorial prize. The codelab link is relevant if the team enters that bonus.

## Suggested video outline

| Time | Show |
| --- | --- |
| 0:00–0:25 | Explain how a delayed, altered, or unsafe move can reach a mobile robot. Show the architecture diagram. |
| 0:25–0:55 | Show the QNX 8.0 version line and two process IDs. Explain that the producer sends commands and the supervisor controls simulated motion. |
| 0:55–1:35 | Enter `tamper`, `expire`, and `replay` at the live prompt. Show each reason from the supervisor. |
| 1:35–2:10 | Enter `move 500`, wait two seconds, then show `status` with the obstacle-triggered stop at 0 mm/s. Repeat the move after the path clears and show `timing` after the lease expires. |
| 2:10–2:40 | Show the 401-command benchmark and measured p95. Label timing results **QNX 8.0 in QEMU** and state that the robot is simulated. |

The README assets are original diagrams and can be reused in the video. A terminal screenshot of the actual QNX session can provide additional execution evidence in the Devpost gallery.
