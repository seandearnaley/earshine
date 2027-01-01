// macOS: drops land on Blood's own view, and dialogs are sheets.
#include "desk.h"
#include <pthread.h>
#include <unistd.h>
#import <AppKit/AppKit.h>
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#import <objc/runtime.h>

static NSWindow *__weak window;  // the player's

static NSDictionary *files_only(void) { return @{NSPasteboardURLReadingFileURLsOnlyKey: @YES}; }

static NSData *paths_of(NSArray<NSURL *> *urls) {
    NSMutableData *out = [NSMutableData data];
    for (NSURL *u in urls) {
        const char *p = u.filePathURL.path.UTF8String;
        if (p) [out appendBytes:p length:strlen(p) + 1];
    }
    return out;
}

static NSPoint place(NSView *v, NSPoint in_window) {
    NSPoint p = [v convertPoint:in_window fromView:nil];
    if (!v.isFlipped) p.y = v.bounds.size.height - p.y;
    return p;
}

static BOOL take(NSPasteboard *board, NSPoint p) {
    NSData *paths = paths_of([board readObjectsForClasses:@[NSURL.class] options:files_only()]);
    if (paths.length) desk_event('D', (int)p.x, (int)p.y, paths.bytes, paths.length);
    else desk_event('L', 0, 0, NULL, 0);
    return paths.length > 0;
}

static NSDragOperation updated(NSView *self, SEL _cmd, id<NSDraggingInfo> info) {
    (void)_cmd;
    if (![info.draggingPasteboard canReadObjectForClasses:@[NSURL.class] options:files_only()]) return NSDragOperationNone;
    NSPoint p = place(self, info.draggingLocation);
    desk_event('H', (int)p.x, (int)p.y, NULL, 0);
    return NSDragOperationCopy;
}
static void exited(NSView *self, SEL _cmd, id<NSDraggingInfo> info) {
    (void)self, (void)_cmd, (void)info;
    desk_event('L', 0, 0, NULL, 0);
}
static BOOL dropped(NSView *self, SEL _cmd, id<NSDraggingInfo> info) {
    (void)_cmd;
    return take(info.draggingPasteboard, place(self, info.draggingLocation));
}

static NSView *find(NSView *v, Class c) {
    if ([v isKindOfClass:c]) return v;
    for (NSView *s in v.subviews) {
        NSView *f = find(s, c);
        if (f) return f;
    }
    return nil;
}

// The Finder tells an app by message which files to open, not on its command line. Blood's own delegate does not listen to it.
static void opened(id self, SEL _cmd, NSApplication *app, NSArray<NSURL *> *urls) {
    (void)self, (void)_cmd, (void)app;
    NSData *paths = paths_of(urls);
    if (paths.length) desk_event('O', 0, 0, paths.bytes, paths.length);
}
// Before Blood makes its delegate: a file that starts the app is told while the window opens.
__attribute__((constructor)) static void hear_opened(void) {
    Class c = NSClassFromString(@"UiAppDelegate");
    if (c) class_addMethod(c, @selector(application:openURLs:), (IMP)opened, "v@:@@");
}

void es_desk_give_front(void) {}
void es_desk_leave_folder(void) {}  // the Finder starts programs in none, and from a terminal our own path may be a short one
void es_desk_sorry(const uint8_t *text, size_t len) { (void)text, (void)len; }

// Listens for the Finder's message before there is a window, for a start that gives its songs to another Earshine and ends.
@interface EsAsked : NSObject <NSApplicationDelegate>
@property NSData *paths;
@end
@implementation EsAsked
- (void)application:(NSApplication *)app openURLs:(NSArray<NSURL *> *)urls {
    (void)app;
    self.paths = paths_of(urls);
}
@end
uint64_t es_desk_asked(uint8_t *paths, size_t cap) {
    // Only an app in a bundle is told that way, and not the tests.
    if (!pthread_main_np() || !NSBundle.mainBundle.bundleIdentifier) return 0;
    @autoreleasepool {
        EsAsked *ear = [EsAsked new];
        NSApplication *app = [NSApplication sharedApplication];
        app.delegate = ear;
        [app finishLaunching];
        NSDate *end = [NSDate dateWithTimeIntervalSinceNow:0.7];
        while (!ear.paths && end.timeIntervalSinceNow > 0) {
            NSEvent *e = [app nextEventMatchingMask:NSEventMaskAny untilDate:[NSDate dateWithTimeIntervalSinceNow:0.05] inMode:NSDefaultRunLoopMode dequeue:YES];
            if (e) [app sendEvent:e];
        }
        app.delegate = nil;
        size_t n = ear.paths.length;
        if (!n || n > cap) return 0;
        memcpy(paths, ear.paths.bytes, n);
        return n;
    }
}
void es_desk_to_front(void) {
    if (!window) return;
    if (window.miniaturized) [window deminiaturize:nil];
    [NSApp activateIgnoringOtherApps:YES];
    [window makeKeyAndOrderFront:nil];
}

uint32_t es_desk_attach(double scale) {
    (void)scale;
    Class c = NSClassFromString(@"UiMetalView");
    if (!c || !NSApp) return 0;
    if (window) return 1;
    for (NSWindow *w in NSApp.windows) {
        NSView *v = w.contentView ? find(w.contentView, c) : nil;
        if (!v) continue;
        // False where the class has its own already: then Blood has learned it, and this file can go.
        if (!window && !class_addMethod(c, @selector(performDragOperation:), (IMP)dropped, "c@:@")) return 0;
        class_addMethod(c, @selector(draggingEntered:), (IMP)updated, "Q@:@");
        class_addMethod(c, @selector(draggingUpdated:), (IMP)updated, "Q@:@");
        class_addMethod(c, @selector(draggingExited:), (IMP)exited, "v@:@");
        [v registerForDraggedTypes:@[NSPasteboardTypeFileURL]];
        window = w;
        return 1;
    }
    return 0;
}

static NSArray<UTType *> *types(NSArray<NSString *> *endings) {
    NSMutableArray *out = [NSMutableArray array];
    for (NSString *e in endings) {
        UTType *t = [UTType typeWithFilenameExtension:e];
        if (t) [out addObject:t];
    }
    return out;
}

uint32_t es_desk_pick(uint32_t kind, const uint8_t *name, size_t len) {
    if (!desk_open_dialog()) return 0;
    if (!window) {
        static const char why[] = "There is no window to ask in.";
        desk_picked('N', why, sizeof why);
        return 1;
    }
    NSSavePanel *panel;
    if (kind == 3) {
        NSString *path = [[NSString alloc] initWithBytes:name length:len encoding:NSUTF8StringEncoding] ?: @"";
        panel = [NSSavePanel savePanel];
        panel.directoryURL = [NSURL fileURLWithPath:path.stringByDeletingLastPathComponent];
        panel.nameFieldStringValue = path.lastPathComponent;
        // The first one is what a name without an ending gets.
        BOOL wav = [path.pathExtension caseInsensitiveCompare:@"wav"] == NSOrderedSame;
        panel.allowedContentTypes = types(wav ? @[@"wav", @"flac"] : @[@"flac", @"wav"]);
        panel.canSelectHiddenExtension = NO;
        panel.extensionHidden = NO;
        if (@available(macOS 15.0, *)) panel.showsContentTypes = YES;
    } else if (kind == 2) {
        panel = [NSSavePanel savePanel];
        panel.nameFieldStringValue = [[NSString alloc] initWithBytes:name length:len encoding:NSUTF8StringEncoding] ?: @"";
        panel.allowedContentTypes = types(@[@"m3u8"]);
    } else {
        NSOpenPanel *open = [NSOpenPanel openPanel];
        open.canChooseFiles = kind == 0;
        open.canChooseDirectories = kind == 1;
        open.allowsMultipleSelection = YES;
        open.prompt = @"Add";
        if (kind == 0) open.allowedContentTypes = types(@[@"mp3", @"m4a", @"flac", @"wav", @"m3u", @"m3u8"]);
        panel = open;
    }
    [panel beginSheetModalForWindow:window completionHandler:^(NSModalResponse r) {
        NSData *paths = r != NSModalResponseOK ? nil : paths_of(kind >= 2 ? @[panel.URL] : ((NSOpenPanel *)panel).URLs);
        if (paths.length) desk_picked('P', paths.bytes, paths.length);
        else desk_picked('N', "", 1);
    }];
    return 1;
}

void es_desk_show_folder(const uint8_t *path, size_t len) {
    NSString *p = [[NSString alloc] initWithBytes:path length:len encoding:NSUTF8StringEncoding];
    BOOL folder = NO;
    // Not `open`, which would start a folder whose name ends in .app.
    if (!p.length || ![NSFileManager.defaultManager fileExistsAtPath:p isDirectory:&folder] || !folder || desk_alone() ||
        ![NSWorkspace.sharedWorkspace selectFile:nil inFileViewerRootedAtPath:p]) desk_no_folder();
}

int64_t es_desk_throw_away(const uint8_t *path, size_t len, uint8_t *place, size_t cap) {
    @autoreleasepool {
        NSString *p = [[NSString alloc] initWithBytes:path length:len encoding:NSUTF8StringEncoding];
        NSURL *now = nil;
        // Only files. A link is not followed.
        NSString *kind = p.length ? [NSFileManager.defaultManager attributesOfItemAtPath:p error:NULL].fileType : nil;
        if (![kind isEqual:NSFileTypeRegular] || ![NSFileManager.defaultManager trashItemAtURL:[NSURL fileURLWithPath:p] resultingItemURL:&now error:NULL]) return -1;
        const char *s = now.path.UTF8String;
        size_t n = s ? strlen(s) : 0;
        if (n > cap) n = 0;
        if (n) memcpy(place, s, n);
        return (int64_t)n;
    }
}

// ------------------------------------------------------------------ the windows and the display

static NSWindow *own_window(void) {
    Class c = NSClassFromString(@"UiMetalView");
    for (NSWindow *w in c ? NSApp.windows : @[])
        if (w != window && (w.isVisible || w.isMiniaturized) && w.contentView && find(w.contentView, c)) return w;
    return nil;
}

uint32_t es_desk_window(uint32_t own) {
    NSWindow *w = own ? own_window() : window;
    if (!w) return 0;
    return 1 | (w.styleMask & NSWindowStyleMaskFullScreen ? 2 : 0) | (w.occlusionState & NSWindowOcclusionStateVisible ? 0 : 4);
}

// A layer says when what it handed out was on the screen, but only to whoever asks then. Blood asks for it itself, so this
// goes in between. The handler runs on a thread of the system's.
static CALayer *carrier;
static uint64_t carried;  // both belong to the window's thread, which is where Blood draws
static pthread_mutex_t seen_gate = PTHREAD_MUTEX_INITIALIZER;
static struct { uint64_t asked, at; } seen[16];
static uint32_t seen_n;
static IMP next_drawable;

static id next_drawable_told(id self, SEL sel) {
    id<CAMetalDrawable> d = ((id(*)(id, SEL))next_drawable)(self, sel);
    if (!d || !carried || self != carrier || !NSThread.isMainThread) return d;
    uint64_t asked = carried;
    carried = 0;
    [d addPresentedHandler:^(id<MTLDrawable> x) {
        if (x.presentedTime <= 0) return;  // it never was
        pthread_mutex_lock(&seen_gate);
        if (seen_n == 16) memmove(seen, seen + 1, sizeof *seen * --seen_n);
        seen[seen_n].asked = asked;
        seen[seen_n++].at = (uint64_t)(x.presentedTime * 1e9);
        pthread_mutex_unlock(&seen_gate);
    }];
    return d;
}

void es_desk_carry(uint32_t own, uint64_t asked_ns) {
    NSWindow *w = own ? own_window() : window;
    Class c = NSClassFromString(@"UiMetalView");
    NSView *v = c && w.contentView ? find(w.contentView, c) : nil;
    if (![v.layer isKindOfClass:CAMetalLayer.class]) return;
    if (!next_drawable) next_drawable = method_setImplementation(class_getInstanceMethod(CAMetalLayer.class, @selector(nextDrawable)), (IMP)next_drawable_told);
    carrier = v.layer;
    carried = asked_ns;
}

uint32_t es_desk_seen(uint64_t *asked_ns, uint64_t *seen_ns) {
    pthread_mutex_lock(&seen_gate);
    uint32_t got = seen_n > 0;
    if (got) {
        *asked_ns = seen[0].asked;
        *seen_ns = seen[0].at;
        memmove(seen, seen + 1, sizeof *seen * --seen_n);
    }
    pthread_mutex_unlock(&seen_gate);
    return got;
}

uint64_t es_desk_frame_ns(uint32_t own) {
    NSInteger hz = (own ? own_window() : window).screen.maximumFramesPerSecond;
    return hz > 0 ? 1000000000u / (uint64_t)hz : 0;
}

// The system shows it again by itself as soon as it moves.
void es_desk_pointer(uint32_t show) { [NSCursor setHiddenUntilMouseMoves:!show]; }

void desk_awake(int on) {
    static id<NSObject> held;
    if (held) [NSProcessInfo.processInfo endActivity:held];
    held = on ? [NSProcessInfo.processInfo beginActivityWithOptions:NSActivityIdleDisplaySleepDisabled | NSActivityUserInitiatedAllowingIdleSystemSleep
                                                             reason:@"Showing a visual in full screen"] : nil;
}

uint32_t es_desk_still(void) { return NSWorkspace.sharedWorkspace.accessibilityDisplayShouldReduceMotion; }

void es_desk_fake_drop(const uint8_t *paths, size_t len) {
    @autoreleasepool {
        NSMutableArray *urls = [NSMutableArray array];
        for (const char *p = (const char *)paths, *end = p + len; p < end; p += strlen(p) + 1)
            [urls addObject:[NSURL fileURLWithPath:@(p) isDirectory:NO]];
        // The system's own unique names are only the time: tests that run at the same moment would share one.
        NSPasteboard *board = [NSPasteboard pasteboardWithName:[NSString stringWithFormat:@"earshine-test-%d", getpid()]];
        [board clearContents];
        [board writeObjects:urls];
        take(board, NSZeroPoint);
        [board releaseGlobally];
    }
}
