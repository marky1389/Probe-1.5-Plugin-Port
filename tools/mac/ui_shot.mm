// Opens PROBE's Audio Unit editor in a window (as an AU host does), lets it draw for a moment, and saves a
// screenshot of the window with screencapture. Used by ci.sh to check that the panel draws on macOS.
// usage: ui_shot PROBE.component out.png [seconds]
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

int main(int argc, char** argv)
{
    if (argc < 3) { fprintf(stderr, "usage: %s PROBE.component out.png [seconds]\n", argv[0]); return 1; }
    const double seconds = argc > 3 ? atof(argv[3]) : 3.0;
    @autoreleasepool {
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
        [NSApp finishLaunching];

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
        printf("view %.0f x %.0f points, backing scale %.1f\n", vs.width, vs.height, [NSScreen mainScreen].backingScaleFactor);

        NSWindow* win = [[NSWindow alloc] initWithContentRect:NSMakeRect(120, 120, vs.width, vs.height)
                                                    styleMask:NSWindowStyleMaskTitled backing:NSBackingStoreBuffered defer:NO];
        win.title = @"PROBE 1.5";
        win.releasedWhenClosed = NO;
        [win setContentView:view];
        [win makeKeyAndOrderFront:nil];
        [NSApp activateIgnoringOtherApps:YES];

        NSDate* until = [NSDate dateWithTimeIntervalSinceNow:seconds];
        while ([until timeIntervalSinceNow] > 0) {
            NSEvent* ev = [NSApp nextEventMatchingMask:NSEventMaskAny untilDate:[NSDate dateWithTimeIntervalSinceNow:0.05]
                                                inMode:NSDefaultRunLoopMode dequeue:YES];
            if (ev) [NSApp sendEvent:ev];
        }
        const std::string cmd = "screencapture -x -o -l" + std::to_string((long)win.windowNumber) + " '" + argv[2] + "'";
        const int rc = system(cmd.c_str());
        printf("%s -> %d\n", cmd.c_str(), rc);

        [win orderOut:nil];
        [win setContentView:nil];
        AudioUnitUninitialize(au);
        AudioComponentInstanceDispose(au);
        free(info);
        return rc == 0 ? 0 : 2;
    }
}
