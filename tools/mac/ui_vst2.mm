// Opens PROBE's VST2 editor in a window, as a VST host on macOS does (effEditOpen with an NSView), and runs
// the application normally. It takes screenshots of the window: the panel; after a click on PARM; after a
// Control-click on the empty panel (its menu); after "About PROBE..." in that menu; after closing About.
// Each screenshot after the first reports how much of the panel changed. With a test build (PROBE_TEST_HOOKS) and PROBE_TEST_GLDUMP set, each
// screenshot also gets the frame the editor last drew, read back from OpenGL (out-prefix-N-gl.png), which
// shows the drawing even where a virtual machine's screen capture leaves OpenGL content out.
// usage: ui_vst2 PROBE.vst out-prefix [--hidpi | --scaling]
//   --scaling: exercise the zoom menu with the isolated settings in tests/mac/scaling.py
//   --hidpi: switch the main display to a 2x ("Retina") mode for this process first, if it has one
#import <Cocoa/Cocoa.h>
#include <algorithm>
#include <dirent.h>
#include <dlfcn.h>
#include <sys/stat.h>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

struct AEffect;
typedef intptr_t (*HostCallback)(AEffect*, int32_t, int32_t, intptr_t, void*, float);
struct AEffect {
    int32_t magic;
    intptr_t (*dispatcher)(AEffect*, int32_t, int32_t, intptr_t, void*, float);
    void (*process)(AEffect*, float**, float**, int32_t);
    void (*setParameter)(AEffect*, int32_t, float);
    float (*getParameter)(AEffect*, int32_t);
    int32_t numPrograms, numParams, numInputs, numOutputs, flags;
    intptr_t resvd1, resvd2;
    int32_t initialDelay, realQualities, offQualities;
    float ioRatio;
    void* object;
    void* user;
    int32_t uniqueID, version;
    void (*processReplacing)(AEffect*, float**, float**, int32_t);
    void (*processDoubleReplacing)(AEffect*, double**, double**, int32_t);
    char future[56];
};
struct ERect { int16_t top, left, bottom, right; };
enum { effOpen = 0, effClose = 1, effSetSampleRate = 10, effSetBlockSize = 11, effMainsChanged = 12, effEditGetRect = 13,
       effEditOpen = 14, effEditClose = 15, effEditIdle = 19 };

static NSWindow* gWin = nil;
static NSView* gHolder = nil;
static std::string gPrefix;
static int gFailures = 0;
static bool gScaling = false;

static intptr_t hostCallback(AEffect*, int32_t opcode, int32_t index, intptr_t value, void* ptr, float)
{
    switch (opcode) {
    case 1: return 2400;                      // audioMasterVersion
    case 15:                                  // audioMasterSizeWindow
        printf("[host] size window %d x %ld\n", index, (long)value);
        if (gWin) {
            [gWin setContentSize:NSMakeSize(index, (CGFloat)value)];
            [gHolder setFrame:NSMakeRect(0, 0, index, (CGFloat)value)];
        }
        return 1;
    case 16: return 48000;                    // audioMasterGetSampleRate
    case 17: return 256;                      // audioMasterGetBlockSize
    case 32: strcpy((char*)ptr, "probe-test"); return 1;
    case 33: strcpy((char*)ptr, "ui_vst2"); return 1;
    case 37: {                                // audioMasterCanDo
        const char* s = (const char*)ptr;
        return s && !strcmp(s, "sizeWindow") ? 1 : 0;
    }
    case 43: case 44: return 1;               // begin / end edit
    default: return 0;
    }
}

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

static void writePng(CGImageRef img, const std::string& path)
{
    NSBitmapImageRep* rep = [[NSBitmapImageRep alloc] initWithCGImage:img];
    NSData* png = [rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
    [png writeToFile:[NSString stringWithUTF8String:path.c_str()] atomically:YES];
}

// the last frame the editor drew (P6 PPM written by the test build) as a PNG
static void glFrame(int n)
{
    const char* dump = getenv("PROBE_TEST_GLDUMP");
    if (dump == nullptr || dump[0] == 0) return;
    const std::string src = std::string(dump) + ".ppm";
    FILE* f = fopen(src.c_str(), "rb");
    if (!f) { printf("capture %d: no OpenGL frame (%s)\n", n, src.c_str()); gFailures++; return; }
    int w = 0, h = 0, mx = 0;
    if (fscanf(f, "P6 %d %d %d", &w, &h, &mx) != 3 || w <= 0 || h <= 0) { fclose(f); gFailures++; return; }
    fgetc(f);
    std::vector<uint8_t> rgb((size_t)w * h * 3);
    const size_t got = fread(rgb.data(), 1, rgb.size(), f);
    fclose(f);
    if (got != rgb.size()) { printf("capture %d: short OpenGL frame\n", n); gFailures++; return; }
    if (gScaling) {
        const std::string raw = gPrefix + "-" + std::to_string(n) + ".ppm";
        NSData* frame = [NSData dataWithContentsOfFile:[NSString stringWithUTF8String:src.c_str()]];
        if (![frame writeToFile:[NSString stringWithUTF8String:raw.c_str()] atomically:YES]) ++gFailures;
    }
    NSBitmapImageRep* rep = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:nullptr pixelsWide:w pixelsHigh:h
        bitsPerSample:8 samplesPerPixel:3 hasAlpha:NO isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace
        bytesPerRow:w * 3 bitsPerPixel:24];
    memcpy(rep.bitmapData, rgb.data(), rgb.size());
    NSData* png = [rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
    const std::string path = gPrefix + "-" + std::to_string(n) + "-gl.png";
    [png writeToFile:[NSString stringWithUTF8String:path.c_str()] atomically:YES];
    // how much of the frame is not the black that is cleared before drawing
    size_t lit = 0;
    for (size_t i = 0; i < rgb.size(); i += 3) if (rgb[i] | rgb[i + 1] | rgb[i + 2]) lit++;
    printf("capture %d: OpenGL frame %d x %d, %.1f %% non-black -> %s\n", n, w, h, 100.0 * lit / ((size_t)w * h), path.c_str());
}

static std::vector<uint8_t> gFirst;   // capture 1's pixels (RGBA), to measure the changes

static std::vector<uint8_t> pixels(CGImageRef img)
{
    const size_t w = CGImageGetWidth(img), h = CGImageGetHeight(img);
    std::vector<uint8_t> px(w * h * 4);
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(px.data(), w, h, 8, w * 4, cs, kCGImageAlphaPremultipliedLast);
    CGContextDrawImage(ctx, CGRectMake(0, 0, w, h), img);
    CGContextRelease(ctx);
    CGColorSpaceRelease(cs);
    // macOS redraws its translucent title bar when another window gains focus.
    // Compare only the client area, using the actual screenshot's backing scale.
    const NSSize size = gHolder.bounds.size;
    if (size.width > 0 && size.height > 0) {
        const size_t rows = (size_t)(w * size.height / size.width + 0.5);
        if (rows && rows < h) px.erase(px.begin(), px.begin() + (h - rows) * w * 4);
    }
    return px;
}

static void capture(int n)
{
    const std::string path = gPrefix + "-" + std::to_string(n) + ".png";
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    CGImageRef img = CGWindowListCreateImage(CGRectNull, kCGWindowListOptionIncludingWindow, (CGWindowID)gWin.windowNumber,
                                             kCGWindowImageBoundsIgnoreFraming | kCGWindowImageBestResolution);
#pragma clang diagnostic pop
    if (img) {
        writePng(img, path);
        printf("capture %d: window %zu x %zu -> %s\n", n, CGImageGetWidth(img), CGImageGetHeight(img), path.c_str());
        const std::vector<uint8_t> px = pixels(img);
        if (n == 1) gFirst = px;
        else if (px.size() == gFirst.size()) {
            size_t diff = 0;
            for (size_t i = 0; i < px.size(); i += 4)
                if (px[i] != gFirst[i] || px[i + 1] != gFirst[i + 1] || px[i + 2] != gFirst[i + 2]) diff++;
            printf("capture %d: %.2f %% of the panel differs from capture 1\n", n, 400.0 * diff / px.size());
        }
        CGImageRelease(img);
    } else {
        printf("capture %d: CGWindowListCreateImage failed\n", n);
        gFailures++;
    }
    glFrame(n);
    fflush(stdout);
}

// a click at panel coordinates (top-left origin, in points): the left button, or the left button with Control
// held, the Mac's right click. (AppKit cannot make a right-button event with the button number the hardware
// gives it, so the right button itself is left to real mice: pugl hands both to the panel as the right button.)
enum Click { kLeft, kControl };
static void click(double x, double y, Click kind)
{
    const NSRect content = [gWin contentRectForFrameRect:gWin.frame];
    const NSPoint p = NSMakePoint(x, content.size.height - y);
    const NSEventModifierFlags m = kind == kControl ? NSEventModifierFlagControl : 0;
    const NSTimeInterval t = [[NSProcessInfo processInfo] systemUptime];
    NSEvent* e1 = [NSEvent mouseEventWithType:NSEventTypeLeftMouseDown location:p modifierFlags:m timestamp:t
                                 windowNumber:gWin.windowNumber context:nil eventNumber:0 clickCount:1 pressure:1.0];
    NSEvent* e2 = [NSEvent mouseEventWithType:NSEventTypeLeftMouseUp location:p modifierFlags:m timestamp:t + 0.05
                                 windowNumber:gWin.windowNumber context:nil eventNumber:1 clickCount:1 pressure:0.0];
    // Exercise the editor view even when another application is in the foreground.
    [gHolder.subviews.firstObject mouseDown:e1];
    [gHolder.subviews.firstObject mouseUp:e2];
    printf("%s click at %.0f, %.0f\n", kind == kControl ? "control" : "left", x, y);
    fflush(stdout);
}

static void after(double seconds, void (^block)(void))
{
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(seconds * NSEC_PER_SEC)), dispatch_get_main_queue(), block);
}

// Work in panel coordinates even while the host is resizing the window.
static void clickPanel(double x, double y)
{
    const NSSize size = gHolder.bounds.size;
    const double scale = std::min(size.width / 789.0, size.height / 466.0);
    click(x * scale, y * scale, kLeft);
}

static void sizeMenuItem(int rowY)
{
    clickPanel(716, 456);
    clickPanel(683, rowY);
}

// Schedule relative to the preceding action. Slow screen captures on a VM
// must not queue the next click and its readback on the same run-loop turn.
static void scalingPair(AEffect* fx, int i, dispatch_block_t finish)
{
    if (i < 5) {
        sizeMenuItem(297 + 16*i);
        after(.75, ^{
            capture(4 + 2*i);
            sizeMenuItem(416);
            after(.65, ^{
                capture(5 + 2*i);
                if (i != 4) sizeMenuItem(416);
                after(.4, ^{ scalingPair(fx,i+1,finish); });
            });
        });
        return;
    }
    // Reopen on the same host view with the filter disabled at 125%.
    sizeMenuItem(313);
    after(.75, ^{
        sizeMenuItem(416);
        after(.65, ^{
            fx->dispatcher(fx, effEditClose, 0, 0, nullptr, 0.0f);
            // Give AppKit a turn to release the previous editor's views.
            after(.15, ^{
                fx->dispatcher(fx, effEditOpen, 0, 0, (__bridge void*)gHolder, 0.0f);
                after(1.5, ^{
                    capture(14);
                    sizeMenuItem(416);
                    after(1.0, ^{ capture(15); after(.3,finish); });
                });
            });
        });
    });
}

static void scalingSequence(AEffect* fx, dispatch_block_t finish)
{
    after(1.5, ^{
        capture(1);
        clickPanel(716,456);
        after(.65, ^{
            capture(2);
            clickPanel(683,416);
            after(.65, ^{
                capture(3);
                scalingPair(fx,0,finish);
            });
        });
    });
}

static void describeViews(NSView* v, int depth)
{
    if (depth > 6) return;
    printf("%*s%s frame %.0f,%.0f %.0f x %.0f%s\n", depth * 2, "", NSStringFromClass([v class]).UTF8String,
           v.frame.origin.x, v.frame.origin.y, v.frame.size.width, v.frame.size.height, v.hidden ? " hidden" : "");
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    if ([v isKindOfClass:[NSOpenGLView class]]) {
        NSOpenGLView* gl = (NSOpenGLView*)v;
        NSOpenGLContext* ctx = gl.openGLContext;
        printf("%*s  OpenGL view: pixel format %s, context %s, best resolution %d\n", depth * 2, "",
               gl.pixelFormat ? "yes" : "NO", ctx ? "yes" : "NO", (int)gl.wantsBestResolutionOpenGLSurface);
    }
#pragma clang diagnostic pop
    for (NSView* s in v.subviews) describeViews(s, depth + 1);
}

static void switchToHiDPI()
{
    const CGDirectDisplayID disp = CGMainDisplayID();
    CGDisplayModeRef cur = CGDisplayCopyDisplayMode(disp);
    printf("display: %zu x %zu points, %zu x %zu pixels\n", CGDisplayModeGetWidth(cur), CGDisplayModeGetHeight(cur),
           CGDisplayModeGetPixelWidth(cur), CGDisplayModeGetPixelHeight(cur));
    CGDisplayModeRelease(cur);
    NSDictionary* opts = @{(__bridge NSString*)kCGDisplayShowDuplicateLowResolutionModes: @YES};
    CFArrayRef modes = CGDisplayCopyAllDisplayModes(disp, (__bridge CFDictionaryRef)opts);
    CGDisplayModeRef best = nullptr;
    for (CFIndex i = 0; modes && i < CFArrayGetCount(modes); i++) {
        CGDisplayModeRef m = (CGDisplayModeRef)CFArrayGetValueAtIndex(modes, i);
        const size_t w = CGDisplayModeGetWidth(m), pw = CGDisplayModeGetPixelWidth(m);
        printf("  mode %zu x %zu points, %zu x %zu pixels\n", w, CGDisplayModeGetHeight(m), pw, CGDisplayModeGetPixelHeight(m));
        if (pw == 2 * w && w >= 1000 && (!best || w > CGDisplayModeGetWidth(best))) best = m;
    }
    if (best) {
        CGDisplayConfigRef cfg;
        CGBeginDisplayConfiguration(&cfg);
        CGConfigureDisplayWithDisplayMode(cfg, disp, best, nullptr);
        const CGError e = CGCompleteDisplayConfiguration(cfg, kCGConfigureForAppOnly);
        printf("hidpi: switched to %zu x %zu points (error %d)\n", CGDisplayModeGetWidth(best), CGDisplayModeGetHeight(best), (int)e);
    } else {
        printf("hidpi: the display has no 2x mode\n");
    }
    if (modes) CFRelease(modes);
}

int main(int argc, char** argv)
{
    if (argc < 3) { fprintf(stderr, "usage: %s PROBE.vst out-prefix [--hidpi | --scaling]\n", argv[0]); return 1; }
    gPrefix = argv[2];
    const bool hidpi = argc > 3 && !strcmp(argv[3], "--hidpi");
    gScaling = argc > 3 && !strcmp(argv[3], "--scaling");
    // This test changes preferences. Always confine them to the capture folder.
    if (gScaling && setenv("HOME", (gPrefix + "-home").c_str(), 1) != 0) return 1;
    @autoreleasepool {
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
        if (hidpi) switchToHiDPI();
        printf("screen backing scale %.1f\n", [NSScreen mainScreen].backingScaleFactor);

        void* lib = dlopen(bundleBinary(argv[1]).c_str(), RTLD_NOW | RTLD_LOCAL);
        if (!lib) { fprintf(stderr, "dlopen: %s\n", dlerror()); return 1; }
        typedef AEffect* (*MainProc)(HostCallback);
        MainProc mainProc = (MainProc)dlsym(lib, "VSTPluginMain");
        AEffect* fx = mainProc ? mainProc(hostCallback) : nullptr;
        if (!fx || fx->magic != 0x56737450) { fprintf(stderr, "cannot open the plugin\n"); return 1; }
        fx->dispatcher(fx, effOpen, 0, 0, nullptr, 0.0f);
        fx->dispatcher(fx, effSetSampleRate, 0, 0, nullptr, 48000.0f);
        fx->dispatcher(fx, effSetBlockSize, 0, 256, nullptr, 0.0f);
        fx->dispatcher(fx, effMainsChanged, 0, 1, nullptr, 0.0f);
        if (!(fx->flags & 1)) { fprintf(stderr, "no editor\n"); return 1; }   // effFlagsHasEditor

        ERect* r = nullptr;
        fx->dispatcher(fx, effEditGetRect, 0, 0, &r, 0.0f);
        const int w = r ? r->right - r->left : 0, h = r ? r->bottom - r->top : 0;
        printf("editor rect before opening: %d x %d\n", w, h);
        if (w <= 0 || h <= 0) { fprintf(stderr, "no editor size\n"); return 1; }

        gWin = [[NSWindow alloc] initWithContentRect:NSMakeRect(120, 120, w, h) styleMask:NSWindowStyleMaskTitled
                                             backing:NSBackingStoreBuffered defer:NO];
        gWin.title = @"PROBE 1.5 (VST2)";
        gWin.releasedWhenClosed = NO;
        gHolder = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, w, h)];
        [gWin setContentView:gHolder];
        [gWin makeKeyAndOrderFront:nil];
        fx->dispatcher(fx, effEditOpen, 0, 0, (__bridge void*)gHolder, 0.0f);
        r = nullptr;
        fx->dispatcher(fx, effEditGetRect, 0, 0, &r, 0.0f);
        if (r) printf("editor rect after opening: %d x %d\n", r->right - r->left, r->bottom - r->top);

        NSTimer* idle = [NSTimer scheduledTimerWithTimeInterval:1.0 / 60.0 repeats:YES block:^(NSTimer*) {
            fx->dispatcher(fx, effEditIdle, 0, 0, nullptr, 0.0f);
        }];

        dispatch_block_t finish = ^{
            [idle invalidate];
            fx->dispatcher(fx, effEditClose, 0, 0, nullptr, 0.0f);
            [gWin orderOut:nil];
            fx->dispatcher(fx, effMainsChanged, 0, 0, nullptr, 0.0f);
            fx->dispatcher(fx, effClose, 0, 0, nullptr, 0.0f);
            [NSApp stop:nil];
            [NSApp postEvent:[NSEvent otherEventWithType:NSEventTypeApplicationDefined location:NSZeroPoint modifierFlags:0
                                                 timestamp:0 windowNumber:0 context:nil subtype:0 data1:0 data2:0] atStart:NO];
        };

        if (gScaling) {
            scalingSequence(fx,finish);
        } else {
            // the coordinates are the panel's (789 x 466), as in the Linux editor tests
            after(2.0, ^{ describeViews(gHolder, 0); capture(1); click(678, 341, kLeft); });   // PARM: the Parameters dialog
            after(3.5, ^{ capture(2); click(394, 411, kLeft); });                              // its OK button
            after(4.5, ^{ click(100, 160, kControl); });                                      // Control-click on the empty panel
            after(5.5, ^{ capture(3); click(150, 265, kLeft); });                              // its "About PROBE..."
            after(6.5, ^{ capture(4); click(400, 200, kLeft); });                              // close the About window
            after(7.5, ^{ capture(5); });
            after(8.0,finish);
        }
        [NSApp run];
        printf("done, %d capture failures\n", gFailures);
        return gFailures == 0 ? 0 : 2;
    }
}
