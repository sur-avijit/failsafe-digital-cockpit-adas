#!/bin/ksh

# Failsafe Digital Cockpit
# QNX Hypervisor 8.0 - VM startup script

export PATH=/proc/boot:/sbin:/bin:/usr/bin:/usr/sbin

QNX_CFG=/var/guests/qnx8_arm64_vm/qnx8_arm64_guest.qvmconf
AGL_CFG=/var/guests/agl_rdp_arm64_vm/agl_guest.qvmconf

QNX_NAME=qnx-guest-1
AGL_NAME=agl-guest-2

LOCK=/var/run/start_vms.lock
STARTUP_TIMEOUT=20

log()
{
    echo "[$(date '+%Y-%m-%d %H:%M:%S')] $*"
}

# Prevent concurrent execution of this startup script.
if ! mkdir "$LOCK" 2>/dev/null; then
    log "ERROR: VM startup lock unavailable."
    exit 1
fi

trap 'rmdir "$LOCK" 2>/dev/null' 0
trap 'exit 1' HUP INT TERM

# Find a QVM process using its configuration path.
#
# Return values:
# 0 - VM found
# 1 - VM not found
# 2 - Process state uncertain

find_qvm()
(
    cfg="$1"
    found=""

    processes=$(pidin ar 2>/dev/null) || exit 2

    while read -r pid cmd args
    do
        case "$pid" in
            ""|*[!0-9]*) continue ;;
        esac

        case "$cmd" in
            qvm|*/qvm)
                case " $args " in
                    *" @$cfg "*)
                        [ -z "$found" ] || exit 2
                        found="$pid"
                        ;;
                esac
                ;;
        esac
    done <<EOF
$processes
EOF

    if [ -n "$found" ]; then
        echo "$found"
        exit 0
    fi

    exit 1
)

# Launch a VM only if it is not already running.
start_vm()
{
    name="$1"
    cfg="$2"
    system="$3"

    pid=$(find_qvm "$cfg")
    status=$?

    case "$status" in
        0)
            log "$name already running. PID=$pid"
            return 0
            ;;
        2)
            log "ERROR: Cannot verify $name process state."
            return 1
            ;;
    esac

    # Avoid launching another VM with the same system name.
    if [ -e "/dev/qvm/$system/guest_to_host" ] ||
       [ -e "/dev/qvm/$system/guest_to_guest" ]; then
        log "ERROR: $name virtual device already exists."
        return 1
    fi

    if [ ! -r "$cfg" ]; then
        log "ERROR: Configuration unavailable: $cfg"
        return 1
    fi

    log "Starting $name..."

    (
        cd "${cfg%/*}" || exit 1
        exec qvm "@$cfg"
    ) &

    log "$name launch requested. PID=$!"

    return 0
}

# Verify host-side virtual-device registration and QVM state.
verify_vm()
{
    name="$1"
    cfg="$2"
    system="$3"

    device="/dev/qvm/$system/guest_to_host"

    if ! waitfor "$device" "$STARTUP_TIMEOUT" 250; then
        log "ERROR: $name virtual device not ready."
        return 1
    fi

    if pid=$(find_qvm "$cfg"); then
        log "SUCCESS: $name QVM detected. PID=$pid"
        return 0
    fi

    log "ERROR: $name QVM process not confirmed."
    return 1
}

#
# Main startup sequence
#

log "Starting Failsafe Digital Cockpit VMs..."

QNX_RC=0
AGL_RC=0

# Launch QNX ADAS guest first.
start_vm "QNX ADAS VM" "$QNX_CFG" "$QNX_NAME" || QNX_RC=1

# Launch AGL independently.
start_vm "AGL Unagi VM" "$AGL_CFG" "$AGL_NAME" || AGL_RC=1

# Verify both after issuing their launch commands.
if [ "$QNX_RC" -eq 0 ]; then
    verify_vm "QNX ADAS VM" "$QNX_CFG" "$QNX_NAME" || QNX_RC=1
fi

if [ "$AGL_RC" -eq 0 ]; then
    verify_vm "AGL Unagi VM" "$AGL_CFG" "$AGL_NAME" || AGL_RC=1
fi

# Final startup status
if [ "$QNX_RC" -eq 0 ] && [ "$AGL_RC" -eq 0 ]; then
    log "SUCCESS: Both QVMs initialized."
    exit 0
fi

if [ "$QNX_RC" -ne 0 ]; then
    log "ERROR: QNX ADAS VM startup not confirmed!"
fi

if [ "$AGL_RC" -ne 0 ]; then
    log "WARNING: AGL Unagi VM startup not confirmed!"
fi

log "DEGRADED: VM startup completed with errors!"

exit 1
