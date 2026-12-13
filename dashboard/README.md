# ChronoGuard X dashboard

The dashboard shows the simulator's speed, path, watchdog status, and command replies from the running QNX target. The dashboard runner embeds the QNX binary in the guest image and starts the same live console as the terminal demo through QEMU's serial console.

With the showcase binary already built, run this in Ubuntu.

```bash
python3 /mnt/hgfs/QNX-Installer/dashboard/serve.py "$HOME/chronoguard-x-showcase"
```

Open **http://127.0.0.1:8765** in the Ubuntu browser. Wait for **QNX supervisor connected**, then try **Move**, **Tamper**, or **Expire**. **Timing** shows the watchdog measurements gathered during this session. Press Ctrl+C in the terminal to close it.

For a checkout containing the QEMU runner, use `python3 dashboard/serve.py chronoguard-x/chronoguard-x` after building the binary. The dashboard uses Python 3's standard library and listens on the Ubuntu loopback interface.
