# OTA-Update (Display + Sensorboard)

Updates kommen per PULL von GitHub Releases dieses Repos. Das Display prüft das
Manifest, zeigt einen Hinweis und installiert auf Knopfdruck erst das Sensorboard,
dann sich selbst.

## Partitionen

Beide Boards: `nvs`/`phy_init` wie vorher (Einstellungen bleiben erhalten),
`otadata` 0x10000, `ota_0` 0x20000 und `ota_1` 0x420000 mit je 4 MB.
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
