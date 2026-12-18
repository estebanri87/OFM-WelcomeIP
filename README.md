# OFM-WelcomeIP

OpenKNX-Modul zur Anbindung der **Busch-Welcome-IP**-Türkommunikation an den KNX-Bus über die
**lokale API** des Smart Access Point (MQTT). Klingeln, Türöffnen, Türstatus und die Ausgänge
des IP-Schaltaktors. Video und Ton bleiben bewusst außen vor.

> **Status: Beta.** ETS-Applikation, Kanalmodell und Transport sind fertig. Das
> **ABB-Datenformat** ist an einem Smart Access Point Pro V6.68 bestätigt (Gerätemodell,
> Klingeln, Türöffnen); auf echter OpenKNX-Hardware ist das Modul noch nicht gelaufen, siehe
> [Offene Punkte](#offene-punkte).

## Wofür

| Anwendungsfall | Weg |
|---|---|
| Haustür per KNX-Taster öffnen; das Motorschloss hängt am potenzialfreien Ausgang des H8304-03 | KNX → `setDataPoint` am IP-Schaltaktor |
| Klingelsignal als Gruppenobjekt, z.B. für einen Gong über externe Logik | SIP-Server des Smart Access Point (INVITE) → *Klingeln (sofort)* |
| Meldung, dass geklingelt wurde | Außenstation `ch0002` „Incoming call" → *Ruf beendet* (kommt erst bei Rufende) |

## Voraussetzungen

- Smart Access Point mit Firmware **6.36 oder neuer**
- Lokale API eingeschaltet: *Einstellungen → Verbindungen & APIs → Local API & SIP configuration*
- Ein Benutzer mit dem Recht *API-Zugriff*. Benutzername in **Kleinbuchstaben**, die
  Geräte (Außenstation, IP-Aktor) müssen ihm zugeordnet sein.
- Verbindung über **Port 1883 ohne TLS**: Port 8883 verlangt ein Client-Zertifikat der
  SmartAP-eigenen Zertifizierungsstelle.
- Das Gerät muss den Smart Access Point auf der Heimnetz-Seite erreichen, nicht auf der
  10.x-Welcome-Seite.
- **ESP32.** Auf RP2040 ist das Modul nicht enthalten: `MQTT::Client` hält einen statischen
  Instanzzeiger für seine lwIP-Callbacks, ein zweiter Client würde den geräteeigenen stören,
  und TLS gibt es dort nicht.

## Funktionen

Ein Kanal entspricht einem Gerät. Kanäle werden nach OpenKNX-Standard über die **Kanalauswahl**
aktiviert (Typ-Variante mit „Deaktiviert"). Kanaltypen: Außenstation, IP-Schaltaktor H8304
und generischer Datenpunkt.

- **Türöffnen** mit wählbarem Öffnungsweg (potenzialfreier Ausgang, Türöffner-Kontakt oder
  Lichtkanal des IP-Aktors, oder Außenstation), mit Sperrobjekt und Rückmeldung
- **Klingelsignal** wahlweise als Impuls oder für die Dauer des Rufs, mit Sperrzeit gegen
  Mehrfachauslösung, zusätzlich ein Sammelobjekt über alle Kanäle
- **SmartAP-Funktionen** auf der Seite „Allgemein": Klingeln, Stummschaltung,
  Tag/Nacht-Umschaltung, Binärein- und -ausgang, Alarm und Sabotage
- **Experten-Parameter je Kanal** zum Überschreiben von Kanal- und Datenpunktnummer

## Aufbau

```
KNX ── WelcomeIPModule ── WelcomeIPChannel[]      Kanäle kennen nur WipAddress
             │
             ├─ WipSipListener  Klingeln sofort über den SIP-Server (eigene Task)
             ├─ WipMqttLink     Verbindung, 25-s-Heartbeat, Ereigniswarteschlange
             │       └─ MQTT::Module (zweite Instanz, OFM-Network)
             └─ WipProtocol     einzige Stelle, die das ABB-Format kennt
```

**`WipProtocol` ist die Nahtstelle.** Topics, Aufbau und Auswertung der Nutzdaten liegen dort
und nirgends sonst. Das Format an echter Hardware zu bestätigen ändert damit eine Datei statt
des ganzen Moduls.

**Eingehende Datenpunkte werden eingereiht, nicht sofort zugestellt.** Auf dem ESP32 läuft der
MQTT-Client in einer eigenen FreeRTOS-Task; ein Subscription-Callback läuft also nicht im
KNX-Loop. Ein Gruppenobjekt von dort zu schreiben würde mit dem Stack kollidieren.
`WipMqttLink` wertet deshalb im Callback aus und übergibt das Ergebnis über einen Ringpuffer
an `loop()` — dieselbe Regel, der auch der Webserver von OFM-Network folgt.

**Nur aktive Kanäle werden angelegt.** `createChannel()` liefert `nullptr` für ein Gerät, das
in der Kanalauswahl deaktiviert oder auf seinem Kanal-Tab *suspendiert* ist. Ein geparktes
Gerät kostet damit weder RAM noch MQTT-Verkehr, behält aber seine vollständige Konfiguration.
Suspendierte Kanäle tragen im ETS-Baum ein ⛔.

**Ein zweiter MQTT-Client, nicht der geräteeigene.** Der Smart Access Point ist ein anderer
Broker mit eigenen Zugangsdaten und eigenem Topic-Schema, deshalb richtet
`MQTT::Module::configure()` eine getrennte Instanz darauf. Status-Veröffentlichungen und Last
Will sind aus: ein fremder Broker lehnt `<prefix>status` per ACL ab.

**Der Empfangspuffer ist 64 KB groß.** Eine `getAll`-Antwort umfasst 17 bis 50 KB JSON. Die
voreingestellten 1 KB reichen nicht, und da der Broker erneut sendet, führt ein zu kleiner
Puffer nicht zu einer verlorenen Nachricht, sondern zu einer Endlosschleife aus Neuverbindungen.
Ausgewertet wird mit einem ArduinoJson-Filter, der nur Seriennummer, Gerätetyp, Kanalindex und
Ausgangswerte behält.

## Konsole

```
wip                                Status, SmartAP-Seriennummer, Kanalzahl
wip devices                        Gerätemodell anfordern (getAll) und Geräte auflisten
wip set <sn> <ch> <dp> <val>       Eingangs-Datenpunkt schreiben
wip raw on|off                     jede empfangene Nutzlast protokollieren
```

Die Verbindungsdaten kommen aus den ETS-Parametern.

## Offene Punkte

Im Quelltext sind offene ETS-Punkte mit `TODO(Stufe3)` markiert.

### Datenformat (bestätigt an SmartAP Pro V6.68)

Alle Topics liegen unter `wipapi/<benutzer>/`. Quelle ist die ABB-Seite `wip_local/definition`;
ihre Codeblöcke sind iframes unter `/content/html_widgets/` und deshalb in Textauszügen leer.

| Zweck | Senden an | Antwort |
|---|---|---|
| Gerätemodell | `configuration/query` (leer) | `configuration/response` |
| Datenpunkt setzen | `datapoint/set` | `datapoint/response` |
| Meldungen | `heartbeat` (leer, spätestens alle 30 s) | `notification` |

- Setzen: `{"attributes":{"value":1},"path":"<serie>/ch0001/idp0000"}`, für das zweite Schloss
  zusätzlich `"is_secondlock":1`.
- Meldung: `{"devices":[{"path":"<serie>/ch0001/odp0000","attributes":{"value":1}}],"datatype":"part","pushID":66}`.
- Der SmartAP steht in `data.devices`, alle zugeordneten Geräte in `data.devicelist`.
- Außenstation: `ch0001/idp0000` = 1 öffnet; `ch0001/odp0000` meldet 1, nach etwa 3 s wieder 0.
  `ch0002/odp0000` meldet einen Ruf als Objekt `{"status":0,"block":1,"floor":1,"room":1}`,
  aber erst bei **Rufende**: nach dem Auflegen oder nach etwa 30 s ohne Annahme, einmal je Ruf,
  `status` immer 0. Das Modul wertet sein Eintreffen als Klingeln.

### Noch offen

1. **Klingeln über SIP ungetestet.** Die lokale API meldet einen Ruf erst bei Rufende, also bis
   zu 30 s nach dem Klingeln. Das Kanalobjekt heißt deshalb *Ruf beendet*. Sofort beim Klingeln
   meldet das Modul den Ruf über den SIP-Server des Smart Access Point (`WipSipListener`:
   REGISTER über TCP 5060 mit Digest-Anmeldung, auf INVITE nur `100 Trying`, CANCEL mit
   `200`/`487` quittiert). Voraussetzung ist eine Innenstation, die an ein eigenes SIP-Konto
   weiterleitet (geprüft mit IP touch). Der Ablauf ist mit der HA-Integration am Gerät
   bestätigt, die C++-Umsetzung noch nicht.
2. **TLS.** Port 8883 verlangt ein Client-Zertifikat der SmartAP-CA. Woher ein Client es
   bekommt, ist unbekannt.
3. **IP-Schaltaktor H8304.** Unter V6.68 lässt sich ein IP-Schaltaktor einem API-Benutzer
   nicht zuordnen (die Benutzerverwaltung hat dafür keine Kategorie); er fehlt deshalb in der
   API. Kanäle und Öffnen über den Aktor sind nicht am Gerät geprüft.
4. **Auf OpenKNX-Hardware ungetestet.** Das Format wurde mit einem PC-Client geprüft, nicht
   mit diesem Modul auf einem ESP32.

## Dokumentation

- [CHANGELOG](CHANGELOG.md)
