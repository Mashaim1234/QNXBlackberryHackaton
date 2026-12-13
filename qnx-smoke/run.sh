#!/bin/sh
set -e

target=${1:-}
input_binary=${2:-}
if [ "$#" -ge 2 ]; then
    shift 2
else
    set --
fi

app_args=''
run_tty=-T
for argument do
    case "$argument" in
        ''|*[!a-zA-Z0-9_-]*)
            printf 'Invalid scenario name: %s\n' "$argument" >&2
            exit 2
            ;;
    esac
    case "$argument" in
        --interactive|--ipc-live|--showcase)
            if [ "$#" -ne 1 ]; then
                printf '%s must be used by itself.\n' "$argument" >&2
                exit 2
            fi
            # The dashboard starts SSH with piped input.
            run_tty=-tt
            ;;
    esac
    app_args="$app_args $argument"
done

sdk_env="${QNX_SDP_ENV:-$HOME/qnx800/qnxsdp-env.sh}"
if ! command -v q++ >/dev/null 2>&1 && [ -r "$sdk_env" ]; then
    . "$sdk_env"
fi

if [ -x "$HOME/qnx/qnxsoftwarecenter/qnxsoftwarecenter" ]; then
    printf 'Found QNX Software Center in its default location.\n'
fi
if command -v qemu-system-x86_64 >/dev/null 2>&1; then
    qemu-system-x86_64 --version | head -n 1
else
    printf 'QEMU x86-64 is unavailable on PATH.\n'
fi
if ps -eo comm= | grep -q '^qemu-system-'; then
    printf 'A QEMU process is running. Its guest OS is unverified.\n'
else
    printf 'No QEMU system emulator process found.\n'
fi
if command -v mkqnximage >/dev/null 2>&1; then
    printf 'Found mkqnximage.\n'
fi
if ! command -v q++ >/dev/null 2>&1; then
    printf 'QNX q++ is unavailable. Install QNX SDP 8.0 or source its qnxsdp-env.sh.\n' >&2
    exit 1
fi

sample_dir=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
work_dir=$(mktemp -d)
binary="$work_dir/chronoguard-smoke"
qemu_pid=''

cleanup() {
    if [ -n "$qemu_pid" ]; then
        kill "$qemu_pid" 2>/dev/null || true
        wait "$qemu_pid" 2>/dev/null || true
    fi
    rm -rf -- "$work_dir"
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

if [ -n "$input_binary" ]; then
    cp -- "$input_binary" "$binary"
else
    q++ --version
    q++ -Vgcc_ntox86_64 -std=c++17 -D_QNX_SOURCE -Wall -Wextra \
        "$sample_dir/smoke.cpp" -o "$binary"
    printf 'PASS: cross-compiled C++ for QNX x86-64\n'
fi

if [ -z "$target" ]; then
    printf 'Target execution pending. Re-run with --local-qemu or username@qnx-host.\n'
    exit 0
fi

ssh_target() {
    ssh_mode=$1
    shift
    ssh "$ssh_mode" -o ConnectTimeout=5 -- "$@"
}

if [ "$target" = --local-qemu ] || [ "$target" = --local-qemu-serial ]; then
    for tool in mkqnximage qemu-system-x86_64; do
        if ! command -v "$tool" >/dev/null 2>&1; then
            printf 'Required for the local QNX target: %s\n' "$tool" >&2
            exit 1
        fi
    done

    mkdir "$work_dir/vm"
    printf 'Building the QNX guest image\n'
    if [ "$target" = --local-qemu-serial ]; then
        snippets="$work_dir/vm/local/snippets"
        mkdir -p "$snippets"
        # The system partition is mounted at /system inside the guest.
        printf '[uid=0 gid=0 perms=0755] bin/chronoguard-x="%s"\n' \
            "$binary" > "$snippets/system_files.custom"
        (cd "$work_dir/vm" && mkqnximage --force --type=qemu --arch=x86_64 --noprompt --ssh-ident=none)
        network='user,id=guest,restrict=on'
    else
        ssh-keygen -q -t ed25519 -N '' -f "$work_dir/id_ed25519"
        (
            cd "$work_dir/vm"
            mkqnximage --type=qemu --arch=x86_64 --noprompt \
                --ssh-ident="$work_dir/id_ed25519.pub"
        )
        network='user,id=guest,restrict=on,hostfwd=tcp:127.0.0.1:18022-:22'
    fi
    image="$work_dir/vm/output"
    test -s "$image/disk-qemu.vmdk"
    test -s "$image/ifs.bin"

    set -- -accel tcg -cpu max -m 1G -smp 2 \
        -drive "file=$image/disk-qemu.vmdk,format=vmdk,if=ide" \
        -kernel "$image/ifs.bin" \
        -netdev "$network" \
        -device virtio-net-pci,netdev=guest \
        -object rng-random,filename=/dev/urandom,id=rng0 \
        -device virtio-rng-pci,rng=rng0 \
        -display none -monitor none

    if [ "$target" = --local-qemu-serial ]; then
        printf 'Booting QNX in QEMU on the serial console\n'
        qemu-system-x86_64 "$@" -serial stdio
        exit 0
    fi

    printf 'Booting QNX in QEMU and waiting for SSH\n'
    qemu-system-x86_64 "$@" -serial "file:$image/serial.log" \
        > "$image/qemu.log" 2>&1 &
    qemu_pid=$!

    ssh_target() {
        ssh_mode=$1
        shift
        ssh -F /dev/null "$ssh_mode" -o BatchMode=yes -o ConnectTimeout=2 \
            -o StrictHostKeyChecking=accept-new \
            -o "UserKnownHostsFile=$work_dir/known_hosts" \
            -i "$work_dir/id_ed25519" -p 18022 -- "$@"
    }
    target=root@127.0.0.1
    remaining=45
    while ! ssh_target -T "$target" true < /dev/null > /dev/null 2>"$image/ssh-probe.log"; do
        if [ "$remaining" -eq 0 ] || ! kill -0 "$qemu_pid" 2>/dev/null; then
            printf 'The local QNX target did not become ready for SSH.\n' >&2
            tail -n 20 "$image/qemu.log" "$image/serial.log" "$image/ssh-probe.log" >&2 || true
            exit 1
        fi
        remaining=$((remaining - 1))
        sleep 2
    done
    printf 'PASS: generated and booted the QNX target in QEMU with SSH\n'
fi

printf 'Uploading ChronoGuard X to QNX\n'
remote_dir=$(ssh_target -T "$target" '
    set -e
    release=$(uname -r)
    case "$(uname -s):$release" in
        QNX:8.0|QNX:8.0.*) ;;
        *) printf "Expected a QNX 8.0 target.\n" >&2; exit 1 ;;
    esac
    target_dir=$(mktemp -d /tmp/chronoguard-smoke.XXXXXXXX)
    target_binary="$target_dir/smoke"
    trap '\''rm -f "$target_binary"; rmdir "$target_dir"'\'' 0
    cat > "$target_binary"
    chmod 700 "$target_binary"
    trap - 0
    printf "%s\n" "$target_dir"
' < "$binary")

case "$remote_dir" in
    /tmp/chronoguard-smoke.????????) ;;
    *) printf 'Unexpected QNX deployment path.\n' >&2; exit 1 ;;
esac
case "${remote_dir#/tmp/chronoguard-smoke.}" in
    *[!a-zA-Z0-9_-]*) printf 'Unexpected QNX deployment path.\n' >&2; exit 1 ;;
esac

printf 'Starting the QNX command console\n'
ssh_target "$run_tty" "$target" "
    set -e
    trap 'rm -f $remote_dir/smoke; rmdir $remote_dir' 0
    uname -sr
    $remote_dir/smoke$app_args
"
