// Opens PROBE's Audio Unit editor in a window, as an AU host does, and runs the application normally.
// It takes screenshots of the window (the panel; after a click on PARM; after a right-click on the empty
// panel), so the drawing, the mouse coordinates and the dialogs can be checked on macOS.
// usage: ui_shot PROBE.component out-prefix          (writes out-prefix-1.png, -2.png, -3.png)
#import <Cocoa/Cocoa.h>
#import <AudioToolbox/AudioToolbox.h>
#import <AudioUnit/AUCocoaUIView.h>
#include <dirent.h>
#include <dlfcn.h>
#include <cstdio>
#include <cstdlib>
#include <string>

static std::string bundleBinary(const std::string& bundle)
{
    const std::string dir = bundle + "/Contents/MacOS";
    std::string bin;
    if (DIR* d = opendir(dir.c_str())) {
        while (dirent* e = readdir(d)) if (e->d_name[0] != '.') { bin = dir + "/" + e->d_name; break; }
        closedir(d);
    }
    return bin;
}

static NSWindow* gWin = nil;
static std::string gPrefix;
static int gFailures = 0;

// this process's own window: no screen recording permission needed
static void capture(int n)
{
    const std::string path = gPrefix + "-" + std::to_string(n) + ".png";
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    CGImageRef img = CGWindowListCreateImage(CGRectNull, kCGWindowListOptionIncludingWindow, (CGWindowID)gWin.windowNumber,
                                             kCGWindowImageBoundsIgnoreFraming | kCGWindowImageBestResolution);
#pragma clang diagnostic pop
    if (img) {
        NSBitmapImageRep* rep = [[NSBitmapImageRep alloc] initWithCGImage:img];
        NSData* png = [rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
        [png writeToFile:[NSString stringWithUTF8String:path.c_str()] atomically:YES];
        printf("capture %d: %zu x %zu -> %s\n", n, CGImageGetWidth(img), CGImageGetHeight(img), path.c_str());
        CGImageRelease(img);
    } else {
        const std::string cmd = "screencapture -x -o -l" + std::to_string((long)gWin.windowNumber) + " '" + path + "'";
        const int rc = system(cmd.c_str());
        printf("capture %d: CGWindowListCreateImage failed, %s -> %d\n", n, cmd.c_str(), rc);
        if (rc != 0) gFailures++;
    }
    fflush(stdout);
}

// a click at panel coordinates (top-left origin, in points)
static void click(double x, double y, bool right)
{
    const NSRect content = [gWin contentRectForFrameRect:gWin.frame];
    const NSPoint p = NSMakePoint(x, content.size.height - y);   // window coordinates: bottom-left origin
    const NSEventType down = right ? NSEventTypeRightMouseDown : NSEventTypeLeftMouseDown;
    const NSEventType up = right ? NSEventTypeRightMouseUp : NSEventTypeLeftMouseUp;
    const NSTimeInterval t = [[NSProcessInfo processInfo] systemUptime];
    NSEvent* e1 = [NSEvent mouseEventWithType:down location:p modifierFlags:0 timestamp:t windowNumber:gWin.windowNumber
                                      context:nil eventNumber:0 clickCount:1 pressure:1.0];
    NSEvent* e2 = [NSEvent mouseEventWithType:up location:p modifierFlags:0 timestamp:t + 0.05 windowNumber:gWin.windowNumber
                                      context:nil eventNumber:1 clickCount:1 pressure:0.0];
    [NSApp postEvent:e1 atStart:NO];
    [NSApp postEvent:e2 atStart:NO];
    printf("%s click at %.0f, %.0f\n", right ? "right" : "left", x, y);
    fflush(stdout);
}

static void after(double seconds, void (^block)(void))
{
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(seconds * NSEC_PER_SEC)), dispatch_get_main_queue(), block);
}

int main(int argc, char** argv)
{
    if (argc < 3) { fprintf(stderr, "usage: %s PROBE.component out-prefix\n", argv[0]); return 1; }
    gPrefix = argv[2];
    @autoreleasepool {
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];

        void* lib = dlopen(bundleBinary(argv[1]).c_str(), RTLD_NOW | RTLD_LOCAL);
        if (!lib) { fprintf(stderr, "dlopen: %s\n", dlerror()); return 1; }
        void* factory = dlsym(lib, "PluginAUFactory");
        const AudioComponentDescription desc = {kAudioUnitType_MusicDevice, 'Pr15', 'PrbP', 0, 0};
        AudioComponent comp = AudioComponentRegister(&desc, CFSTR("PROBE test: PROBE 1.5"), 0x10507,
                                                     (AudioComponentFactoryFunction)factory);
        AudioUnit au = nullptr;
        if (!comp || AudioComponentInstanceNew(comp, &au) != noErr || AudioUnitInitialize(au) != noErr) {
            fprintf(stderr, "cannot open the AU\n"); return 1;
        }
        UInt32 size = 0; Boolean writable = false;
        if (AudioUnitGetPropertyInfo(au, kAudioUnitProperty_CocoaUI, kAudioUnitScope_Global, 0, &size, &writable) != noErr) {
            fprintf(stderr, "no Cocoa UI\n"); return 1;
        }
        AudioUnitCocoaViewInfo* info = (AudioUnitCocoaViewInfo*)malloc(size);
        AudioUnitGetProperty(au, kAudioUnitProperty_CocoaUI, kAudioUnitScope_Global, 0, info, &size);
        NSString* className = (__bridge NSString*)info->mCocoaAUViewClass[0];
        NSURL* bundleURL = (__bridge NSURL*)info->mCocoaAUViewBundleLocation;
        Class cls = NSClassFromString(className);
        if (!cls) cls = [[NSBundle bundleWithURL:bundleURL] classNamed:className];
        printf("view class %s in %s\n", className.UTF8String, bundleURL.path.UTF8String);
        if (!cls) { fprintf(stderr, "view class not found\n"); return 1; }
        id<AUCocoaUIBase> viewFactory = [[cls alloc] init];
        NSView* view = [viewFactory uiViewForAudioUnit:au withSize:NSZeroSize];
        if (!view) { fprintf(stderr, "no view\n"); return 1; }
        const NSSize vs = view.frame.size;
        printf("view %.0f x %.0f points, screen backing scale %.1f\n", vs.width, vs.height,
               [NSScreen mainScreen].backingScaleFactor);

        gWin = [[NSWindow alloc] initWithContentRect:NSMakeRect(120, 120, vs.width, vs.height)
                                           styleMask:NSWindowStyleMaskTitled backing:NSBackingStoreBuffered defer:NO];
        gWin.title = @"PROBE 1.5";
        gWin.releasedWhenClosed = NO;
        [gWin setContentView:view];
        [gWin makeKeyAndOrderFront:nil];
        [NSApp activateIgnoringOtherApps:YES];

        // the coordinates are the panel's (789 x 466), as in the Linux editor tests
        after(2.0, ^{ capture(1); click(678, 341, false); });      // PARM: the Parameters dialog
        after(3.5, ^{ capture(2); click(394, 411, false); });      // its Close button
        after(4.5, ^{ click(100, 160, true); });                  // right-click on the empty panel: the menu
        after(5.5, ^{ capture(3); click(400, 200, false); });      // close the menu
        after(6.5, ^{
            [gWin orderOut:nil];
            [gWin setContentView:nil];
            AudioUnitUninitialize(au);
            AudioComponentInstanceDispose(au);
            free(info);
            [NSApp stop:nil];
            [NSApp postEvent:[NSEvent otherEventWithType:NSEventTypeApplicationDefined location:NSZeroPoint modifierFlags:0
                                                 timestamp:0 windowNumber:0 context:nil subtype:0 data1:0 data2:0] atStart:NO];
        });
        [NSApp run];
        printf("done, %d capture failures\n", gFailures);
        return gFailures == 0 ? 0 : 2;
    }
}
