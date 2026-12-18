# Verbindung

Die lokale API arbeitet mit MQTT. Der Smart Access Point bietet sie auf **Port 1883**
(ohne TLS) und **Port 8883** (TLS) an.

## TLS

Auf Port 8883 verlangt der Smart Access Point (geprueft mit V6.68) zusaetzlich ein
**Client-Zertifikat**, das von seiner eigenen Zertifizierungsstelle signiert ist. Das
herunterladbare Zertifikat ist nur das CA-Zertifikat und reicht dafuer nicht. Bis dafuer ein
Weg bekannt ist, Port 1883 ohne TLS verwenden, nur im eigenen Netz.

* **Keine Pruefung** - die Verbindung ist verschluesselt, die Gegenstelle wird aber nicht
  geprueft. Fuer die Inbetriebnahme geeignet.
* **Zertifikat aus Datei** - das heruntergeladene Zertifikat wird als /wip_ca.pem auf das
  Geraet geladen und geprueft.

TLS steht nur auf ESP32-Geraeten zur Verfuegung.

## Zugangsdaten

Benutzername und Passwort des API-Benutzers. Den Benutzernamen in **Kleinbuchstaben**
eingeben, so wie ihn die Benutzerverwaltung anzeigt; mit Grossbuchstaben lehnt der Smart
Access Point die Anmeldung ab. Der Benutzer braucht das Recht *API-Zugriff*, und die
gewuenschten Geraete muessen ihm zugeordnet sein. Die Zugangsdaten werden im ETS-Projekt im
Klartext gespeichert.

## Verbindungsaufbau

Bricht die Verbindung ab, wird sie im eingestellten Abstand erneut aufgebaut. Waehrend
einer Unterbrechung gehen Klingelereignisse verloren; das Objekt *Verbindung* eignet sich
daher fuer eine Stoermeldung.
