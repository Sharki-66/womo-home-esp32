# WoMoHome – Handbuch

Bedienung des digitalen Cockpits im Wohnmobil: was jede Anzeige bedeutet, was jede Taste macht und wie Geräte eingerichtet werden.

*Stand: 06.12.2026 (Display- und Sensorboard-Firmware von `main`). Bilder sind echte Screenshots des Displays.*

---

## Inhalt

1. [Die Geräte im Überblick](#1-die-geräte-im-überblick)
2. [Ein- und Ausschalten](#2-ein--und-ausschalten)
3. [Der Hauptbildschirm](#3-der-hauptbildschirm)
4. [Tippen, lange drücken, versteckte Flächen](#4-tippen-lange-drücken-versteckte-flächen)
5. [Statuszeile, Warnungen und Alarme](#5-statuszeile-warnungen-und-alarme)
6. [Wetter](#6-wetter)
7. [Konnektivität (Router, WLAN, LTE)](#7-konnektivität-router-wlan-lte)
8. [Einstellungen](#8-einstellungen)
9. [Geräte einrichten](#9-geräte-einrichten)
10. [Display-Licht, Ruhezeit und Strom sparen](#10-display-licht-ruhezeit-und-strom-sparen)
11. [Web-Dashboard und Parkhilfe](#11-web-dashboard-und-parkhilfe)
12. [Wenn etwas nicht geht](#12-wenn-etwas-nicht-geht)

---

## 1. Die Geräte im Überblick

| Gerät | Aufgabe |
|---|---|
| **Display** (7-Zoll-Touch, ESP32-S3) | Anzeige und Bedienung – alles in diesem Handbuch |
| **Sensorboard** (ESP32-S3) | misst Tanks, Batterien, Gas, Luft, Neigung; schaltet 12-V-Bordnetz, Multimedia und das Display |
| **GasBee** (bis zu 2) | Funk-Gaswaage unter der Gasflasche, mit Akku |
| **TankBee** (bis zu 3) | Funk-Füllstandssensor außen am Tank (Frisch, Grau, Fäkal), mit Akku |
| **Ruuvi-Tag** (bis zu 2) | Funk-Thermometer innen/außen, falls kein Kabelsensor angeschlossen ist |
| **Router RUTX11** | WLAN-Hotspot im Fahrzeug, Internet über LTE oder Campingplatz-WLAN, GPS |

Display und Sensorboard sprechen per Funk (ESP-NOW, verschlüsselt) miteinander. Das Display holt Wetter, Router-Status und GPS über das WLAN des Routers.

![Sensorboard](../../website/public/Sensor-Board.png)

*Platine des Sensorboards. TODO(Foto): aktuelles Foto des eingebauten Sensorboards mit Anschlüssen, Display von hinten, GasBee mit USB-Buchse.*

---

## 2. Ein- und Ausschalten

**Einschalten:** Das Sensorboard schläft nach dem Anlegen der Versorgung sofort wieder ein (Deep Sleep, kaum Stromverbrauch). Erst eine **Berührung der Touch-Fläche am Sensorboard** weckt es. Dann schaltet es das 12-V-Bordnetz und das Display ein.
TODO(Hardware): Lage der Touch-Fläche (Sensorboard GPIO6) im Fahrzeug beschreiben, mit Foto.

**Ausschalten:** **Ein/Aus-Taste** unten links (Nr. 15 im Bild) **lange drücken**. Das Sensorboard schaltet das 12-V-Bordnetz ab, schaltet das Display aus und geht in den Deep Sleep. Wieder einschalten wie oben per Touch-Fläche.

> Die Ein/Aus-Taste reagiert nur auf **langes** Drücken, damit das Bordnetz nicht versehentlich abgeschaltet wird.

---

## 3. Der Hauptbildschirm

![Hauptbildschirm mit Nummern](img/haupt-nummeriert.png)

| Nr. | Element | Bedeutung | Bedienung |
|---|---|---|---|
| 1 | **Multimedia** (Note) | Radio/Multimedia-Versorgung. Blau = ein, grau = aus | **Tippen** schaltet ein/aus. Geht nur bei eingeschaltetem 12-V-Bordnetz |
| 2 | **Verbindungs-Pille** | links WLAN-Symbol, Mitte „AP“ (grün = Display im Router-WLAN), rechts LTE-Empfang | **Tippen** öffnet [Konnektivität](#7-konnektivität-router-wlan-lte) |
| 3 | **Titel und Uhrzeit** | Uhrzeit vom Router/GPS bzw. der Uhr im Sensorboard | – |
| 4 | **Wettersymbol** | aktuelles Wetter am Standort | **Tippen** öffnet die [5-Tage-Vorhersage](#6-wetter) |
| 5 | **Luftwerte außen** | Luftdruck mit Trendpfeil, Feuchte, Temperatur | – |
| 6 | **Frischwasser-Werte** | Liter, Verbrauch in L/h (negativ = Verbrauch), Restlaufzeit in Stunden. Mit den Original-Tanksonden des Fahrzeugs bleiben Verbrauch und Restlaufzeit bei 0 | – |
| 7 | **Tanks** Frisch / Grau | Füllstand in %. Hinter dem Namen steht, welcher Sensor misst: **[V]** = Votronic-Sensor (stufenlos), **[B]** = Funksensor TankBee (stufenlos, neuer Wert alle 5 Minuten), **[S]** = Original-Tanksonde des Fahrzeugs (nur 0/25/50/75/100 %). Der Votronic hat Vorrang; meldet er nichts (nicht angeschlossen oder Tank leer), gilt die TankBee, zuletzt die Original-Sonde. Ein leerer Tank und eine abgezogene Sonde sehen gleich aus (0 %). Beim Frischwasser beginnt der Votronic-Sensor erst bei etwa 10 l zu messen: 0 % heißt dort „weniger als etwa 10 l“, darüber springt die Anzeige auf etwa 10 %. Farbe nach [Grenzwerten](#grenzwerte) | – |
| 8 | **220 V** (Blitz) | Landstrom: gelb = vorhanden, grau = nicht vorhanden | nur Anzeige |
| 9 | **Luftwerte innen** | Feuchte, Temperatur; mit Luftgütesensor zusätzlich bVOC, CO2 und IAQ (grün/orange/rot), über dem IAQ der Kalibrierstand „Kal. 0/3“ bis „Kal. 3/3“ (orange = IAQ noch unsicher, grün = voll kalibriert) | **Lange drücken** wechselt reihum: alle Werte → Luft als Text → nur Feuchte und Temperatur. Die Ansicht bleibt nach dem Ausschalten erhalten |
| 10 | **Gas-Werte** | „Gas (V)“ bzw. „(H)“ = zuletzt benutzte Flasche vorne/hinten, erkannt am sinkenden Gewicht; „(V+H)“ = beide nehmen ab, siehe [Gasleck](#gasleck-oder-umgeschaltet). Restgas in kg (ohne Flasche), Verbrauch in g/h, Restlaufzeit in Stunden. „nc“ = keine Messung | – |
| 11 | **Gasflaschen** Vorne / Hinten | Füllstand in % | **Lange drücken** → „Flasche gewechselt?“ (siehe [Gasflasche wechseln](#gasflasche-wechseln)) |
| 12 | **Neigung** | Pitch (vorn/hinten), Roll (seitlich), Himmelsrichtung | **Lange drücken** → „Neigung kalibrieren“ (siehe [Neigung nullen](#neigung-nullen)) |
| 13 | **Batterien** Board / Kfz | Spannung. Blau = Ladespannung (Laden aktiv), grün = gut, orange bei 12,0 V und darunter (Warnung), rot bei 11,5 V und darunter (Alarm). „nc“ = nicht angeschlossen | – |
| 14 | **Zahnrad** | – | **Tippen** öffnet die [Einstellungen](#8-einstellungen) |
| 15 | **Ein/Aus** (12-V-Bordnetz) | Grün = Bordnetz ein, grau = aus | **Lange drücken** schaltet aus (und das ganze System, siehe [Kapitel 2](#2-ein--und-ausschalten)) |
| 16 | **GPS** (Fadenkreuz) und Ortsname | Ort aus GPS bzw. letzter bekannter Position | **Tippen** zeigt 10 s lang die GPS-Details |
| 17 | **Datum** | – | – |
| 18 | **Statuszeile** | „Status: OK“ oder die wichtigste offene Meldung | **Tippen** quittiert die Meldung (siehe [Kapitel 5](#5-statuszeile-warnungen-und-alarme)) |
| 19 | **Licht** | Display-Hintergrundlicht. Gelb = an | **Tippen** schaltet das Display dunkel. Berührung irgendwo weckt es wieder |

**Drucktrend (Nr. 5):** Pfeil waagerecht = gleichbleibend, schräg auf/ab = langsam steigend/fallend, steil = schnell steigend/fallend. Schnell fallender Druck kündigt oft Wetterverschlechterung an.

**GPS-Details (Nr. 16):** Koordinaten, Höhe, Geschwindigkeit, Kurs, Anzahl Satelliten (SV), Genauigkeit und Uhrzeit des letzten Fixes.

![GPS-Details](img/gps-details.png)

**Kalibrierstand „Kal.“ (Nr. 9, alle Werte):** Der Luftgütesensor lernt laufend, was für ihn saubere Luft ist. 0 = startet gerade, 1 = noch unsicher (orange), 2 = kalibriert, 3 = voll kalibriert (grün). Erst ab 2 warnt die Statuszeile bei schlechter Luft. Nach einem Ortswechsel oder langer Standzeit kann der Wert wieder sinken, das ist normal.

TODO(Bild): Vollansicht Innenluft mit „Kal.“.

**Innenluft-Einfachansicht (Nr. 9):** nur Feuchte und Temperatur. In dieser Ansicht gibt es **keine Warnung und keinen Alarm bei schlechter Luft**, auch keinen Ton. Eine offene IAQ-Meldung verschwindet beim Umschalten. Wer gewarnt werden möchte, wählt „alle Werte“ oder „Luft als Text“.

![Einfachansicht Innenluft](img/innenluft-einfach.png)

**Luft als Text (Nr. 9):** Feuchte und Temperatur, darunter die Luftgüte in Worten:

| Text | IAQ | Farbe |
|---|---|---|
| Luft: sehr gut | bis 50 | grün |
| Luft: gut | 51–100 | gelbgrün |
| Luft: mäßig | 101–149 | gelb |
| Luft: schlecht | 150–249 (Warnung) | orange |
| Luft: sehr schlecht | ab 250 (Alarm) | rot |

„Luft: kalibriert ...“ in Grau: Der Luftgütesensor lernt nach dem Einschalten noch (einige Minuten bis Stunden). „Luft: --“: kein Luftgütesensor (z. B. Ruuvi-Tag statt BME680).

TODO(Bild): Textansicht Innenluft.

---

## 4. Tippen, lange drücken, versteckte Flächen

- **Tippen** = kurz berühren. **Lange drücken** = etwa 1 s gedrückt halten.
- Ist das Display dunkel, weckt die **erste Berührung nur das Display** – es wird dabei nichts ausgelöst.
- **Stromanzeige** (rechts, schwarzes Kästchen mit V / mA / W): Eigenverbrauch von Sensorboard und Display. **Lange drücken** blendet sie aus und wieder ein.
- **Leistungsmonitor** (FPS/CPU und „Sensor: N Pakete“, nur in Entwicklungs-Firmware): unsichtbare Fläche rechts in der Mitte **lange drücken**.
- **Screenshot** (nur wenn in der Firmware eingeschaltet): Ecke oben rechts lange drücken. Erfolgston = gespeichert auf der SD-Karte.

![Hauptbildschirm mit Strom- und Leistungsanzeige](img/haupt-mit-einblendungen.png)

---

## 5. Statuszeile, Warnungen und Alarme

Die Statuszeile (Nr. 18) zeigt **„Status: OK“** oder die wichtigste Meldung mit ihrem Grund, z. B. „Status: Warnung (Gas Vorne 8%)“, „Status: Fehler (Wasser 0%)“ oder „Status: Warnung (Tank: keine Daten)“. „Fehler“ ist die Alarmstufe. Sind weitere Meldungen offen, steht ihre Anzahl hinter der Klammer: „Status: Fehler (Wasser 0%) +3“ heißt drei weitere Meldungen. Der Wert in der Klammer läuft mit, solange die Meldung ansteht. Die höchste erreichte Stufe bleibt bis zum Quittieren stehen, auch wenn der Wert sich inzwischen gebessert hat, z. B. „Status: Fehler (Wasser 19%)“. Der Wert beim Auslösen steht im Meldungsprotokoll.

| Kürzel | Quelle |
|---|---|
| Gas Vorne / Hinten … % | Gasflasche unter Grenzwert (Füllstand dahinter) |
| Gas: jetzt Vorne? / Hinten? | Die andere Gasflasche gibt Gas ab, siehe [Gasleck oder umgeschaltet?](#gasleck-oder-umgeschaltet) |
| **GASLECK? V+H** | Beide Gasflaschen werden leichter: **Ventile schließen**, siehe [Gasleck oder umgeschaltet?](#gasleck-oder-umgeschaltet) |
| Wasser … % | Frischwasser unter Grenzwert |
| Abw. … % | Grauwasser über Grenzwert |
| Bat | Batteriespannung niedrig |
| Gas / Tank / Bat: keine Daten | Sensorboard ist erreichbar, schickt diese Werte aber seit 3 Sendeintervallen nicht mehr (normal 30 s, bei dunklem Display 3 min) |
| Sensor | keine Daten vom Sensorboard |
| IAQ | schlechte Innenluft (IAQ ab 150 Warnung, ab 250 Alarm). Nicht, wenn innen nur Feuchte und Temperatur angezeigt werden |
| Tarif | Mobilfunk-Tarif läuft ab oder ist abgelaufen |
| Daten | Mobilfunk-Restvolumen unter Grenzwert |
| GasBee | Akku einer Gaswaage unter 10 % oder Laden unter 0 °C |
| TankBee | Akku eines Tanksensors unter 10 % |
| Druck … / … | Die beiden Luftdrucksensoren (innen und außen) weichen mehr als 0,5 hPa von ihrem üblichen Abstand ab, 10 Minuten lang – ein Sensor misst vermutlich falsch. Den üblichen Abstand lernt das Display in den ersten 24 Stunden (bis dahin meldet es erst ab 2 hPa) und nach jeder neuen Ruuvi-Zuordnung neu. Nur mit zwei echten Drucksensoren |

**So funktionieren Meldungen:**
- Eine neue Warnung oder ein neuer Alarm erzeugt einen **Ton** (bei eingeschalteten Systemtönen) und kann das dunkle Display einschalten (Einstellung „Bei Meldung einschalten“).
- Meldungen **bleiben stehen**, auch wenn der Wert wieder gut ist – damit nichts unbemerkt durchrutscht.
- **Tippen auf die Statuszeile quittiert** die angezeigte Meldung; die nächste offene rückt nach.
- Eine quittierte Meldung verschwindet, sobald der Wert wieder etwa 3 s lang in Ordnung ist. Solange der Wert schlecht bleibt, kommt sie nach dem Quittieren nicht wieder – erst wenn es schlimmer wird (Warnung → Alarm).
- Die **Farben der Anzeigen** (Tank, Flasche, Batterie) zeigen dagegen immer den aktuellen Zustand.

### Gasleck oder umgeschaltet?

Das System wiegt beide Flaschen und merkt so, welche Gas abgibt. Gedacht ist es für Anlagen, bei denen **von Hand umgeschaltet** wird und immer nur eine Flasche in Betrieb ist.

**„Gas: jetzt Hinten?“ (Warnung):** Die andere Flasche hat 50 g verloren. Selbst umgeschaltet? Dann die Meldung antippen, fertig. **Nicht umgeschaltet? Dann Ventile schließen und die Anlage prüfen.**

**„GASLECK? V+H“ (Alarm):** Beide Flaschen werden abwechselnd leichter. Bei Umschaltung von Hand darf das nicht sein.
1. Offene Flammen löschen, nicht rauchen, keine elektrischen Schalter betätigen – auch nicht am Display.
2. Beide Flaschenventile schließen.
3. Türen und Fenster öffnen, Fahrzeug verlassen.
4. Gasanlage prüfen lassen, bevor sie wieder benutzt wird.

> **Das ist kein Gaswarner und ersetzt keinen.** Ein Leck an der benutzten Flasche oder in der Leitung sieht aus wie normaler Verbrauch und wird nicht gemeldet. Kleine Lecks fallen erst nach Stunden auf (bei 20 g/h die Warnung nach etwa 2,5 Stunden, der Alarm nach etwa 6 Stunden). Ist das Sensorboard aus, gibt es keine Meldung. Der Ton kommt nur bei eingeschalteten Systemtönen, das dunkle Display geht nur an, wenn „Bei Meldung einschalten“ nicht auf „Nie“ steht.

Wer innerhalb von 24 Stunden dreimal von Hand hin- und herschaltet, löst den Alarm ebenfalls aus. Nach „Flasche gewechselt?“ beginnt die Zählung neu.

### Meldungsprotokoll

**Lange drücken auf die Statuszeile** öffnet das Fenster „Meldungen“. Dort steht jede Meldung mit Datum und Uhrzeit, die neueste oben:

| Eintrag | Bedeutung |
|---|---|
| Warnung (gelb) / Alarm (rot) | Meldung kam bzw. wurde schlimmer, mit Grund und Wert, z. B. „Gas: Gas Vorne 8%“ |
| Quittiert (blau) | durch Antippen der Statuszeile bestätigt |
| Wieder OK (grün) | Wert ist wieder in Ordnung (nach etwa 3 s) |
| Display gestartet | mit Startgrund, z. B. Einschalten, Update, Absturz |

Fehlte bei einer Meldung noch die Uhrzeit (kurz nach dem Einschalten), steht stattdessen die Zeit seit dem Start („+0:02 h“). **Löschen** leert das Protokoll (mit Rückfrage). Das Protokoll liegt auf der SD-Karte (`logs/meldungen.csv`, am PC z. B. mit einer Tabellenkalkulation lesbar) und bleibt über Neustarts erhalten; im Fenster stehen die letzten 200 Einträge. Ohne SD-Karte gehen die Einträge beim Ausschalten verloren.

TODO(Bild): Screenshot mit Warnung in der Statuszeile.

---

## 6. Wetter

Tippen auf das Wettersymbol (Nr. 4) öffnet die 5-Tage-Vorhersage für den aktuellen Standort: Symbol, Höchst-/Tiefsttemperatur, Regenwahrscheinlichkeit und -menge, Sonnenstunden, Wind. Oben rechts Sonnenauf- und -untergang. Unten stehen Wetterwarnungen.

![5-Tage-Vorhersage](img/wetter-vorhersage.png)

Die Warnungen (Sturm, Starkregen, Schnee, Gewitter, Glätte, Frost, Hitze) sind eine **eigene Auswertung der Open-Meteo-Vorhersage, keine amtliche Warnung**. Bei einer neuen Unwetterwarnung erscheint ein Hinweisfenster.

### Standort von Hand

Ohne GPS (kein RUTX11 oder kein GPS-Empfang) kennt das Display den Standort nicht. Dann den Ort von Hand setzen: in der 5-Tage-Vorhersage auf den **Ortsnamen** oder den **Stift** daneben tippen.

1. Ort eingeben, **Umlaute weglassen** („Munchen“, „Koln“ findet München und Köln). Postleitzahlen werden nicht gefunden.
2. **Suchen** (oder OK auf der Tastatur).
3. Den richtigen Ort in der Liste antippen. Wetter, Ortsname und Sonnenzeiten wechseln sofort.

**Löschen** entfernt den Ort wieder. Liefert der Router GPS, hat das GPS Vorrang. Der Ort von Hand gilt erst wieder, wenn kein GPS mehr da ist (z. B. „Kein Router“ in den Einstellungen).

---

## 7. Konnektivität (Router, WLAN, LTE)

Tippen auf die Verbindungs-Pille (Nr. 2) öffnet:

![Konnektivität](img/konnektivitaet.png)

| Bereich | Bedeutung | Bedienung |
|---|---|---|
| **AP / HotSpot** | WLAN des Routers im Fahrzeug, mit Signalstärke | – |
| **WLAN** | Verbindung des Routers nach außen, z. B. Campingplatz-WLAN | Schalter ein/aus, **Netzwerksuche** wählt ein neues Netz |
| **LTE** | Mobilfunk des Routers mit Anbieter und Signal | Schalter ein/aus |

Der grüne Punkt hinter jedem Bereich zeigt, ob die Verbindung steht.

Ist unter Einstellungen → AP **Kein Router** gewählt, fehlen WLAN und LTE. Stattdessen steht dort ein Hinweis. In der Verbindungs-Pille zeigt das WLAN-Symbol dann das eigene WLAN des Displays, das LTE-Symbol ist aus.
**Tippen auf das WLAN-Symbol in der Titelleiste** zeigt die Status-LEDs des Routers (Strom, WLAN, LTE-Balken, SIM):

![Router-Status](img/router-leds.png)

---

## 8. Einstellungen

Zahnrad (Nr. 14) tippen. Oben die Reiter, rechts oben das rote **×** zum Schließen.

### Grenzwerte

![Grenzwerte](img/einst-grenzwerte.png)

Für Gasflaschen, Frischwasser und Grauwasser je ein Wert für **Warnung** und **Alarm**, mit **−** / **+** einstellbar. Bei Gas und Frischwasser gilt: darunter = Meldung; bei Grauwasser: darüber = Meldung.

### Sensoren

![Sensoren](img/einst-sensoren.png)

- **Temperatur (Ruuvi-Tag)**, Innen und Außen: zeigt den zugeordneten Ruuvi-Tag mit Batteriespannung, darunter seine Wettersensoren („Temp · Feuchte · Druck“, ohne Drucksensor „Temp · Feuchte“). Wird ein Tag 5 Minuten lang nicht empfangen (leere Batterie, zu weit weg), zeigt der Hauptbildschirm „--“ statt des letzten Werts. **Scan** sucht Tags in der Nähe (siehe [Ruuvi-Tag zuordnen](#ruuvi-tag-zuordnen)), **×** entfernt die Zuordnung. „Bus-Sensor aktiv (Vorrang)“ = ein Kabelsensor ist angeschlossen, der Ruuvi wird nicht gebraucht.
- **Gaswaage (GasBee)**, Flasche A (vorne) und B (hinten): Zustand der Gaswaage mit Akku. **Einrichten** startet den [Assistenten](#gaswaage-gasbee-einrichten), **×** entfernt die Zuordnung. „Kabelwaage aktiv (Vorrang)“ = eine Waage am Kabel ist angeschlossen und hat Vorrang.

- **Tanksensor (TankBee)**, Frisch, Grau und Fäkal (nach unten wischen): Füllstand und Akku. **Einrichten** startet den [Assistenten](#tanksensor-tankbee-einrichten), **×** entfernt die Zuordnung. Der Fäkaltank wird nur hier angezeigt, nicht auf dem Hauptbildschirm.

### LTE

![LTE / Mobilfunk-Tarif](img/einst-lte.png)

Erinnerung an das Aufladen des Prepaid-Tarifs:

| Zeile | Bedeutung |
|---|---|
| Hinweis vor Ablauf | so viele Tage vor dem Ablauf kommt die Meldung „Tarif“ |
| Warnung Restvolumen | unter diesem Restvolumen kommt die Meldung „Daten“ |
| Termin (manuell) | nächster Ablauftermin, mit −/+ verstellbar, **×** löscht ihn |
| Heute aufgeladen | setzt den Termin auf heute + Rhythmus |
| Rhythmus | Tippen wechselt zwischen 4 Wochen, 30 Tage, 1 Monat |

Darunter steht das automatisch vom Anbieter gelesene Datum (pass.telekom.de), falls vorhanden; es hat Vorrang vor dem manuellen Termin. **×** daneben verwirft es (z. B. nach einem Tarifwechsel – es wird beim nächsten Abruf neu gelesen). Ganz unten: nächster Ablauf.

### AP

![AP / WLAN-Verbindung](img/einst-ap.png)

WLAN, in das sich **Display und Sensorboard** einwählen (normalerweise der Router-Hotspot). Links das gespeicherte Netz, rechts das Netz und die Signalstärke des Sensorboards. **Netze suchen** wählt ein anderes Netz, siehe [WLAN wechseln](#wlan-wechseln).

**Router:** **RUTX11** (Standard) oder **Kein Router**. „Kein Router“ wählen, wenn statt des RUTX11 ein anderer Router, ein Handy-Hotspot oder ein Campingplatz-WLAN genutzt wird. Dann fragt das Display keinen Router mehr ab. Es gibt keine WLAN-/LTE-Steuerung, kein GPS und keine Tarif-Erinnerung (Reiter LTE gesperrt). Messwerte, Alarme und Schalten laufen unverändert, Display und Sensorboard funken direkt miteinander. Für das Wetter den [Standort von Hand](#standort-von-hand) setzen. Wichtig: Display und Sensorboard ins **selbe WLAN**, sonst finden sie sich nicht.

### System

![System](img/einst-system.png)

| Einstellung | Bedeutung |
|---|---|
| Systemtöne | Töne bei Warnung, Alarm, Erfolg/Fehler |
| Touch-Klick | Klickgeräusch bei jeder Berührung |
| Sprache | Deutsch / English |
| Zeit / RTC | Uhrzeit-Quelle, letzte Synchronisation, Zustand der Uhren-Batterie im Sensorboard: „OK (> 2,5 V)“ oder „SCHWACH“. Die Uhr meldet nur, ob die Knopfzelle unter 2,5 V gefallen ist, eine Spannung kann sie nicht messen. |
| Display-Aus-Automatik | **EIN**: Display geht nach der eingestellten Zeit ohne Berührung aus, mit **−** / **+** 1–5 Minuten (Start 3 Minuten). **AUS** (Standard): tagsüber bleibt es an (nachts siehe Nachtruhe) |
| Nachtruhe 22-8 Uhr | **EIN** (Standard): nachts geht das Display nach spätestens 5 Minuten ohne Berührung aus, auch wenn die Display-Aus-Automatik AUS ist, und nur ein Alarm schaltet es ein. **AUS**: nachts wie tagsüber |
| Bei Landstrom immer an | **EIN**: Solange Landstrom da ist, bleibt das Display tagsüber an (die Display-Aus-Automatik zählt dann nicht). Kommt der Landstrom, geht ein dunkles Display tagsüber von selbst an. Die Nachtruhe gilt weiter. **AUS** (Standard): wie ohne Landstrom |
| Bei Meldung einschalten | dunkles Display bei **Nie**, **Nur Alarm** oder **Warnung + Alarm** einschalten |

### Software

Zeigt die Firmware-Version von **Display** und **Sensorboard** (mit dem Grund seines letzten Starts, z. B. „Touch“ oder „Unterspannung“) und die **neueste Version** auf dem Update-Server. Bei einem Fehler steht der technische Grund in Klammern dahinter – den bei Problemen bitte mitteilen. Das Display sucht einmal am Tag selbst nach neuer Software (Internet nötig). Gibt es eine, sind der **Punkt am Zahnrad** und der Reiter **Software** orange.

| Taste | Wirkung |
|---|---|
| Nach Updates suchen | sofort nachsehen statt auf die tägliche Prüfung zu warten |
| Installieren | zweimal tippen („Wirklich installieren?“) – siehe [Software aktualisieren](#software-aktualisieren) |

TODO(Bild): Reiter Software mit verfügbarem Update.

### Service (mit PIN)

Den Titel **„Einstellungen“ 5 Sekunden gedrückt halten** → Abfrage der Service-PIN. Danach erscheint der Reiter **Service** mit der **Sensorboard-Kopplung**:
- zeigt, mit welchem Sensorboard das Display gekoppelt ist,
- **Neu koppeln** nur beim Tausch des Sensorboards: altes Board ausschalten, neues einschalten, dann „Neu koppeln“ (60 s Zeit). Ein neues Display koppelt sich selbst.

TODO(Bild): Service-PIN-Abfrage und Service-Reiter.

---

## 9. Geräte einrichten

### Gaswaage (GasBee) einrichten

Einstellungen → Sensoren → bei Flasche A oder B **Einrichten**.

![Gaswaage suchen](img/gasbee-suche.png)

1. **Gaswaage per USB-Kabel mit Strom verbinden** (ein USB-Ladegerät genügt). Nur die Waage, die eingerichtet werden soll – die an USB steckende Waage wird automatisch erkannt, eine Auswahl ist nicht nötig.
2. „Gaswaage gefunden“ → **Übernehmen**. War sie schon einer Flasche zugeordnet, wird sie umgehängt.
3. **Kalibrieren** (beim ersten Mal nötig, sonst „Später“ bzw. „Fertig“):
   - **Schritt 1 von 2:** Waage leeren – keine Flasche, nichts auflegen – **Weiter**.
   - **Schritt 2 von 2:** Gegenstand mit bekanntem Gewicht auflegen (z. B. vollen Wasserkanister, 0,5 bis 200 kg), Gewicht **in Gramm** eintippen, **Weiter**.
   - Das Display prüft das Ergebnis (± 1 %, mindestens ± 50 g). Passt es nicht, **Wiederholen**.
4. **Fertig.** Das USB-Kabel kann abgezogen werden.

Hinweise: Akku der Gaswaage **nicht unter 0 °C laden**. Eine unkalibrierte Waage zeigt keinen Gasstand. Während des Assistenten löst die Flasche keinen Gas-Alarm aus.

TODO(Bild): „Gaswaage gefunden“, Schritt 1 und Schritt 2.

### Tanksensor (TankBee) einrichten

Einstellungen → Sensoren → nach unten wischen → bei Frisch, Grau oder Fäkal **Einrichten**.

1. **Tanksensor per USB-Kabel mit Strom verbinden** (eine Powerbank genügt), nur den Sensor für diesen Tank.
2. „Tanksensor gefunden“ → **Übernehmen**. War er schon einem anderen Tank zugeordnet, wird er umgehängt.
3. **OK**, USB-Kabel abziehen.

Ein nicht kalibrierter Sensor zeigt „kein Füllstand“, der Hauptbildschirm nutzt so lange die Original-Sonde. Kalibriert wird derzeit mit der App nRF Connect (siehe [TankBee-Anleitung](../../firmware/tankbee_nrf/README.md#kalibrierung)).

TODO(Bild): Abschnitt „Tanksensor“ und „Tanksensor gefunden“.

### Ruuvi-Tag zuordnen

Einstellungen → Sensoren → bei Innen oder Außen **Scan**. Nach kurzer Suche erscheint die Liste aller Tags in der Nähe mit Temperatur und Signalstärke. Den gewünschten antippen – fertig.

![Ruuvi-Tag wählen](img/ruuvi-auswahl.png)

Tipp: Den richtigen Tag erkennt man an der Temperatur (kurz in die Hand nehmen) oder an der stärksten Signalstärke, wenn man ihn ans Display hält.

### WLAN wechseln

Einstellungen → AP → **Netze suchen**, Netz wählen, Passwort eingeben (mindestens 8 Zeichen; offene Netze ohne Passwort sind nicht erlaubt). Das **Auge** rechts im Feld zeigt das Passwort im Klartext an und verbirgt es wieder (geschlossenes Auge = verborgen). Das gilt auch für das WLAN-Passwort in der Konnektivität und die Abfrage des bisherigen Passworts, nicht für die Service-PIN.
- Zum Wechseln muss zuerst das **bisherige Passwort** bestätigt werden (Schutz gegen Verstellen). Nach zu vielen Fehlversuchen ist die Eingabe kurz gesperrt.
- Das Display gibt die Zugangsdaten an das Sensorboard weiter. Das Sensorboard **testet** sie erst: Klappt die Verbindung nicht, kehrt es zum alten Netz zurück. Rechts steht dabei „Sensorboard: wechselt WLAN …“.
- Antwortet das Sensorboard nicht, fragt das Display: **„Sensorboard nicht erreicht – trotzdem wechseln?“**. Wechselst du trotzdem, sucht das Sensorboard das Display danach selbst und holt sich die Zugangsdaten. Das dauert bis etwa 2 Minuten, solange fehlen die Messwerte.
- Klappt die Verbindung des Displays mit dem neuen Netz nicht (z. B. falsches Passwort), geht es von selbst ins bisherige Netz zurück. Die Statuszeile zeigt dann „– zurück zu …“.
- **Netze aus mehreren Access Points** mit gleichem Namen (z. B. Campingplatz, eigenes Mesh): Das Sensorboard verbindet sich immer mit dem Access Point auf dem Funkkanal des Displays. Display und Sensorboard brauchen denselben Kanal, sonst bekommt das Display keine Messwerte.

### Gasflasche wechseln

Nach dem Tausch einer Flasche die **Flasche auf dem Hauptbildschirm lange drücken** → „Flasche gewechselt?“ → **Ja**. Damit beginnt die Verbrauchsrechnung für diese Flasche neu, und die nächste Messung gilt als volle Flasche. Erst drücken, wenn die neue Flasche auf der Waage steht. Mit der GasBee dauert es bis zu 5 Minuten, bis der neue Stand erscheint. Welche Flasche benutzt wird, erkennt das System weiter selbst.

TODO(Bild): Abfrage „Flasche gewechselt?“.

### Neigung nullen

Fahrzeug **waagerecht** hinstellen (z. B. auf ebenem Platz, mit Wasserwaage geprüft), dann **Pitch/Roll lange drücken** → „Neigung kalibrieren“ → **OK**. Pitch und Roll zeigen danach 0°.

TODO(Bild): Abfrage „Neigung kalibrieren“.

### Software aktualisieren

1. Zahnrad → Reiter **Software** → **Installieren** zweimal tippen.
2. Erst lädt das **Sensorboard** die neue Software und startet neu (Fortschrittsbalken), dann das **Display**. Während das Display lädt, ist der **Bildschirm etwa 2 Minuten dunkel**, danach startet es selbst neu. Dauer insgesamt etwa 5 Minuten.
3. **Währenddessen nicht ausschalten.** Geht trotzdem etwas schief (Stromausfall, Abbruch, neue Software startet nicht richtig), arbeitet das Gerät beim nächsten Start mit der **alten Software** weiter. Einfach erneut installieren.

Das Gerät nimmt nur Software an, die vom Hersteller signiert ist.

### Sensorboard tauschen

Siehe [Service](#service-mit-pin) → „Neu koppeln“. Die Zuordnung von Gaswaagen und Ruuvi-Tags überträgt das Display danach **automatisch** an das neue Sensorboard (innerhalb von etwa 10 s).

---

## 10. Display-Licht, Ruhezeit und Strom sparen

- **Licht-Taste** (Nr. 19) tippen: Display wird dunkel und bleibt dunkel, bis man es berührt.
- **Nachtruhe 22–8 Uhr** (abschaltbar, siehe [System](#system)): Das Display geht nach spätestens 5 Minuten ohne Berührung aus (bzw. früher, wenn die Display-Aus-Automatik kürzer eingestellt ist), um 8 Uhr wieder an. Nachts weckt nur ein Alarm.
- **Display-Aus-Automatik:** siehe [System](#system).
- **Bei Meldung einschalten:** Ein dunkles Display geht bei Warnung/Alarm von selbst an (einstellbar).
- **Eco-Modus:** Ist das Display dunkel und **kein Landstrom** da, spart das Sensorboard Strom (seltener messen, WLAN zum Router getrennt, Web-Dashboard dann nicht erreichbar). Mit dem Einschalten des Displays ist sofort alles wieder aktuell.

---

## 11. Web-Dashboard und Parkhilfe

Wenn Handy oder Laptop im Router-WLAN sind:

| Adresse | Inhalt |
|---|---|
| `http://Womo-Sensor.local/` | Dashboard mit allen Messwerten |
| `http://Womo-Sensor.local/horizon.html` | **Parkhilfe**: künstlicher Horizont mit Roll/Pitch – praktisch beim Ausrichten mit Auffahrkeilen |

Aus Sicherheitsgründen kann man über das Web nur **Multimedia schalten, Gasflasche-gewechselt melden und die Neigung nullen**. 12 V, WLAN und Geräte-Zuordnung gehen nur am Display.

![Parkhilfe](../../website/public/photos/Screen18.png)

Im Eco-Modus (Display dunkel, kein Landstrom) ist das Dashboard nicht erreichbar – Display kurz antippen.

---

## 12. Wenn etwas nicht geht

| Problem | Ursache / Lösung |
|---|---|
| Display schwarz | Berühren. Bleibt es schwarz: Sensorboard schläft → Touch-Fläche am Sensorboard berühren ([Kapitel 2](#2-ein--und-ausschalten)) |
| Statuszeile „Sensor“, keine Messwerte | Sensorboard aus oder außer Reichweite. Nach Tausch des Sensorboards: [Neu koppeln](#service-mit-pin) |
| Gasflasche zeigt „nc“ | keine Waage angeschlossen, Gaswaage nicht zugeordnet oder **nicht kalibriert** → [Einrichten](#gaswaage-gasbee-einrichten) |
| Batterie zeigt „nc“ | Messleitung nicht angeschlossen |
| Multimedia lässt sich nicht einschalten | 12-V-Bordnetz ist aus → zuerst Ein/Aus-Taste lange drücken |
| Keine Wetterdaten / kein Ort | Display hat kein Internet: [Konnektivität](#7-konnektivität-router-wlan-lte) prüfen (LTE, Tarif abgelaufen?). Ohne GPS: [Standort von Hand](#standort-von-hand) setzen |
| Meldung „Tarif“ oder „Daten“ | Prepaid-Guthaben aufladen, danach in [LTE](#lte) **Heute aufgeladen** |
| Web-Dashboard nicht erreichbar | Eco-Modus: Display antippen; Handy im Router-WLAN? |
| „Keine Verbindung zum Update-Server“ | Display hat kein Internet → [Konnektivität](#7-konnektivität-router-wlan-lte) prüfen |
| „Uhrzeit noch nicht gestellt“ beim Update | kurz nach dem Einschalten: etwas warten, dann erneut **Nach Updates suchen** |
| „Sensorboard antwortet nicht“ beim Update | Sensorboard aus oder ohne WLAN (Reiter [AP](#ap) zeigt rechts oben sein WLAN); dann erneut **Installieren** |
| Gaswaage wird beim Einrichten nicht gefunden | USB-Kabel und Ladegerät prüfen; nur **eine** Gaswaage an USB; nicht zu weit vom Sensorboard |

---

*Für Entwickler: Technische Details stehen in `firmware/display/README.md`, `firmware/sensorboard/README.md` und den jeweiligen `CLAUDE.md`. Dieses Handbuch wird bei Änderungen an Bedienung oder Anzeigen mitgepflegt.*
