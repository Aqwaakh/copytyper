/* Schnittstelle zwischen dem gemeinsamen Kern (main.c) und dem
 * Betriebssystem (platform_win.c bzw. platform_mac.m).
 * Text ist überall UTF-16, weil Windows und macOS intern beide damit arbeiten. */
#ifndef PLATFORM_H
#define PLATFORM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define COUNTDOWN_MS 5000 /* Wartezeit nach Klick auf "Type!" */
#define TICK_MS 15        /* Abstand zwischen zwei Tastenanschlägen */

/* --- Vom Kern bereitgestellt, von der Plattform aufgerufen --- */
void app_start(void); /* Klick auf "Type!" */
void app_stop(void);  /* Klick auf "Stop" */
void app_tick(void);  /* alle TICK_MS, solange das Programm läuft */

/* --- Von der Plattform bereitgestellt, vom Kern aufgerufen --- */
int platform_run(void); /* Fenster öffnen, läuft bis zum Schließen */
uint64_t platform_now_ms(void);

/* Inhalt des Textfelds als malloc-Puffer (Aufrufer gibt frei), NULL bei Fehler. */
uint16_t *platform_get_text(size_t *len);
void platform_clear_text(void);
void platform_set_status(const char *utf8);
void platform_set_running(bool running);

/* Prüft nötige Rechte; setzt bei false selbst eine Statusmeldung. */
bool platform_can_type(void);
/* Einmal direkt vor dem ersten Tastenanschlag. */
void platform_begin_typing(void);
/* Tippt ein Zeichen (1 oder 2 UTF-16-Einheiten). '\n' = Enter, '\t' = Tab. */
bool platform_type(const uint16_t *units, size_t count);

bool platform_escape_pressed(void);
/* Hält der Benutzer gerade eine Taste, die das Getippte verfälschen würde? */
bool platform_modifier_held(void);
/* Ist copytyper selbst das aktive Fenster? */
bool platform_self_active(void);

#endif
