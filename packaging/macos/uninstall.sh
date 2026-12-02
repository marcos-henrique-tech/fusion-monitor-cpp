#!/usr/bin/env bash
# Desinstala o NyFusion Monitor do macOS (Intel).
# Uso:
#   uninstall.sh              # remove o .app e o LaunchAgent, se existirem
#   uninstall.sh --remove-data  # também apaga logs e preferências deste usuário
set -euo pipefail

APP="/Applications/NyFusion Monitor.app"
LAUNCH_AGENT="${HOME}/Library/LaunchAgents/com.nyfari.NyFusionMonitor.plist"
LABEL="com.nyfari.NyFusionMonitor"
REMOVE_DATA=0
for arg in "$@"; do
    case "$arg" in
        --remove-data) REMOVE_DATA=1 ;;
        -h|--help)
            sed -n '2,6p' "$0"
            exit 0
            ;;
    esac
done

if [[ -x "$APP/Contents/MacOS/NyFusionMonitor" ]]; then
    "$APP/Contents/MacOS/NyFusionMonitor" --quit >/dev/null 2>&1 || true
    sleep 1
    "$APP/Contents/MacOS/NyFusionMonitor" --unregister-login-item >/dev/null 2>&1 || true
fi
# Encerra qualquer instância remanescente (Debug, outro caminho, etc.).
if command -v pgrep >/dev/null 2>&1; then
    pkill -x NyFusionMonitor 2>/dev/null || true
    pkill -f '/ny_fusion_monitor( |$)' 2>/dev/null || true
fi

uid="$(id -u)"
if [[ -f "$LAUNCH_AGENT" ]]; then
    launchctl bootout "gui/${uid}" "$LAUNCH_AGENT" 2>/dev/null ||         launchctl unload "$LAUNCH_AGENT" 2>/dev/null || true
    rm -f "$LAUNCH_AGENT"
    echo "LaunchAgent ${LABEL} removido."
fi

if [[ -d "$APP" ]]; then
    rm -rf "$APP"
    echo "Removido: $APP"
else
    echo "O app não estava em $APP."
fi

if [[ "$REMOVE_DATA" -eq 1 ]]; then
    rm -rf "${HOME}/Library/Logs/Nyfari/NyFusionMonitor"
    rmdir "${HOME}/Library/Logs/Nyfari" 2>/dev/null || true
    rm -f "${HOME}/Library/Preferences/com.Nyfari.NyFusionMonitor.plist"
    rm -f "${HOME}/Library/Preferences/br.com.nyfari.NyFusionMonitor.plist"
    echo "Logs e preferências deste usuário foram apagados."
else
    echo "Logs e preferências foram mantidos. Para apagá-los: $0 --remove-data"
fi
