/* macOS: Fenster mit Cocoa, Tastenanschläge mit CGEvent.
 * Mit ARC übersetzen (-fobjc-arc). Frameworks: Cocoa, Carbon. */
#import <Carbon/Carbon.h>
#import <Cocoa/Cocoa.h>

#include "platform.h"

#include <stdlib.h>

static NSWindow *window;
static NSTextView *text_view;
static NSButton *type_button, *stop_button;
static NSTextField *status_label;
static id<NSObject> activity; /* verhindert Drosselung im Hintergrund */

/* --- Zustand und Oberfläche ---------------------------------------- */

uint64_t platform_now_ms(void)
{
    return (uint64_t)(NSProcessInfo.processInfo.systemUptime * 1000.0);
}

uint16_t *platform_get_text(size_t *len)
{
    NSString *string = text_view.string;
    const NSUInteger length = string.length;
    uint16_t *buffer = malloc((length + 1) * sizeof *buffer);
    if (buffer) {
        [string getCharacters:buffer range:NSMakeRange(0, length)];
        *len = length;
    }
    return buffer;
}

void platform_clear_text(void) { text_view.string = @""; }

void platform_set_status(const char *utf8)
{
    status_label.stringValue = @(utf8);
}

void platform_set_running(bool running)
{
    type_button.enabled = !running;
    stop_button.enabled = running;
    text_view.editable = !running;
    if (running && !activity) {
        activity = [NSProcessInfo.processInfo
            beginActivityWithOptions:NSActivityUserInitiated
                              reason:@"Text wird getippt"];
    } else if (!running && activity) {
        [NSProcessInfo.processInfo endActivity:activity];
        activity = nil;
    }
    if (!running)
        [window makeFirstResponder:text_view];
}

bool platform_can_type(void)
{
    /* Zeigt beim ersten Mal den Systemdialog für die Freigabe. */
    NSDictionary *options =
        @{ (__bridge NSString *)kAXTrustedCheckOptionPrompt : @YES };
    if (AXIsProcessTrustedWithOptions((__bridge CFDictionaryRef)options))
        return true;
    platform_set_status("Bitte unter \xE2\x80\x9E" "Bedienungshilfen\xE2\x80\x9C erlauben.");
    return false;
}

bool platform_escape_pressed(void)
{
    return CGEventSourceKeyState(kCGEventSourceStateHIDSystemState, kVK_Escape);
}

bool platform_modifier_held(void)
{
    static const CGKeyCode keys[] = {
        kVK_Shift,   kVK_RightShift,   kVK_Control, kVK_RightControl,
        kVK_Option,  kVK_RightOption,  kVK_Command, kVK_RightCommand,
    };
    for (size_t i = 0; i < sizeof keys / sizeof keys[0]; i++)
        if (CGEventSourceKeyState(kCGEventSourceStateHIDSystemState, keys[i]))
            return true;
    return false;
}

bool platform_self_active(void) { return NSApp.active; }

/* --- Tippen --------------------------------------------------------- */

#define KEY_COUNT 128
enum { MOD_SHIFT = 1, MOD_OPTION = 2, MOD_COMBINATIONS = 4 };

/* Welches Zeichen liefert welche Taste? 0 = keins oder Tottaste. */
static UniChar key_map[MOD_COMBINATIONS][KEY_COUNT];

void platform_begin_typing(void)
{
    memset(key_map, 0, sizeof key_map);

    TISInputSourceRef source = TISCopyCurrentKeyboardLayoutInputSource();
    if (!source)
        return;
    CFDataRef data =
        TISGetInputSourceProperty(source, kTISPropertyUnicodeKeyLayoutData);
    if (data) {
        const UCKeyboardLayout *layout =
            (const UCKeyboardLayout *)CFDataGetBytePtr(data);
        for (int mods = 0; mods < MOD_COMBINATIONS; mods++) {
            const UInt32 modifiers =
                (((mods & MOD_SHIFT) ? shiftKey : 0) |
                 ((mods & MOD_OPTION) ? optionKey : 0)) >> 8;
            for (UInt16 key = 0; key < KEY_COUNT; key++) {
                if (key >= kVK_ANSI_KeypadDecimal && key <= kVK_ANSI_Keypad9)
                    continue; /* Ziffernblock auslassen */
                UInt32 dead = 0;
                UniCharCount length = 0;
                UniChar out[4];
                if (UCKeyTranslate(layout, key, kUCKeyActionDown, modifiers,
                                   LMGetKbdType(), 0, &dead, 4, &length,
                                   out) == noErr &&
                    length == 1 && dead == 0)
                    key_map[mods][key] = out[0];
            }
        }
    }
    CFRelease(source);
}

static bool find_key(UniChar ch, CGKeyCode *key, int *mods)
{
    for (int m = 0; m < MOD_COMBINATIONS; m++)
        for (int k = 0; k < KEY_COUNT; k++)
            if (key_map[m][k] == ch) {
                *key = (CGKeyCode)k;
                *mods = m;
                return true;
            }
    return false;
}

/* units == NULL: reine Taste ohne festgelegtes Zeichen */
static bool post_key(CGEventSourceRef source, CGKeyCode key, bool down,
                     CGEventFlags flags, const UniChar *units, size_t count)
{
    CGEventRef event = CGEventCreateKeyboardEvent(source, key, down);
    if (!event)
        return false;
    /* Feste Flags: Die Feststelltaste kann Groß/klein nicht vertauschen. */
    CGEventSetFlags(event, flags);
    if (units)
        CGEventKeyboardSetUnicodeString(event, count, units);
    CGEventPost(kCGHIDEventTap, event);
    CFRelease(event);
    return true;
}

bool platform_type(const uint16_t *units, size_t count)
{
    CGEventSourceRef source =
        CGEventSourceCreate(kCGEventSourceStatePrivate);
    if (!source)
        return false;
    /* Echte Tastatur (z. B. Esc) während des Tippens nicht blockieren. */
    CGEventSourceSetLocalEventsSuppressionInterval(source, 0);

    CGKeyCode key = 0;
    int mods = 0;
    const UniChar *string = units;
    if (units[0] == '\n') {
        key = kVK_Return;
        string = NULL;
    } else if (units[0] == '\t') {
        key = kVK_Tab;
        string = NULL;
    } else if (count == 1) {
        /* Nicht gefunden: Taste 0, das Zeichen steckt im Ereignis selbst. */
        (void)find_key(units[0], &key, &mods);
    }

    const CGEventFlags shift = (mods & MOD_SHIFT) ? kCGEventFlagMaskShift : 0;
    const CGEventFlags option =
        (mods & MOD_OPTION) ? kCGEventFlagMaskAlternate : 0;
    const CGEventFlags flags = shift | option;

    bool ok = true;
    if (shift)
        ok &= post_key(source, kVK_Shift, true, shift, NULL, 0);
    if (option)
        ok &= post_key(source, kVK_Option, true, flags, NULL, 0);
    ok &= post_key(source, key, true, flags, string, count);
    ok &= post_key(source, key, false, flags, string, count);
    if (option)
        ok &= post_key(source, kVK_Option, false, shift, NULL, 0);
    if (shift)
        ok &= post_key(source, kVK_Shift, false, 0, NULL, 0);

    CFRelease(source);
    return ok;
}

/* --- Fenster -------------------------------------------------------- */

@interface AppDelegate : NSObject <NSApplicationDelegate>
@end

@implementation AppDelegate

- (void)typeClicked:(id)sender { app_start(); }
- (void)stopClicked:(id)sender { app_stop(); }
- (void)tick:(NSTimer *)timer { app_tick(); }

- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication *)app
{
    return YES;
}

/* Ohne Menü gäbe es kein Cmd+V, Cmd+A oder Cmd+Q. */
- (void)buildMenu
{
    NSMenu *bar = [NSMenu new];

    NSMenuItem *appItem = [bar addItemWithTitle:@"" action:nil keyEquivalent:@""];
    NSMenu *appMenu = [NSMenu new];
    [appMenu addItemWithTitle:@"copytyper beenden"
                       action:@selector(terminate:)
                keyEquivalent:@"q"];
    appItem.submenu = appMenu;

    NSMenuItem *editItem = [bar addItemWithTitle:@"" action:nil keyEquivalent:@""];
    NSMenu *editMenu = [[NSMenu alloc] initWithTitle:@"Bearbeiten"];
    [editMenu addItemWithTitle:@"Ausschneiden" action:@selector(cut:) keyEquivalent:@"x"];
    [editMenu addItemWithTitle:@"Kopieren" action:@selector(copy:) keyEquivalent:@"c"];
    [editMenu addItemWithTitle:@"Einsetzen" action:@selector(paste:) keyEquivalent:@"v"];
    [editMenu addItemWithTitle:@"Alles auswählen" action:@selector(selectAll:) keyEquivalent:@"a"];
    editItem.submenu = editMenu;

    NSApp.mainMenu = bar;
}

- (void)buildWindow
{
    window = [[NSWindow alloc]
        initWithContentRect:NSMakeRect(0, 0, 580, 360)
                  styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                            NSWindowStyleMaskMiniaturizable |
                            NSWindowStyleMaskResizable
                    backing:NSBackingStoreBuffered
                      defer:NO];
    window.releasedWhenClosed = NO;
    window.title = @"copytyper";
    window.contentMinSize = NSMakeSize(460, 200);
    NSView *content = window.contentView;

    NSScrollView *scroll =
        [[NSScrollView alloc] initWithFrame:NSMakeRect(12, 52, 556, 296)];
    scroll.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
    scroll.hasVerticalScroller = YES;
    scroll.borderType = NSBezelBorder;

    const NSSize size = scroll.contentSize;
    text_view = [[NSTextView alloc]
        initWithFrame:NSMakeRect(0, 0, size.width, size.height)];
    text_view.minSize = NSMakeSize(0, size.height);
    text_view.maxSize = NSMakeSize(CGFLOAT_MAX, CGFLOAT_MAX);
    text_view.verticallyResizable = YES;
    text_view.horizontallyResizable = NO;
    text_view.autoresizingMask = NSViewWidthSizable;
    text_view.textContainer.widthTracksTextView = YES;
    text_view.font = [NSFont systemFontOfSize:13];
    text_view.allowsUndo = YES;
    /* Der Text darf nirgends automatisch verändert werden. */
    text_view.richText = NO;
    text_view.automaticQuoteSubstitutionEnabled = NO;
    text_view.automaticDashSubstitutionEnabled = NO;
    text_view.automaticTextReplacementEnabled = NO;
    text_view.automaticSpellingCorrectionEnabled = NO;
    scroll.documentView = text_view;
    [content addSubview:scroll];

    status_label = [NSTextField
        labelWithString:@"Text einfügen, dann Type! klicken"];
    status_label.frame = NSMakeRect(12, 18, 350, 18);
    status_label.autoresizingMask = NSViewWidthSizable;
    status_label.lineBreakMode = NSLineBreakByTruncatingTail;
    [content addSubview:status_label];

    type_button = [NSButton buttonWithTitle:@"Type!"
                                     target:self
                                     action:@selector(typeClicked:)];
    type_button.frame = NSMakeRect(372, 10, 96, 32);
    type_button.autoresizingMask = NSViewMinXMargin;
    [content addSubview:type_button];

    stop_button = [NSButton buttonWithTitle:@"Stop"
                                     target:self
                                     action:@selector(stopClicked:)];
    stop_button.frame = NSMakeRect(472, 10, 96, 32);
    stop_button.autoresizingMask = NSViewMinXMargin;
    stop_button.enabled = NO;
    [content addSubview:stop_button];

    [window center];
    [window makeKeyAndOrderFront:nil];
    [window makeFirstResponder:text_view];
}

- (void)applicationDidFinishLaunching:(NSNotification *)notification
{
    [self buildMenu];
    [self buildWindow];
    NSTimer *timer = [NSTimer timerWithTimeInterval:TICK_MS / 1000.0
                                             target:self
                                           selector:@selector(tick:)
                                           userInfo:nil
                                            repeats:YES];
    [NSRunLoop.mainRunLoop addTimer:timer forMode:NSRunLoopCommonModes];
    [NSApp activateIgnoringOtherApps:YES];
}

@end

int platform_run(void)
{
    @autoreleasepool {
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
        AppDelegate *delegate = [AppDelegate new];
        NSApp.delegate = delegate;
        [NSApp run];
    }
    return 0;
}
