# Experteneinstellungen

Kanal- und Datenpunktnummern lassen sich hier ueberschreiben. Ein Datenpunkt heisst auf
dem Smart Access Point zum Beispiel 101807A7F08247A/ch0001/idp0000: Seriennummer, Kanal 1,
Datenpunkt 0.

Die Vorgaben stammen aus der Referenztabelle des ABB-Entwicklerportals. Je Geraetetyp
erscheinen nur die Felder, die dort wirken:

| Geraet | Felder | Vorgabe |
|---|---|---|
| Aussenstation | Klingeln (Ruf beendet), Tueroeffner | Ruf auf Kanal 2, Schloss auf Kanal 1 |
| IP-Schaltaktor | Tuerstatus | Kanal 0 |

Die Kanaele der Aussenstation sind an einem Smart Access Point V6.68 bestaetigt. Beim
IP-Schaltaktor waehlt der *Oeffnungsweg* den Kanal des Tueroeffners, deshalb gibt es dafuer
hier kein eigenes Feld.

Die Tabelle ist **nicht gegen Firmware-Staende dokumentiert**. Weicht die Anlage davon ab,
laesst sie sich hier anpassen, ohne dass die Firmware geaendert werden muss.

Zum Ermitteln der richtigen Werte eignet sich der Konsolenbefehl wip devices: er listet
alle Geraete mit Seriennummer, Typ und Kanalzahl. Mit wip raw on werden zusaetzlich alle
empfangenen Meldungen protokolliert.
