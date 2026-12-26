/* copytyper - tippt einen eingefügten Text Taste für Taste ab.
 * Diese Datei enthält alles Plattformunabhängige: Bereinigung und Ablauf. */
#include "platform.h"

#include <stdio.h>
#include <stdlib.h>

/* ------------------------------------------------------------------ */
/* Text bereinigen                                                     */
/* ------------------------------------------------------------------ */

#define BROKEN 0xFFFDu /* Ersatzzeichen für kaputte Kodierung */
#define ZWJ 0x200Du    /* verbindet Emojis, z. B. zu einer Familie */

static bool in_range(uint32_t c, uint32_t lo, uint32_t hi)
{
    return c >= lo && c <= hi;
}

/* Länge des Zeichens an t[0]: 2 bei gültigem Surrogatpaar, sonst 1. */
static size_t unit_count(const uint16_t *t, size_t left)
{
    return left >= 2 && in_range(t[0], 0xD800, 0xDBFF) &&
           in_range(t[1], 0xDC00, 0xDFFF) ? 2 : 1;
}

static uint32_t decode(const uint16_t *t, size_t left)
{
    if (unit_count(t, left) == 2)
        return 0x10000u + (((uint32_t)t[0] - 0xD800u) << 10) + (t[1] - 0xDC00u);
    return in_range(t[0], 0xD800, 0xDFFF) ? BROKEN : t[0];
}

static bool is_emoji(uint32_t c)
{
    return in_range(c, 0x1F000, 0x1FAFF) || in_range(c, 0x2190, 0x2BFF) ||
           c == 0x00A9 || c == 0x00AE || c == 0x203C || c == 0x2049 ||
           c == 0x2122 || c == 0x2139 || c == 0x3030 || c == 0x303D ||
           c == 0x3297 || c == 0x3299;
}

static bool is_line_break(uint32_t c)
{
    return in_range(c, 0x0A, 0x0D) || c == 0x85 || c == 0x2028 || c == 0x2029;
}

/* Sieht aus wie ein Leerzeichen, ist aber keins (geschützt, schmal, ...). */
static bool is_odd_space(uint32_t c)
{
    return c == 0x00A0 || c == 0x1680 || in_range(c, 0x2000, 0x200A) ||
           c == 0x202F || c == 0x205F || c == 0x3000;
}

static bool is_artifact(uint32_t c)
{
    return c < 0x20 || in_range(c, 0x7F, 0x9F) /* Steuerzeichen */
        || c == 0x00AD                         /* weiches Trennzeichen */
        || c == 0x034F || c == 0x061C || c == 0x115F || c == 0x1160
        || c == 0x17B4 || c == 0x17B5 || in_range(c, 0x180B, 0x180F)
        || in_range(c, 0x200B, 0x200F)         /* Zeichen ohne Breite */
        || in_range(c, 0x202A, 0x202E)         /* Schreibrichtung */
        || in_range(c, 0x2060, 0x206F)
        || c == 0x3164 || c == 0xFFA0
        || in_range(c, 0xE000, 0xF8FF)         /* privat, z. B. Icon-Fonts */
        || in_range(c, 0xFDD0, 0xFDEF)
        || in_range(c, 0xFE00, 0xFE0F)         /* Variantenselektoren */
        || c == 0xFEFF                         /* BOM */
        || in_range(c, 0xFFF0, 0xFFFF)         /* u. a. Objekt-Platzhalter */
        || in_range(c, 0xE0000, 0x10FFFF)      /* unsichtbare Tags, privat */
        || (c & 0xFFFE) == 0xFFFE;
}

/* Unsichtbare Zeichen, die sichtbare Emojis erst richtig zusammensetzen. */
static bool belongs_to_emoji(uint32_t c, uint32_t prev, uint32_t next)
{
    if (c == ZWJ)
        return (is_emoji(prev) || prev == 0xFE0F) && is_emoji(next);
    if (c == 0xFE0E || c == 0xFE0F)
        return is_emoji(prev) ||
               (next == 0x20E3 && /* Tasten-Emoji wie "1" im Kasten */
                (in_range(prev, '0', '9') || prev == '#' || prev == '*'));
    return false;
}

/* Bereinigt den Text an Ort und Stelle, gibt die neue Länge zurück.
 * Alle sichtbaren Zeichen inklusive Groß-/Kleinschreibung bleiben gleich. */
static size_t clean_text(uint16_t *t, size_t len)
{
    size_t r = 0, w = 0;
    uint32_t prev = 0; /* zuletzt behaltenes Zeichen */

    while (r < len) {
        const size_t count = unit_count(t + r, len - r);
        const uint16_t units[2] = { t[r], count == 2 ? t[r + 1] : (uint16_t)0 };
        const uint32_t c = decode(t + r, len - r);
        r += count;
        const uint32_t next = r < len ? decode(t + r, len - r) : 0;

        if (is_line_break(c)) {
            if (c == '\r' && next == '\n')
                r++; /* Windows-Zeilenende zählt als ein Umbruch */
            t[w++] = '\n';
            prev = '\n';
        } else if (is_odd_space(c)) {
            t[w++] = ' ';
            prev = ' ';
        } else if ((c == 0xAD || c == 0x02 || c == 0xFFFE) &&
                   is_line_break(next)) {
            /* So kopieren manche PDF-Programme den Trennstrich am Zeilenende;
             * join_lines entscheidet dann, ob er wegfällt. */
            t[w++] = '-';
            prev = '-';
        } else if (c == '\t' || !is_artifact(c) ||
                   belongs_to_emoji(c, prev, next)) {
            t[w++] = units[0];
            if (count == 2)
                t[w++] = units[1];
            prev = c;
        }
    }
    return w;
}

/* ------------------------------------------------------------------ */
/* Zeilen zu Fließtext zusammenfügen                                   */
/* ------------------------------------------------------------------ */

static bool is_blank(uint16_t c) { return c == ' ' || c == '\t' || c == '\n'; }
static bool is_hyphen(uint16_t c) { return c == '-' || c == 0x2010; }

static bool is_lower(uint16_t c)
{
    return in_range(c, 'a', 'z') || (in_range(c, 0xDF, 0xFF) && c != 0xF7) ||
           in_range(c, 0x0300, 0x036F) || /* zerlegte Umlaute aus PDFs */
           in_range(c, 0xFB00, 0xFB06);   /* Ligaturen wie fi und fl */
}

/* Steht hier "und", "oder" ...? Dann ist der Strich davor ein
 * Ergänzungsstrich wie in "Vor- und Nachteile". */
static bool starts_conjunction(const uint16_t *t, size_t left)
{
    static const char *const words[] = { "und", "oder", "bzw", "and", "or" };
    for (size_t i = 0; i < sizeof words / sizeof words[0]; i++) {
        size_t n = 0;
        while (n < left && words[i][n] && t[n] == (uint16_t)words[i][n])
            n++;
        if (!words[i][n] && (n == left || !is_lower(t[n])))
            return true;
    }
    return false;
}

/* Ersetzt Zeilenumbrüche samt Leerraum drumherum durch ein Leerzeichen und
 * entfernt dabei Trennstriche. Gibt die neue Länge zurück. */
static size_t join_lines(uint16_t *t, size_t len)
{
    size_t r = 0, w = 0;

    while (r < len) {
        if (t[r] != '\n') {
            t[w++] = t[r++];
            continue;
        }
        while (w > 0 && is_blank(t[w - 1]))
            w--;
        while (r < len && is_blank(t[r]))
            r++;
        if (w == 0 || r == len)
            continue; /* am Rand des Textes ersatzlos */

        if (w >= 2 && is_hyphen(t[w - 1]) && !is_blank(t[w - 2]) &&
            !starts_conjunction(t + r, len - r)) {
            /* "vertei-|digen" ohne Strich, "Cyber-|Sicherheit" mit */
            if (is_lower(t[w - 2]) && is_lower(t[r]))
                w--;
        } else {
            t[w++] = ' ';
        }
    }
    return w;
}

/* ------------------------------------------------------------------ */
/* Ablauf: bereit -> Countdown -> Tippen -> bereit                     */
/* ------------------------------------------------------------------ */

static enum { IDLE, COUNTDOWN, TYPING } state = IDLE;
static uint16_t *text;
static size_t text_len, text_pos;
static uint64_t deadline;
static unsigned shown_seconds;

static void finish(const char *status)
{
    free(text);
    text = NULL;
    text_len = text_pos = 0;
    state = IDLE;
    platform_set_running(false);
    platform_set_status(status);
}

void app_start(void)
{
    if (state != IDLE || !platform_can_type())
        return;

    text = platform_get_text(&text_len);
    if (!text) {
        platform_set_status("Text konnte nicht gelesen werden.");
        return;
    }
    text_len = join_lines(text, clean_text(text, text_len));
    if (text_len == 0) {
        finish("Bitte zuerst einen Text einf\xC3\xBCgen.");
        return;
    }

    text_pos = 0;
    shown_seconds = 0;
    deadline = platform_now_ms() + COUNTDOWN_MS;
    (void)platform_escape_pressed(); /* früheres Esc verwerfen */
    state = COUNTDOWN;
    platform_set_running(true);
    app_tick();
}

void app_stop(void)
{
    if (state != IDLE)
        finish("Gestoppt.");
}

void app_tick(void)
{
    if (state == IDLE)
        return;
    if (platform_escape_pressed()) {
        finish("Mit Esc gestoppt.");
        return;
    }

    if (state == COUNTDOWN) {
        const uint64_t now = platform_now_ms();
        if (now < deadline) {
            const unsigned seconds = (unsigned)((deadline - now + 999) / 1000);
            if (seconds != shown_seconds) {
                char status[80];
                shown_seconds = seconds;
                snprintf(status, sizeof status,
                         "Start in %u \xE2\x80\x93 jetzt ins Zielfenster klicken",
                         seconds);
                platform_set_status(status);
            }
            return;
        }
        if (platform_self_active()) {
            finish("Kein Zielfenster gew\xC3\xA4hlt.");
            return;
        }
        platform_begin_typing();
        platform_set_status("Tippt \xE2\x80\xA6 (Esc stoppt)");
        state = TYPING;
    }

    /* Nie ins eigene Textfeld tippen. */
    if (platform_self_active()) {
        finish("Gestoppt, weil copytyper aktiv wurde.");
        return;
    }
    if (platform_modifier_held())
        return; /* warten, bis Umschalt, Strg usw. losgelassen sind */

    const size_t count = unit_count(text + text_pos, text_len - text_pos);
    if (!platform_type(text + text_pos, count)) {
        finish("Tastenanschlag wurde vom System abgelehnt.");
        return;
    }
    text_pos += count;

    if (text_pos == text_len) {
        platform_clear_text();
        finish("Fertig \xE2\x80\x93 bereit f\xC3\xBCr den n\xC3\xA4" "chsten Text.");
    }
}

/* ------------------------------------------------------------------ */

#ifdef _WIN32
#include <windows.h>
int WINAPI WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmd, int show)
{
    (void)inst; (void)prev; (void)cmd; (void)show;
    return platform_run();
}
#else
int main(void)
{
    return platform_run();
}
#endif
