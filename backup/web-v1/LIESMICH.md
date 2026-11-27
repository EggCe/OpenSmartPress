# Sicherung: Weboberfläche v1

Stand der Seiten vor dem Neuentwurf (26.11.2026): Messseite unter `/` (`webui.h`), Pressseite unter `/presse`
(`presse.h`), WLAN-Seite, gemeinsames Stylesheet (Grün/Rot/Blau, Modus Bedienen/Einrichten) und Sprachdatei.

Diese Dateien werden **nicht** kompiliert (Arduino übersetzt nur `src/` rekursiv). Zum Zurückholen:

1. die fünf `.h` nach `src/web/seiten/` kopieren,
2. in `src/web/webserver.cpp` die Route `"/geraet"` wieder auf `"/"` setzen und in `src/web/presse_web.cpp` die
   Zeile mit `srv->on("/", …)` entfernen,
3. `python tools/seiten_packen.py` ausführen und neu bauen.

README, Hilfe und CLAUDE.md beschreiben dann wieder die neue Oberfläche; sie stehen in der Git-Historie.
