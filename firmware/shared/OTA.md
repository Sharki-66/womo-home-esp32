# OTA-Update (Display + Sensorboard)

Updates kommen per PULL von GitHub Releases dieses Repos. Das Display prüft das
Manifest, zeigt einen Hinweis und installiert auf Knopfdruck erst das Sensorboard,
dann sich selbst.

## Partitionen

Beide Boards: `nvs`/`phy_init` wie vorher (Einstellungen bleiben erhalten),
`otadata` 0x10000, `ota_0` 0x20000 und `ota_1` 0x420000 mit je 4 MB.
Sensorboard zusätzlich `coredump` (128 KB) ab 0x820000 (seit 1.1.6, Core Dump bei Absturz).
Keine SPIFFS-Partitionen mehr: Die Webseiten des Sensorboards (`firmware/sensorboard/web/`)
sind in die App eingebettet, damit ein Update sie mitbringt.
Der Umstieg auf diese Tabelle braucht **einmal USB-Flashen** (Bootloader,
Partitionstabelle, otadata, App) – danach geht alles OTA.

## Version

Eine gemeinsame Version für beide Boards in `firmware/VERSION` (`MAJOR.MINOR.PATCH`).
Die CMakeLists setzen daraus `PROJECT_VER`, abrufbar per `esp_app_get_description()->version`.
Ein Update gilt als neuer, wenn die Version im Manifest numerisch größer ist.

## Signatur

- `CONFIG_SECURE_SIGNED_APPS_NO_SECURE_BOOT` mit RSA-3072 (Secure-Boot-V2-Format),
  **ohne** Hardware-Secure-Boot: es werden keine eFuses gebrannt, USB-Flashen bleibt möglich.
- `esp_ota_end()` / `esp_https_ota` lehnen ein Image ab, dessen Signatur nicht zum
  Schlüssel der **laufenden** App passt. Deshalb signiert jeder Build automatisch
  (`CONFIG_SECURE_BOOT_BUILD_SIGNED_BINARIES`), auch der per USB geflashte.
- Der Bootloader prüft beim Start nicht (beim RSA-Schema nicht möglich ohne Secure Boot).
  Geschützt ist der Update-Weg, nicht der USB-Zugang.

### Schlüssel

| Datei | Inhalt | Git |
|---|---|---|
| `firmware/shared/keys/ota_signing_key.pem` | privater Schlüssel, signiert beim Build | **nie** (`.gitignore`) |
| `firmware/shared/ota_signing_pub.pem` | öffentlicher Schlüssel, nur zum Prüfen | ja |

**Sicherungskopie des privaten Schlüssels anlegen** (Passwortmanager / verschlüsselter Stick).
Geht er verloren, nehmen die Geräte keine OTA-Updates mehr an – dann nur noch per USB mit
einem neuen Schlüssel.

Ohne den privaten Schlüssel schlägt der Build fehl. Neuen Schlüssel erzeugen (nur bei
Erstinstallation oder Verlust, danach alle Geräte einmal per USB flashen):

```bash
espsecure.py generate_signing_key --version 2 --scheme rsa3072 firmware/shared/keys/ota_signing_key.pem
espsecure.py extract_public_key --version 2 --keyfile firmware/shared/keys/ota_signing_key.pem firmware/shared/ota_signing_pub.pem
```

Signatur eines Images prüfen:

```bash
espsecure.py verify_signature --version 2 --keyfile firmware/shared/ota_signing_pub.pem firmware/display/build/lvgl_porting.bin
```

## Rollback

`CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE`: Ein per OTA installiertes Image startet im Zustand
„zu prüfen“. Erst wenn es sich selbst für gültig erklärt
(`esp_ota_mark_app_valid_cancel_rollback()`), bleibt es. Startet es vorher neu
(Absturz, Watchdog), lädt der Bootloader wieder die alte Version.

## Ablauf am Gerät

1. Display (`firmware/display/main/network/womo_ota.c`) lädt `manifest.json` über
   `WOMO_OTA_MANIFEST_URL` (60 s nach dem Boot, dann alle 24 h, Button „Nach Updates suchen“).
   TLS über die PEM-Liste `womo_ota_ca_pem.h` (GitHub nutzt USERTrust/Sectigo, das CDN
   `release-assets.githubusercontent.com` ISRG/Let's Encrypt).
2. Neuere Version für Display oder Sensorboard → oranger Punkt am Einstellungs-Button,
   Tab „Software“.
3. „Installieren“: Display schickt `{"cmd":"ota_start","version":"x.y.z"}` per ESP-NOW. Das
   Sensorboard lädt `sensorboard.bin` selbst (`ota_update.c`, Zertifikats-Bundle), meldet sich
   per Topic `ota`, startet neu und muss danach im `cfg`-Topic `fw = x.y.z` melden.
   Beim Neustart bleibt das Display mit Strom versorgt (GPIO7-Hold), und das Sensorboard geht
   nach `ESP_RST_SW` nicht in den Kaltstart-Schlaf (sonst Rollback beim Wecken, siehe
   Release 1.1.1). Erst Sensorboards mit dieser Firmware lassen sich so aktualisieren.
4. Danach lädt das Display `display.bin` und startet neu. Vorher erscheint 4 s lang ein Hinweis, dann ist
   das Hintergrundlicht bis zum Neustart aus (beim Flash-Schreiben flackert das RGB-Bild).
5. Beide bestätigen das neue Image erst nach erfolgreichem Start (Display: 30 s Betrieb,
   Sensorboard: erster Frame vom Display, sonst nach 5 min Neustart → Rollback).

Voraussetzung: beide Boards haben einmal per USB eine Firmware ab 1.1.0 bekommen
(Partitionen, Bootloader mit Rollback, Schlüssel der laufenden App).

## Release erstellen

```bash
tools/release.sh 1.2.0 "Kurzbeschreibung"
```

Das Skript setzt `firmware/VERSION`, baut beide Boards, prüft Signatur und eingebettete
Version, erzeugt `dist/release-1.2.0/manifest.json` und fragt dann, ob es committen, den Tag
`v1.2.0` setzen, pushen und das GitHub-Release mit `manifest.json`, `display.bin`,
`sensorboard.bin` anlegen soll. Voraussetzungen: keine offenen Änderungen in `firmware/`
und `tools/`, privater Schlüssel vorhanden, `gh` angemeldet.

Die ELF-Dateien beider Boards bleiben lokal in `dist/release-<version>/` (nicht hochgeladen).
Sie werden gebraucht, um Backtraces oder Core Dumps einer per OTA installierten Version
auszuwerten, siehe `firmware/sensorboard/README.md` (Core Dump).

Die Geräte sehen immer nur das **neueste** Release (`/releases/latest/`). Ein Pre-Release
oder Entwurf wird ignoriert – damit lässt sich ein Release vorbereiten, ohne dass es
ausgeliefert wird.

Manifest (nur `version` wird ausgewertet, der Rest dient der Nachvollziehbarkeit):

```json
{ "version": "1.2.0", "date": "2026-12-06", "notes": "…",
  "display": { "size": 2297856, "sha256": "…" },
  "sensorboard": { "size": 1577984, "sha256": "…" } }
```
