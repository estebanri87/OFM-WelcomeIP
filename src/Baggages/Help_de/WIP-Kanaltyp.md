# Geraetetyp

Jeder Kanal steht fuer ein Geraet der Welcome-Anlage. Der Typ bestimmt, welche Parameter
und Gruppenobjekte erscheinen.

* **Aussenstation** - Ruf beendet, Tueroeffner
* **IP-Schaltaktor H8304** - Tueroeffner, Licht, Tuerstatus
* **Generischer Datenpunkt** - beliebiger Kanal und Datenpunkt, fuer alles, was die
  obigen Typen nicht abdecken. Der Wert ist immer 0 oder 1 (DPT 1.001).

Jedes Geraet muss im Smart Access Point dem API-Benutzer zugeordnet sein, sonst fehlt es in
der API.

## IP-Schaltaktor

Unter Smart Access Point V6.68 laesst sich ein IP-Schaltaktor **keinem** API-Benutzer
zuordnen; die Benutzerverwaltung hat dafuer keine Kategorie. Er ist ueber die lokale API
dann nicht erreichbar, und ein Kanal dieses Typs bleibt ohne Wirkung. Die Tuer laesst sich
trotzdem oeffnen: ueber einen Kanal vom Typ **Aussenstation**, deren Schloss der
Schaltaktor ist.

## Seriennummer

Die 15-stellige Seriennummer des Geraets, zum Beispiel 101807A7F04AAA0. Sie steht im
Smart Access Point auf der Seite des jeweiligen Geraets. Ueber den Konsolenbefehl
wip devices lassen sich alle gefundenen Geraete mit Seriennummer auflisten.

## Tuerstatus

Nur beim IP-Schaltaktor. Sinnvoll, wenn dort ein Tuerkontakt angeschlossen und im Smart
Access Point die Funktion *Statuserkennung Tuer* aktiviert ist.
