# WoMo Home ESP32 – Bordcomputer für's Wohnmobil

> Alle wichtigen Betriebsdaten auf einen Blick – immer wissen, was im Fahrzeug los ist.

## 🚐 Worum geht es?

Wer mit dem Wohnmobil unterwegs ist, kennt das Problem: Wie viel Gas ist noch in der Flasche? Reicht der Strom? Ist der Frischwassertank bald leer? Wie kalt wird es draußen über Nacht? Die serienmäßigen Anzeigen im Fahrzeug sind oft ungenau, schlecht ablesbar oder schlicht nicht vorhanden.

**WoMo Home** ersetzt das klassische EBL-Panel (LT 45x) durch ein selbstgebautes System, das alle Betriebsdaten des Wohnmobils erfasst, intelligent aufbereitet und auf einem 7-Zoll-Touchdisplay darstellt – jederzeit aktuell, übersichtlich und von überall im Fahrzeug erreichbar.

## 🎯 Was wird überwacht?

### Energie
- **Bordbatterie & Starterbatterie** – Spannung, Ladezustand
- **Landstrom** – Erkennung, ob 230V angeschlossen sind
- **12V-Bordnetz** – Ein/Aus per Touch, Übersicht aller Verbraucher

### Gas
- **Füllstandsmessung per Waage** – Zwei Gasflaschen, Anzeige in kg und Prozent
- **Verbrauchsberechnung** – Hochrechnung „Wie lange reicht das Gas noch?" auf Basis der letzten Stunden
- **Flaschenwechsel-Erkennung** – Automatisches Zurücksetzen beim Tausch

### Wasser
- **Frischwasser** und **Grauwasser** – Pegelstand in Prozent und Litern
- **Verbrauchstrend** – Restlaufzeit-Prognose

### Klima & Umgebung
- **Innenraumklima** – Temperatur, Luftfeuchte, Luftqualität (IAQ)
- **Außenklima** – Temperatur, Luftfeuchte, Luftdrucktrend
- **Wettervorhersage** – Aktuelles Wetter und 5-Tage-Prognose (Open-Meteo), Standort per GPS oder von Hand
- **Unwetterwarnungen** – Eigene Auswertung der Open-Meteo-Vorhersage nach den Warnkriterien des DWD (Wind, Starkregen, Dauerregen, Schnee, Gewitter, Glatteis, Frost, Hitze), weltweit, keine amtliche Warnung

### Navigation & Lage
- **GPS-Position** – Standort, Geschwindigkeit, Höhe über dem Router
- **Kompass & Neigung** – Fahrzeugausrichtung, Pitch/Roll (Nivellierung beim Aufstellen)
- **Reverse Geocoding** – Automatische Ortsbestimmung (z. B. „Berchtesgaden, Bayern")

### Konnektivität
- **WLAN** – Verbindung zu Campingplatz-Netzen oder Hotspots
- **LTE** – Mobiles Internet über den Router
- **Hotspot** – Eigenes WLAN für alle Geräte im Fahrzeug
- Steuerung und Statusanzeige direkt am Touchscreen

## 🏗️ Wie ist das System aufgebaut?

Das System besteht aus drei Komponenten:

**Sensorboard** – Ein kleiner Mikrocontroller, der sämtliche Sensoren und Aktoren bedient: Waagen, Temperatursensoren, Batteriespannungen, Tankpegel, Kompass. Er sitzt versteckt hinter dem EBL-Schrank und ersetzt dort das originale Anzeigepanel.

**Touchdisplay** – Ein 7-Zoll-Farbbildschirm mit Touch, eingebaut an einer gut sichtbaren Stelle. Hier laufen alle Informationen zusammen und werden grafisch aufbereitet. Über den Touchscreen lassen sich auch Funktionen steuern (Bordnetz ein/aus, Radio, WLAN).

**Router** – Hier ein Teltonika RUTX11 sorgt für die Verbindung zur Außenwelt: LTE-Internet unterwegs, WLAN auf dem Campingplatz, GPS-Ortung und ein eigener Hotspot für Laptops und Smartphones an Bord. Wurde gewählt wegen der Anschlußmöglichkeiten der Antennen auf dem Womo Dach.

Sensorboard und Display kommunizieren drahtlos per ESP-NOW (direkt zwischen den beiden ESP32, ohne Router).

## 💡 Warum selbst bauen?

- **Genauigkeit** – Die Gasflaschen-Waage zeigt den Füllstand in Gramm statt „irgendwo zwischen halb und voll". Die Tankpegel werden kalibriert statt geschätzt.
- **Alles an einem Ort** – Kein Aufstehen mehr, um am EBL-Panel nachzuschauen. Kein separates Thermometer, keine Extra-App für den Router.
- **Intelligente Prognosen** – Das System rechnet mit: Wie lange reicht das Gas bei aktuellem Verbrauch? Wann ist der Tank leer? Wie entwickelt sich der Luftdruck?
- **Offenes System** – Komplett Open Source auf ESP32-Basis. Erweiterbar, anpassbar, reparierbar. Kein Cloud-Zwang, keine Abo-Kosten.
- **Robustheit** – Industriekomponenten (Metallgehäuse-Router), für den 12V-Betrieb ausgelegt. Funktioniert auch ohne Internet.
- **Weil es Spass macht und so noch nicht gibt.**

## 📁 Projektstruktur

```
womo-home-esp32/
├── firmware/
│   ├── display/            ← Firmware für das Touchdisplay
│   ├── sensorboard/        ← Firmware für das Sensorboard
│   ├── gasbee_nrf/         ← Funk-Gaswaage (Seeed XIAO nRF52840)
│   ├── tankbee_nrf/        ← Funk-Füllstand Frischwasser (Kanistertest gemessen, Kalibrierung offen)
│   └── shared/             ← Gemeinsame Konfiguration, OTA
├── hardware/
│   ├── schematics/          ← Schaltpläne und Platinen (KiCad)
│   ├── 3D-Druck/            ← Halter und Rahmen (FreeCAD)
│   └── Gaswaage/            ← Mechanik der Gaswaage
├── docs/                    ← Handbuch und Dokumentation (Übersicht: docs/uebersicht/Start.md)
├── website/                 ← Projekt-Website (Astro, Netlify)
├── tools/                   ← Hilfsskripte (Release, Router-WebUI, Monitor)
├── archive/                 ← Alte Firmware-Stände
└── tests/                   ← Einzelne Hardware-Tests
```

Technische Details (Pinbelegungen, Protokoll, Build-Anleitung) finden sich in den jeweiligen Unterordnern und in [docs/README.md](docs/README.md).

## 🔧 Entwicklung

Sensorboard und Display nutzen das [Espressif ESP-IDF](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/get-started/) Framework. Für jeden Firmware-Teil gibt es einen eigenen VS Code Workspace mit vorkonfigurierten Build/Flash/Monitor-Tasks:

- `womo-sensor.code-workspace` – Sensorboard-Entwicklung
- `womo-display.code-workspace` – Display-Entwicklung
- `womo-gasbee.code-workspace` – GasBee nRF (nRF Connect SDK)
- `womo-website.code-workspace` – Website

**!!! Der gesammte Code wurde im Vibe Coding erzeugt !!!**

## ⚠️ Haftungsausschluss

WoMo Home ist ein privates Hobbyprojekt. Schaltpläne, Firmware und Anleitungen werden ohne jede Gewähr bereitgestellt. **Nachbau, Einbau und Nutzung erfolgen ausschließlich auf eigene Gefahr.**

- Eingriffe in die Fahrzeugelektrik (12-V-Bordnetz, EBL, Batterien) und Arbeiten im Umfeld der Gasanlage nur mit ausreichender Sachkunde. Sie können Garantie- oder Gewährleistungsansprüche gegenüber Fahrzeug- oder Aufbauhersteller gefährden.
- WoMo Home ersetzt keine vorgeschriebenen Prüfungen (z. B. Gasprüfung nach DVGW G 607) und keine Sicherheitseinrichtungen. Messwerte können ungenau sein oder ausfallen.
- Für Schäden an Fahrzeugen, Geräten, Batterien oder sonstigem Eigentum sowie für Folgeschäden wird – soweit gesetzlich zulässig – keine Haftung übernommen. Unberührt bleiben die Haftung für Vorsatz und grobe Fahrlässigkeit, für Schäden an Leben, Körper oder Gesundheit, nach dem Produkthaftungsgesetz sowie gesetzliche Gewährleistungsrechte bei gekauften Produkten.

Vollständiger Text im Impressum der Website ([website/src/pages/impressum.astro](website/src/pages/impressum.astro), Abschnitt „Haftungsausschluss für Nachbau und Nutzung“).

## 📜 Lizenz

Privates Projekt. Siehe [LICENSE](LICENSE).

## 📸 Aufbau-Fotos (Feb 2026)

| Display (Vorderseite) | Sensorboard (Rückseite) |
|---|---|
| ![Display Vorderseite](docs/images/PXL_20260223_190708372.jpg) | ![Sensorboard Rückseite](docs/images/PXL_20260223_191625640.jpg) |

## 🖥️ Display-Screenshots

| Nacht-Ansicht | GPS |
|---|---|
| ![Nacht-Ansicht](website/public/photos/screen12.jpg) | ![GPS](website/public/photos/screen9.jpg) |

| Wetter | Einstellungen |
|---|---|
| ![Wetter](website/public/photos/screen2.jpg) | ![Einstellungen](website/public/photos/screen7.jpg) |

| Gas wechseln | Nivellieren |
|---|---|
| ![Gas wechseln](website/public/photos/screen13.jpg) | ![Nivellieren](website/public/photos/screen15.jpg) |

| Nivellieren |
|---|
| ![Park-Hilfe](website/public/photos/Screen18.png  ) |
