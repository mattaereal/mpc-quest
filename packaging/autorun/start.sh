#!/bin/sh
# MPC Quest OS launcher (supports MP Selector Standard v1 and standalone 1.4.0.8 boot)
set -u

SCRIPT_DIR="$(CDPATH= cd -- "$(dirname "$0")" && pwd)"
PARENT_DIR="$(CDPATH= cd -- "$SCRIPT_DIR/.." && pwd)"
BIN_SRC="$SCRIPT_DIR/mpc-quest"
BIN_RUN="/run/mpc-quest"

# Locate cartridge & save directory across MP Selector or standalone SD layouts
QUEST_DIR=""
if [ -n "${MPSELECTOR_CARD:-}" ] && [ -d "$MPSELECTOR_CARD/MPC-Quest/cartridges/01-day-one-beats" ]; then
    QUEST_DIR="$MPSELECTOR_CARD/MPC-Quest"
elif [ -d "$SCRIPT_DIR/cartridges/01-day-one-beats" ]; then
    QUEST_DIR="$SCRIPT_DIR"
elif [ -d "$PARENT_DIR/MPC-Quest/cartridges/01-day-one-beats" ]; then
    QUEST_DIR="$PARENT_DIR/MPC-Quest"
else
    for d in /media/*/MPC-Quest; do
        if [ -d "$d/cartridges/01-day-one-beats" ]; then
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

CART_DIR="$QUEST_DIR/cartridges/01-day-one-beats"
SAVE_FILE="$QUEST_DIR/save.json"
mkdir -p "$QUEST_DIR"

# SD cards mount noexec on MPC Sample: copy binary to tmpfs (/run)
cp "$BIN_SRC" "$BIN_RUN"
chmod +x "$BIN_RUN"

cleanup() {
    rm -f "$BIN_RUN"
    if [ "${MPSELECTOR:-0}" != "1" ]; then
        systemctl start ac50.service 2>/dev/null || true
    fi
}
trap cleanup EXIT INT TERM

# Standalone boot must stop stock ac50.service; MP Selector already stopped it
if [ "${MPSELECTOR:-0}" != "1" ]; then
    systemctl stop ac50.service 2>/dev/null || true
fi

"$BIN_RUN" --cartridge "$CART_DIR" --save "$SAVE_FILE"
