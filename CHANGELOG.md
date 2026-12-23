# Changelog OFM-WelcomeIP

## Unveröffentlicht

### Hinzugefügt
- **Statusseite im WebInterface** (`/wip`, nur mit `OPENKNX_WEBSERVER`): Verbindung, Kanäle und
  die Geräte am Smart Access Point mit Seriennummer, live aktualisiert. Der Knopf „Geräte
  abfragen“ entspricht dem Konsolenbefehl `wip devices`. Einen Türöffner gibt es dort bewusst
  nicht, weil der Webserver keine Anmeldung hat.
- **Klingeln über SIP:** Das Modul meldet sich als weiteres Gerät am SIP-Server des Smart
  Access Point an (TCP 5060, Digest) und erkennt einen Ruf sofort beim Klingeln. Es nimmt nie
  ab; alle anderen Geräte klingeln weiter. Neues Modulobjekt *Klingeln (sofort)*, wahlweise
  als Impuls oder solange der Ruf läuft (Ende per CANCEL). Es speist auch *Klingeln (Sammel)*.
  Voraussetzung: Die Innenstation leitet Rufe an ein eigenes SIP-Konto weiter.
- **Eigener SIP-Server:** Neue Parameter *SIP-Server (IP-Adresse)* und *SIP-Port (TCP)*. Damit
  meldet sich das Modul statt am Smart Access Point an einer Telefonanlage an (z. B. MikoPBX,
  SIP über TCP). 0.0.0.0 = Smart Access Point wie bisher. Der Speicheraufbau bleibt gleich.
- Der Parameterblock des Moduls wächst um 80 Byte (SIP-Konto und -Passwort). Die Kanäle und
  alle folgenden Module verschieben sich im Parameterspeicher.

### Geändert
- Datenformat der lokalen API an einem Smart Access Point Pro V6.68 bestätigt und umgesetzt:
  Topics `wipapi/<benutzer>/configuration/query|response`, `datapoint/set|response`,
  `heartbeat` und `notification`; Setzen als `{"attributes":{"value":…},"path":"<serie>/chXXXX/idpXXXX"}`;
  Ausgangsdatenpunkte heißen `odpXXXX` (bisher angenommen `oidpXXXX`). Damit entfallen die
  Platzhalter `TODO(Stufe2)`.
- Ein Ruf an der Außenstation kommt als Objekt auf `ch0002`, aber erst wenn er **endet**
  (Auflegen oder etwa 30 s ohne Annahme), einmal je Ruf. Das Klingelobjekt meldet deshalb
  bis zu 30 s zu spät; sofort meldet den Ruf nur der SIP-Server (siehe *Klingeln über SIP*).
- Heartbeat alle 25 s statt 30 s, damit er sicher innerhalb der 30-s-Grenze bleibt.
- Voreinstellung der Verbindung jetzt **Port 1883 ohne TLS**: Port 8883 verlangt ein
  Client-Zertifikat der SmartAP-eigenen CA. Hinweistext zum Benutzernamen korrigiert
  (Kleinbuchstaben, Geräte dem Benutzer zuordnen).
- Das Kanalobjekt *Klingeln* heißt jetzt *Ruf beendet* und sendet immer einen Impuls. Die
  Betriebsart *solange der Ruf läuft* ist dort ausgeblendet: Ohne Rufende-Meldung blieb das
  Objekt bis zur nächsten Neuverbindung auf 1.
- Öffnungsweg *Über die Außenstation* sendet ohne `is_secondlock`, wie im Test am Gerät.
- Türstatus nur noch beim IP-Schaltaktor. `ch0000` der Außenstation ist kein Türkontakt.
- Kanaltyp *Innenstation* entfernt: Die Firmware wertete ihn nicht aus, und was eine
  Innenstation über die API meldet, ist unbekannt.
- Generischer Datenpunkt: Auswahl *Datentyp* entfernt. Sie bot 5.010 und 5.001 an, die
  Objekte sind aber 1 Bit groß und die Firmware kennt nur 1.001.
- Experteneinstellungen zeigen je Gerätetyp nur die Felder, die wirken: Außenstation Klingeln
  und Türöffner, IP-Schaltaktor Türstatus. Vorgabe für den Türöffner-Kanal jetzt 1 (Schloss der
  Außenstation, am Gerät bestätigt) statt 2; mit 2 öffnete ein eingeschalteter, aber
  unveränderter Expertenmodus die Tür nicht mehr.
- ETS-Hinweis und Hilfe: Ein IP-Schaltaktor ist unter V6.68 über die API nicht erreichbar,
  die Tür über die Außenstation öffnen. Hilfetexte zu Klingeln, Gerätetyp, Türöffner und
  Voraussetzungen an das geprüfte Verhalten angepasst.

## 0.2.0 - 2026-09-28

### Hinzugefügt
- Kanal-Parameter **Suspendiert** (Nein/Ja) im Kanaldefinitions-Block jedes Geräts. Das Gerät
  bleibt vollständig parametriert, wird aber nicht ausgeführt — hilfreich bei der Fehlersuche.
  Suspendierte Kanäle tragen im ETS-Baum ein **⛔** vor der Beschreibung.
- Die Objekte Verbindung, Diagnose, Klingeln (Sammel) und Sperre (alle) sind unter
  *Allgemein → Objekte* einzeln zuschaltbar.
- Die Funktionen des Smart Access Point sind ebenfalls einzeln zuschaltbar (Klingeln,
  Stummschaltung, Tag/Nacht, Binärein-/-ausgang, Alarm, Sabotage) statt nur gemeinsam
  über einen Schalter. Vorbelegt ist nur Klingeln.
- Echte Parameter-Reserve: Der modulweite Parameterblock ist jetzt fest 144 Byte groß
  (Platzhalter im letzten Byte, Muster aus OGM-Common). Die bisher nur per Kommentar
  „freigehaltenen“ Bytes waren keine Reserve, der Producer packt dicht. Künftige globale
  Parameter verschieben die nachfolgenden Module damit nicht mehr.
  **Der Block wächst dadurch einmalig; die Applikation in der ETS aktualisieren und das
  Gerät neu programmieren.**

### Fixed
- In der Kanalauswahl deaktivierte Geräte wurden trotzdem angelegt: `createChannel()` hat
  `Kanalaktivität` bisher nicht ausgewertet.

### Änderungen
- Kein eigener Parameter „Modul aktiv“ mehr: Das Modul ist immer aktiv und wird bei Bedarf in der
  Modulliste von OpenKNX abgeschaltet; die Firmware wertet dieses Häkchen aus. Bit 0 von Byte 0
  bleibt frei, das Speicherlayout ändert sich nicht.
- KO-Namen und Objektfunktionen vereinheitlicht: „Welcome [Kanal]: Eingang/Ausgang, Wert“. Kanalobjekte zeigen die
  Kanalbeschreibung im Namen.

## 0.1.0 - 2026-09-28

Erste Fassung. Anbindung der Busch-Welcome-IP-Türkommunikation an KNX über die
lokale API des Smart Access Point (MQTT). Klingeln, Türöffnen, Türstatus und die
Ausgänge des IP-Schaltaktors. Video und Ton bleiben bewusst außen vor.

### Hinzugefügt
- **ETS-Applikation** mit den Seiten „Allgemein“ und „Kanalauswahl“ sowie 8 Gerätekanälen.
  Kanaltypen: Außenstation, IP-Schaltaktor H8304, Innenstation, generischer Datenpunkt.
- **Kanalauswahl nach OpenKNX-Standard** (eigener Tab mit Übersichtstabelle). Deaktivierte
  Kanäle erscheinen nicht im ETS-Baum.
- **Türöffnen** mit wählbarem Öffnungsweg (IP-Aktor potenzialfreier Ausgang, IP-Aktor
  Türöffner-Kontakt, IP-Aktor Lichtkanal, Außenstation), Sperrobjekt und Rückmeldung.
- **Klingelsignal** als Gruppenobjekt, wahlweise als Impuls oder für die Dauer des Rufs,
  mit Sperrzeit gegen Mehrfachauslösung. Zusätzlich ein Sammelobjekt über alle Kanäle.
- **SmartAP-Funktionen** auf der Seite „Allgemein“: Klingeln, Stummschaltung,
  Tag/Nacht-Umschaltung, Binärein- und -ausgang, Alarm und Sabotage.
- **Experten-Parameter je Kanal** zum Überschreiben von Kanal- und Datenpunktnummer.
  Die Vorgabewerte stammen aus der Referenztabelle des ABB-Entwicklerportals, die nicht
  gegen Firmware-Versionen dokumentiert ist.
- Konsolenbefehle `wip`, `wip connect`, `wip devices`, `wip set`, `wip raw` zur Diagnose.
- MQTT über TLS (nur ESP32), wahlweise ohne Zertifikatsprüfung oder gegen ein Zertifikat.

### Bekannte Einschränkungen
- **Die MQTT-Topics und die Nutzdaten sind noch nicht bestätigt.** Die Seite
  `wip_local/definition` des ABB-Entwicklerportals benennt GetAll, SetDataPoint und
  Notification, liefert die Beispielblöcke aber leer aus. Alle betroffenen Stellen sind in
  `WipProtocol.cpp` mit `TODO(Stufe2)` markiert und werden am installierten Gerät ermittelt.
- **Nur ESP32.** Der MQTT-Client von OFM-Network hält auf RP2040 einen statischen
  Instanzzeiger für seine lwIP-Callbacks, sodass eine zweite Instanz den geräteeigenen
  Client stören würde. TLS gibt es dort ebenfalls nicht. Das Modul kapselt sich deshalb
  über `OPENKNX_WELCOMEIP` (siehe `WelcomeIPConfig.h`) selbst aus; RP2040-Ziele übersetzen
  weiterhin, nur ohne dieses Modul.
- Setzt SmartAP-Firmware 6.36 oder neuer voraus, mit aktivierter lokaler API und einem
  API-Benutzer.
