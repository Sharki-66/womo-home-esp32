#!/usr/bin/env bash
# tankbee-monitor.sh – serieller Monitor für TankBee nRF (nur Testmodus-Image)
# Findet die TankBee über ihren USB-Namen (debug.conf). Beenden: Strg+]
set -u

shopt -s nullglob
ports=(/dev/serial/by-id/*TankBee*)

if [ "${#ports[@]}" -eq 0 ]; then
    echo "Keine TankBee gefunden. Testmodus-Image geflasht? Der Normalbetrieb hat kein USB-Log."
    exit 1
fi
port="${ports[0]}"
if [ "${#ports[@]}" -gt 1 ]; then
    echo "Mehrere TankBees angesteckt:"
    PS3="Nummer wählen: "
    select port in "${ports[@]}"; do [ -n "${port:-}" ] && break; done
fi

echo "Monitor: $port   (Beenden: Strg+])"
for py in python3 "$HOME"/.espressif/python_env/*/bin/python; do
    if "$py" -c "import serial" 2>/dev/null; then
        exec "$py" -m serial.tools.miniterm "$port" 115200
    fi
done
echo "pyserial nicht gefunden (python3 -m pip install pyserial)."
exit 1
