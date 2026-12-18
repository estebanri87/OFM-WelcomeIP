# Ruf beendet

Das Objekt sendet einen Impuls, wenn der Smart Access Point ueber die lokale API einen Ruf
von dieser Aussenstation meldet: Es geht auf 1 und nach der eingestellten Dauer wieder
auf 0.

## Zeitpunkt

Der Smart Access Point (geprueft mit V6.68) meldet einen Ruf ueber die lokale API erst,
wenn er **endet**: nach dem Auflegen oder nach etwa 30 s ohne Annahme. Er meldet ihn einmal
je Ruf, egal ob angenommen wurde oder nicht. Einen Rufbeginn meldet die API nicht.

Das Objekt kommt deshalb bis zu 30 s nach dem Klingeln. Es zeigt an, dass jemand geklingelt
hat, zum Beispiel fuer eine Abwesenheitsmeldung. Fuer einen Gong, der sofort anschlagen
soll, gibt es auf der Seite *Allgemein* das *Klingeln ueber SIP*.

## Impulsdauer

Wie lange das Objekt auf 1 bleibt, bevor es wieder 0 sendet.

## Sperrzeit

Innerhalb der Sperrzeit wird nur der erste Ruf weitergegeben. Weil die Anlage je Ruf nur
eine Meldung schickt, wirkt sie nur auf mehrere kurz aufeinander folgende Rufe. Der Wert 0
gibt jeden Ruf weiter.
