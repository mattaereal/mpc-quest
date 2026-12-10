#!/bin/sh
# MPC Quest OS launcher (supports MP Selector Standard v1 and standalone 1.4.0.8 boot)
set -u

SCRIPT_DIR="$(CDPATH= cd -- "$(dirname "$0")" && pwd)"
PARENT_DIR="$(CDPATH= cd -- "$SCRIPT_DIR/.." && pwd)"
BIN_SRC="$SCRIPT_DIR/mpc-quest"
BIN_RUN="/run/mpc-quest"

# Locate cartridge & save directory across MP Selector or standalone SD layouts
QUEST_DIR=""
if [ -n "${MPSELECTOR_CARD:-}" ] && [ -d "$MPSELECTOR_CARD/MPC-Quest/cartridges" ]; then
    QUEST_DIR="$MPSELECTOR_CARD/MPC-Quest"
elif [ -d "$SCRIPT_DIR/cartridges" ]; then
    QUEST_DIR="$SCRIPT_DIR"
elif [ -d "$PARENT_DIR/MPC-Quest/cartridges" ]; then
    QUEST_DIR="$PARENT_DIR/MPC-Quest"
else
    for d in /media/*/MPC-Quest; do
        if [ -d "$d/cartridges" ]; then
            QUEST_DIR="$d"
            break
        fi
    done
fi
if [ -z "$QUEST_DIR" ]; then
    if [ -n "${MPSELECTOR_CARD:-}" ]; then
        QUEST_DIR="$MPSELECTOR_CARD/MPC-Quest"
    else
        QUEST_DIR="$PARENT_DIR/MPC-Quest"
    fi
fi

CARTS_DIR="$QUEST_DIR/cartridges"
CART_DIR="$CARTS_DIR/01-day-one-beats"
if [ ! -d "$CART_DIR" ]; then
    for c in "$CARTS_DIR"/*; do
        if [ -f "$c/cartridge.json" ]; then
            CART_DIR="$c"
            break
        fi
    done
fi
SANDBOX_DIR="$QUEST_DIR/sandbox"
SAVE_FILE="$QUEST_DIR/save.json"
mkdir -p "$QUEST_DIR" "$SANDBOX_DIR"

# SD cards mount noexec on MPC Sample: copy binary to tmpfs (/run)
cp "$BIN_SRC" "$BIN_RUN"
chmod +x "$BIN_RUN"

EXIT_RC=0
cleanup() {
    rm -f "$BIN_RUN"
    if [ "$EXIT_RC" -eq 43 ]; then
        # Reboot or PowerOff already requested via systemd
        return
    fi
    if [ "$EXIT_RC" -eq 42 ]; then
        # User chose "Launch MPC App" without rebooting
        if [ "${MPSELECTOR:-0}" = "1" ]; then
            pkill -TERM mpselector 2>/dev/null || true
            sleep 0.2
        fi
        systemctl start ac50.service 2>/dev/null || true
        return
    fi
    if [ "${MPSELECTOR:-0}" != "1" ]; then
        systemctl start ac50.service 2>/dev/null || true
    fi
}
trap cleanup EXIT INT TERM

# Standalone boot must stop stock ac50.service; MP Selector already stopped it
if [ "${MPSELECTOR:-0}" != "1" ]; then
    systemctl stop ac50.service 2>/dev/null || true
fi

set +e
"$BIN_RUN" --cartridge "$CART_DIR" --cartridges "$CARTS_DIR" --sandbox "$SANDBOX_DIR" --save "$SAVE_FILE"
EXIT_RC=$?
set -e
exit 0
