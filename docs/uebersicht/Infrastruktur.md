---
tags: [uebersicht, infrastruktur]
---
# Infrastruktur

## Gemeinsame Konfiguration
- `firmware/shared/womo_config.h` – ESP-NOW-Kanal, Payload-Limit, Timeouts, Topic-Intervalle (gilt für [[Sensorboard]] **und** [[Display]])
- [[firmware/shared/OTA|OTA-Update]] per GitHub Release

## Router Teltonika RUTX11
- WLAN, LTE, GNSS; Display spricht ihn per HTTP/UCI an, Sensorboard hängt im WLAN (NTP, Web-Dashboard)
- Paket-Build: `rutx11/` (Skripte `build-ipk.sh`, `build-rutx11-ipk.sh`)

## Website
- [[website/README|Website-README]] – Astro, Deploy über Netlify bei Push auf main

## Werkzeuge
- `tools/` – u. a. udev-Regeln (lokal)
- Generiertes Wiki: `openwiki/` (in Obsidian ausgeblendet, wird automatisch erzeugt)

## Archiv
- `archive/` (alte Firmware Modem/Walter) und `tests/` – in Obsidian ausgeblendet
