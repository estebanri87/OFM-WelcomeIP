# Tueroeffner

## Aussenstation

Der Kanal vom Typ Aussenstation oeffnet das Schloss, das der Aussenstation im Smart Access
Point zugeordnet ist. Dieser Weg ist an einem Smart Access Point V6.68 geprueft: Die Tuer
oeffnet sofort.

## Oeffnungsweg am IP-Schaltaktor

Unter Smart Access Point V6.68 ist der IP-Schaltaktor ueber die lokale API nicht
erreichbar (siehe Geraetetyp). Die folgenden Wege sind deshalb **nicht am Geraet
geprueft**.

Der IP-Schaltaktor H8304 hat **zwei getrennte Schloss-Ausgaenge**:

* **Potenzialfreier Ausgang** (Klemmen NC/COM/NO) - hier haengt ueblicherweise ein
  Motorschloss. Im Smart Access Point muss er als *Entsperren* konfiguriert sein, nicht
  als *Licht*.
* **Tueroeffner-Kontakt** (Klemmen LOCK+/LOCK-) - fuer 12-V-Tueroeffner.

Welcher Kanal der lokalen API welchen Ausgang schaltet, ist von ABB nicht dokumentiert.
Der Vorgabewert ist der potenzialfreie Ausgang. Zieht das Relais nicht an, sind die
anderen Wege der Reihe nach zu probieren.

Ist der Schaltaktor im Smart Access Point einer Aussenstation als Schloss zugeordnet,
oeffnet der Weg **Ueber die Aussenstation** ihn ueber deren Schloss; dann ist deren
Seriennummer einzutragen. Das ist derselbe Befehl wie beim Kanaltyp Aussenstation.

## Schaltdauer

Wie lange der Ausgang anzieht, wird **im Smart Access Point** eingestellt
(*Tuerkommunikation -> IP-Schaltaktor -> Tueroeffner/Licht*), nicht hier. Der Wert muss zum
Schloss passen.

## Rueckmeldung

Das Objekt *Tueroeffner aktiv* meldet jede Entsperrung, auch eine, die nicht von KNX
ausgeloest wurde. An der Aussenstation geht es beim Oeffnen auf 1 und nach etwa 3 s wieder
auf 0. Am IP-Schaltaktor muss dafuer im Smart Access Point die Funktion *Tueroeffnung
melden* aktiviert sein.

## Sperre

Das Sperrobjekt verhindert das Oeffnen, solange es gesetzt ist. Ein Oeffnungsversuch wird
dann abgewiesen und das Objekt *Fehler* gesetzt.

## Hinweis zur Freigabe

Der IP-Schaltaktor gibt seine Sperre nur fuer Geraete frei, die im Smart Access Point als
vertrauenswuerdig eingetragen sind.
