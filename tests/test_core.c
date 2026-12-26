/* Testet Bereinigung und Ablauf aus main.c mit einer nachgebauten Plattform:
 * keine echten Fenster, keine echten Tastenanschläge. */
#define main app_main
#include "../main.c"
#undef main

#include <string.h>

static int failures;
#define CHECK(cond) \
    ((cond) ? (void)0 : (void)(failures++, printf("FEHLER Zeile %d: %s\n", __LINE__, #cond)))

static uint64_t now;
static uint16_t field[64], typed[64];
static size_t field_len, typed_len;
static bool escape, modifier, active, running, type_fails;

int platform_run(void) { return 0; }
uint64_t platform_now_ms(void) { return now; }
uint16_t *platform_get_text(size_t *len)
{
    uint16_t *copy = malloc(sizeof field);
    if (copy) memcpy(copy, field, sizeof field);
    *len = field_len;
    return copy;
}
void platform_clear_text(void) { field_len = 0; }
void platform_set_status(const char *utf8) { (void)utf8; }
void platform_set_running(bool value) { running = value; }
bool platform_can_type(void) { return true; }
void platform_begin_typing(void) {}
bool platform_type(const uint16_t *units, size_t count)
{
    if (type_fails) return false;
    memcpy(typed + typed_len, units, count * sizeof *units);
    typed_len += count;
    return true;
}
bool platform_escape_pressed(void) { return escape; }
bool platform_modifier_held(void) { return modifier; }
bool platform_self_active(void) { return active; }

#define LEN(a) (sizeof(a) / sizeof((a)[0]))
#define CLEANS(input, expected)                                              \
    do {                                                                     \
        uint16_t buffer[64];                                                 \
        memcpy(buffer, input, sizeof(input));                                \
        const size_t n = clean_text(buffer, LEN(input));                     \
        CHECK(n == LEN(expected) && !memcmp(buffer, expected, sizeof(expected))); \
    } while (0)
#define U(...) ((const uint16_t[]){ __VA_ARGS__ })

static void test_clean(void)
{
    CLEANS(U('A', 'a', 0xC4, 0xE4, 0xDF, '\t', '!'),
           U('A', 'a', 0xC4, 0xE4, 0xDF, '\t', '!'));
    CLEANS(U(0xFEFF, 'a', 0x200B, 0xAD, 0x202E, 0x07, 'b'), U('a', 'b'));
    CLEANS(U('a', 0xA0, 'b', 0x202F, 'c'), U('a', ' ', 'b', ' ', 'c'));
    CLEANS(U('a', '\r', '\n', 'b', '\r', 'c', '\n', '\n', 0x2028),
           U('a', '\n', 'b', '\n', 'c', '\n', '\n', '\n'));
    /* sichtbare Typografie bleibt: „ – … € */
    CLEANS(U(0x201E, 0x2013, 0x2026, 0x20AC), U(0x201E, 0x2013, 0x2026, 0x20AC));
    /* zusammengesetztes Emoji bleibt, ZWJ zwischen Buchstaben nicht */
    CLEANS(U(0xD83D, 0xDC69, 0x200D, 0xD83D, 0xDCBB),
           U(0xD83D, 0xDC69, 0x200D, 0xD83D, 0xDCBB));
    CLEANS(U('a', 0x200D, 'b', 0xFE0F), U('a', 'b'));
    CLEANS(U(0x2764, 0xFE0F, '1', 0xFE0F, 0x20E3),
           U(0x2764, 0xFE0F, '1', 0xFE0F, 0x20E3));
    /* halbe Surrogate und unsichtbare Tag-Zeichen (U+E0041) */
    CLEANS(U('a', 0xD83D, 'b', 0xDC69, 0xDB40, 0xDC41), U('a', 'b'));
}

/* Vergleicht Text in Latin-1; '~' steht für ein weiches Trennzeichen. */
static bool joins(const char *input, const char *expected)
{
    uint16_t buffer[1024];
    size_t n = strlen(input);
    for (size_t i = 0; i < n; i++)
        buffer[i] = input[i] == '~' ? 0xAD : (unsigned char)input[i];
    n = join_lines(buffer, clean_text(buffer, n));
    if (n != strlen(expected))
        return false;
    for (size_t i = 0; i < n; i++)
        if (buffer[i] != (unsigned char)expected[i])
            return false;
    return true;
}

static void test_join(void)
{
    /* Trennstrich weg, echter Bindestrich bleibt */
    CHECK(joins("wirksam vertei-\r\ndigen zu", "wirksam verteidigen zu"));
    CHECK(joins("externe Be-\ndrohungen", "externe Bedrohungen"));
    CHECK(joins("Cyber-\nSicherheitspraktik", "Cyber-Sicherheitspraktik"));
    CHECK(joins("Zero-Day-Schwachstellen\nsowie", "Zero-Day-Schwachstellen sowie"));
    CHECK(joins("auszu- \n  richten", "auszurichten"));
    CHECK(joins("gr\xF6-\n\xDF" "er", "gr\xF6\xDF" "er"));
    CHECK(joins("vertei~\ndigen, Werk~zeug", "verteidigen, Werkzeug"));
    /* Ergänzungsstrich, Abkürzung, Zahlen, Gedankenstrich */
    CHECK(joins("Vor-\nund Nachteile", "Vor- und Nachteile"));
    CHECK(joins("Ein-\noder", "Ein- oder"));
    CHECK(joins("hun-\nderte Stun-\nund", "hunderte Stun- und"));
    CHECK(joins("Run-\nundung", "Runundung"));
    CHECK(joins("IT-\ngest\xFCtzt", "IT-gest\xFCtzt"));
    CHECK(joins("2019-\n2020", "2019-2020"));
    CHECK(joins("so -\nund", "so - und"));
    /* Absätze, Rand, Text ohne Umbruch */
    CHECK(joins("Ende.\n\n \nNeu", "Ende. Neu"));
    CHECK(joins("\n\nText\n", "Text"));
    CHECK(joins("\n \n", ""));
    CHECK(joins("ohne  Umbruch - bleibt-so", "ohne  Umbruch - bleibt-so"));
}

static void begin(void)
{
    static const uint16_t sample[] = { 'H', 0x200B, 'i', 0xD83D, 0xDE00 };
    memcpy(field, sample, sizeof sample);
    field_len = LEN(sample);
    typed_len = 0;
    escape = modifier = type_fails = false;
    active = true;
    now = 1000;
    app_start();
    CHECK(running);
    active = false;
}

static void test_flow(void)
{
    static const uint16_t expected[] = { 'H', 'i', 0xD83D, 0xDE00 };

    begin();
    now = 5999; app_tick(); CHECK(typed_len == 0); /* noch keine 5 Sekunden */
    now = 6000; app_tick(); CHECK(typed_len == 1);
    modifier = true; app_tick(); CHECK(typed_len == 1);
    modifier = false; app_tick(); app_tick();
    CHECK(typed_len == 4 && !memcmp(typed, expected, sizeof expected));
    CHECK(!running && field_len == 0);
    app_tick(); CHECK(typed_len == 4); /* keine Wiederholung */

    begin(); /* danach wieder bereit */
    escape = true; app_tick();
    CHECK(!running && typed_len == 0 && field_len != 0);

    begin();
    now = 6000; app_tick(); app_stop(); app_tick();
    CHECK(!running && typed_len == 1 && field_len != 0);

    begin();
    active = true; now = 6000; app_tick();
    CHECK(!running && typed_len == 0);

    begin();
    now = 6000; app_tick(); active = true; app_tick();
    CHECK(!running && typed_len == 1);

    begin();
    type_fails = true; now = 6000; app_tick();
    CHECK(!running && field_len != 0);

    field_len = 0; app_start(); CHECK(!running); /* leeres Feld */
}

int main(void)
{
    test_clean();
    test_join();
    test_flow();
    puts(failures ? "Tests fehlgeschlagen" : "Alle Tests bestanden");
    return failures != 0;
}
