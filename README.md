# copytyper

Tippt einen eingefügten Text Taste für Taste in ein anderes Fenster. Unsichtbare
Zeichen werden vorher entfernt. Für Windows und macOS, geschrieben in C.

## Herunterladen

Auf der [Release-Seite](https://github.com/Aqwaakh/copytyper/releases/latest):

- **Windows:** `copytyper.exe`
- **Mac** (ab macOS 11, Apple-Chip und Intel): `copytyper-mac.zip`

Die Programme sind nicht signiert, deshalb warnt das System beim ersten Start:

- **Windows:** „Weitere Informationen“ → „Trotzdem ausführen“.
- **Mac:** Zip entpacken, `copytyper.app` einmal öffnen und die Meldung schließen.
  Dann unter Systemeinstellungen → Datenschutz & Sicherheit „Dennoch öffnen“ wählen.
  Beim ersten Klick auf „Type!“ zusätzlich copytyper unter „Bedienungshilfen“
  erlauben. Nach einem Update kann das erneut nötig sein: alten Eintrag dort
  entfernen und neu erlauben.

## Benutzen

1. Text einfügen und **Type!** klicken.
2. Innerhalb von 5 Sekunden ins Zielfenster klicken.
3. Warten, bis alles getippt ist. **Esc** stoppt jederzeit.

Der Text wird immer als durchgehender Fließtext getippt, auch über Absätze hinweg.
Trennstriche am Zeilenende, etwa aus PDFs, fallen weg („vertei-/digen“ wird
„verteidigen“). Echte Bindestriche bleiben („Cyber-/Sicherheit“, „Vor-/und Nachteile“).

## Selbst bauen

Benötigt CMake und Visual Studio (Windows) oder die Xcode Command Line Tools (Mac).

```
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release
```

## Neue Version veröffentlichen

Versionsnummer in `CMakeLists.txt` anpassen und committen, dann:

```
git tag v1.0.0
git push origin v1.0.0
```

GitHub baut beide Programme und legt sie auf die Release-Seite.
