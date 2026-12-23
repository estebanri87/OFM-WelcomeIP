# Klingeln ueber SIP

Die lokale API meldet einen Ruf erst, wenn er endet. Sofort beim Klingeln meldet ihn nur
der SIP-Server des Smart Access Point. Ist diese Funktion eingeschaltet, meldet sich das
Geraet dort als weiteres Geraet eines SIP-Kontos an (TCP, Port 5060). Klingelt es, sendet
das Objekt *Klingeln (sofort)*.

Das Geraet nimmt den Ruf **nie** an. Alle anderen Geraete auf dem Konto klingeln weiter,
und es werden weder Ton noch Bild uebertragen.

## Einrichtung am Smart Access Point

1. Unter *Lokale API & SIP-Konfiguration* den SIP-Server einschalten, SIP-Protokoll
   **UDP**, Medienprotokoll **RTP**, dann *Einstellungen an alle Geraete uebertragen*.
2. Unter *SIP-Konten erstellen und verwalten* ein eigenes Konto fuer das
   Weiterleitungsziel anlegen, zum Beispiel 0010102. Nicht das Konto der Innenstation
   selbst verwenden.
3. In den Einstellungen der Innenstation, die klingelt, unter *SIP-Modus* die Option
   *Anruf an einen SIP-Client weiterleiten* waehlen und das neue Konto als Ziel eintragen.

Geprueft ist das mit einer Innenstation IP touch. Nicht jede Innenstation bietet diese
Weiterleitung an. Die Aussenstationen haben, ausser IP touch 5 und IP-Taster, keinen
eigenen SIP-Modus.

Auf einem Konto duerfen mehrere Geraete angemeldet sein; der Smart Access Point laesst
alle klingeln.

## Eigener SIP-Server (Telefonanlage)

Bleibt *SIP-Server (IP-Adresse)* auf 0.0.0.0, meldet sich das Geraet am Smart Access
Point an. Leitet die Innenstation stattdessen an eine Telefonanlage weiter (zum Beispiel
MikoPBX), deren IP-Adresse und SIP-Port eintragen und dort eine eigene Nebenstelle fuer
das Geraet anlegen. Die Anlage muss SIP ueber **TCP** annehmen; bei MikoPBX steht das in
der Nebenstelle unter *Transportprotokoll* (udp,tcp oder tcp).

## SIP-Konto und Passwort

Name und Passwort des Kontos aus Schritt 2, bei einer Telefonanlage die der Nebenstelle.
Das Passwort wird im ETS-Projekt im Klartext gespeichert.

## Klingelsignal

* **Impuls** - das Objekt geht auf 1 und nach der eingestellten Dauer wieder auf 0.
* **Solange der Ruf laeuft** - das Objekt bleibt 1, bis der Ruf endet: wenn jemand
  abnimmt oder der Smart Access Point den Ruf nach etwa 30 s beendet. Kommt keine
  Endemeldung, geht es nach spaetestens 45 s wieder auf 0.

## Grenzen

Der Ruf nennt die Innenstation, nicht die Aussenstation. Bei mehreren Aussenstationen ist
deshalb nicht zu erkennen, welche geklingelt hat.

Das Objekt *Klingeln (Sammel)* folgt dem SIP-Klingeln. Die spaete Meldung *Ruf beendet*
desselben Rufs loest es dann nicht noch einmal aus.

Ob die Anmeldung steht, zeigt der Konsolenbefehl wip.
