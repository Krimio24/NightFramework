#import "night_internal.h"
#import <TargetConditionals.h>
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>
#import <GameController/GameController.h>
#import <CoreGraphics/CoreGraphics.h>
#import <CoreFoundation/CoreFoundation.h>
#if TARGET_OS_IPHONE
#import <AudioToolbox/AudioToolbox.h>
#endif
#include <time.h>

#if TARGET_OS_IPHONE
#import <UIKit/UIKit.h>
static CAMetalLayer* g_attached_layer;
#else
#import <AppKit/AppKit.h>

@interface NightWindowDelegate : NSObject <NSWindowDelegate>
@end

@interface NightRenderView : NSView
- (void)handleTouches:(NSEvent*)event down:(BOOL)down;
@end

static NSWindow* g_window;
static NightWindowDelegate* g_window_delegate;

@implementation NightWindowDelegate
- (BOOL)windowShouldClose:(id)sender {
    (void)sender;
    g_night.should_close = true;
    return YES;
}

- (void)windowDidResize:(NSNotification*)notification {
    (void)notification;
    if (g_window.contentView) {
        NSRect bounds = g_window.contentView.bounds;
        night_platform_apply_resize((int32_t)bounds.size.width,
                                    (int32_t)bounds.size.height);
    }
}
@end

@implementation NightRenderView
- (BOOL)acceptsFirstResponder {
    return YES;
}

- (void)mouseMoved:(NSEvent*)event {
    NSPoint point = [self convertPoint:event.locationInWindow fromView:nil];
    night_platform_apply_mouse_position((int32_t)point.x,
                                        (int32_t)(self.bounds.size.height - point.y));
}

- (void)mouseDragged:(NSEvent*)event {
    [self mouseMoved:event];
}

- (void)rightMouseDragged:(NSEvent*)event {
    [self mouseMoved:event];
}

- (void)mouseDown:(NSEvent*)event {
    [self mouseMoved:event];
    night_platform_apply_mouse_button(0, true);
}

- (void)mouseUp:(NSEvent*)event {
    night_platform_apply_mouse_button(0, false);
}

- (void)rightMouseDown:(NSEvent*)event {
    [self mouseMoved:event];
    night_platform_apply_mouse_button(1, true);
}

- (void)rightMouseUp:(NSEvent*)event {
    night_platform_apply_mouse_button(1, false);
}

- (void)keyDown:(NSEvent*)event {
    NSString* text = event.charactersIgnoringModifiers.uppercaseString;
    int key = text.length ? (int)[text characterAtIndex:0] : 0;
    switch (event.keyCode) {
        case 53: key = NIGHT_KEY_ESCAPE; break;
        case 36: key = NIGHT_KEY_ENTER; break;
        case 48: key = NIGHT_KEY_TAB; break;
        case 49: key = NIGHT_KEY_SPACE; break;
        case 123: key = NIGHT_KEY_LEFT; break;
        case 124: key = NIGHT_KEY_RIGHT; break;
        case 125: key = NIGHT_KEY_DOWN; break;
        case 126: key = NIGHT_KEY_UP; break;
        case 122: key = NIGHT_KEY_F1; break;
        case 120: key = NIGHT_KEY_F2; break;
        case 99: key = NIGHT_KEY_F3; break;
        case 118: key = NIGHT_KEY_F4; break;
        default: break;
    }
    night_platform_apply_key(key, true);
}

- (void)keyUp:(NSEvent*)event {
    NSString* text = event.charactersIgnoringModifiers.uppercaseString;
    int key = text.length ? (int)[text characterAtIndex:0] : 0;
    switch (event.keyCode) {
        case 53: key = NIGHT_KEY_ESCAPE; break;
        case 36: key = NIGHT_KEY_ENTER; break;
        case 48: key = NIGHT_KEY_TAB; break;
        case 49: key = NIGHT_KEY_SPACE; break;
        case 123: key = NIGHT_KEY_LEFT; break;
        case 124: key = NIGHT_KEY_RIGHT; break;
        case 125: key = NIGHT_KEY_DOWN; break;
        case 126: key = NIGHT_KEY_UP; break;
        case 122: key = NIGHT_KEY_F1; break;
        case 120: key = NIGHT_KEY_F2; break;
        case 99: key = NIGHT_KEY_F3; break;
        case 118: key = NIGHT_KEY_F4; break;
        default: break;
    }
    night_platform_apply_key(key, false);
}

- (void)handleTouches:(NSEvent*)event down:(BOOL)down {
    NSSet<NSTouch*>* touches = [event touchesMatchingPhase:NSTouchPhaseAny inView:self];
    for (NSTouch* touch in touches) {
        NSPoint normalized = touch.normalizedPosition;
        float x = (float)((normalized.x + 1.0) * 0.5 * self.bounds.size.width);
        float y = (float)((1.0 - normalized.y) * 0.5 * self.bounds.size.height);
        int32_t identifier = (int32_t)[(id)touch.identity hash];
        night_platform_apply_touch(identifier, x, y, down != NO);
    }
}

- (void)touchesBeganWithEvent:(NSEvent*)event {
    [self handleTouches:event down:YES];
    [super touchesBeganWithEvent:event];
}

- (void)touchesMovedWithEvent:(NSEvent*)event {
    [self handleTouches:event down:YES];
    [super touchesMovedWithEvent:event];
}

- (void)touchesEndedWithEvent:(NSEvent*)event {
    [self handleTouches:event down:NO];
    [super touchesEndedWithEvent:event];
}

- (void)touchesCancelledWithEvent:(NSEvent*)event {
    [self handleTouches:event down:NO];
    [super touchesCancelledWithEvent:event];
}
@end
#endif

void night_platform_apply_resize(int32_t width, int32_t height) {
    if (width <= 0 || height <= 0) return;
    if (night_fb_resize(width, height)) {
        g_night.width = width;
        g_night.height = height;
    }
    if (g_night.fb_width == width && g_night.fb_height == height &&
        g_night.backend_vt && g_night.backend_vt->resize) {
        g_night.backend_vt->resize(width, height);
    }
}

void night_platform_apply_key(int32_t key, bool down) {
    if (key > 0 && key < (int32_t)(sizeof(g_night.keys_down) / sizeof(g_night.keys_down[0]))) {
        g_night.keys_down[key] = down;
    }
}

void night_platform_apply_mouse_position(int32_t x, int32_t y) {
    g_night.mouse_pos.x = (float)x;
    g_night.mouse_pos.y = (float)y;
}

void night_platform_apply_mouse_button(int32_t button, bool down) {
    if (button >= 0 && button < (int32_t)(sizeof(g_night.mouse_down) / sizeof(g_night.mouse_down[0]))) {
        g_night.mouse_down[button] = down;
    }
}

bool night_platform_vibrate(float duration_sec, float intensity) {
#if TARGET_OS_IPHONE
    (void)duration_sec;
    (void)intensity;
    AudioServicesPlaySystemSound(kSystemSoundID_Vibrate);
    return true;
#else
    (void)duration_sec;
    (void)intensity;
    return false;
#endif
}

bool night_platform_gamepad_rumble(int32_t gamepad, float low_frequency,
                                   float high_frequency, float duration_sec) {
    (void)gamepad;
    (void)low_frequency;
    (void)high_frequency;
    (void)duration_sec;
    return false;
}

static void poll_gamepads(void) {
    NSArray<GCController*>* controllers = [GCController controllers];
    for (int32_t index = 0; index < NIGHT_MAX_GAMEPADS; ++index) {
        if (index >= (int32_t)controllers.count) {
            night_platform_apply_gamepad(index, false, 0, NULL);
            continue;
        }
        GCController* controller = controllers[(NSUInteger)index];
        GCExtendedGamepad* gamepad = controller.extendedGamepad;
        if (!gamepad) {
            night_platform_apply_gamepad(index, false, 0, NULL);
            continue;
        }

        uint32_t buttons = 0;
        if (gamepad.buttonA.isPressed) buttons |= NIGHT_GAMEPAD_BUTTON_A;
        if (gamepad.buttonB.isPressed) buttons |= NIGHT_GAMEPAD_BUTTON_B;
        if (gamepad.buttonX.isPressed) buttons |= NIGHT_GAMEPAD_BUTTON_X;
        if (gamepad.buttonY.isPressed) buttons |= NIGHT_GAMEPAD_BUTTON_Y;
        if (gamepad.leftShoulder.isPressed) buttons |= NIGHT_GAMEPAD_BUTTON_LEFT_SHOULDER;
        if (gamepad.rightShoulder.isPressed) buttons |= NIGHT_GAMEPAD_BUTTON_RIGHT_SHOULDER;
        if (gamepad.buttonOptions.isPressed) buttons |= NIGHT_GAMEPAD_BUTTON_START;
        if (gamepad.buttonMenu.isPressed) buttons |= NIGHT_GAMEPAD_BUTTON_BACK;
        if (gamepad.leftThumbstickButton.isPressed) buttons |= NIGHT_GAMEPAD_BUTTON_LEFT_STICK;
        if (gamepad.rightThumbstickButton.isPressed) buttons |= NIGHT_GAMEPAD_BUTTON_RIGHT_STICK;
        if (gamepad.dpad.up.isPressed) buttons |= NIGHT_GAMEPAD_BUTTON_DPAD_UP;
        if (gamepad.dpad.down.isPressed) buttons |= NIGHT_GAMEPAD_BUTTON_DPAD_DOWN;
        if (gamepad.dpad.left.isPressed) buttons |= NIGHT_GAMEPAD_BUTTON_DPAD_LEFT;
        if (gamepad.dpad.right.isPressed) buttons |= NIGHT_GAMEPAD_BUTTON_DPAD_RIGHT;
        float axes[NIGHT_GAMEPAD_AXIS_COUNT] = {
            gamepad.leftThumbstick.xAxis.value,
            -gamepad.leftThumbstick.yAxis.value,
            gamepad.rightThumbstick.xAxis.value,
            -gamepad.rightThumbstick.yAxis.value,
            gamepad.leftTrigger.value,
            gamepad.rightTrigger.value
        };
        night_platform_apply_gamepad(index, true, buttons, axes);
    }
}

bool night_platform_window_create(const char* title, int32_t width,
                                  int32_t height, bool resizable) {
    (void)resizable;
#if TARGET_OS_IPHONE
    if (!g_attached_layer) return false;
    g_attached_layer.pixelFormat = MTLPixelFormatBGRA8Unorm;
    g_attached_layer.framebufferOnly = YES;
    g_night.native_window = (__bridge void*)g_attached_layer;
    return true;
#else
    [NSApplication sharedApplication];
    [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
    [NSApp finishLaunching];

    NSRect frame = NSMakeRect(0, 0, width, height);
    NSWindowStyleMask style = NSWindowStyleMaskTitled |
                              NSWindowStyleMaskClosable |
                              NSWindowStyleMaskMiniaturizable;
    if (resizable) style |= NSWindowStyleMaskResizable;
    g_window = [[NSWindow alloc] initWithContentRect:frame
                                           styleMask:style
                                             backing:NSBackingStoreBuffered
                                               defer:NO];
    if (!g_window) return false;
    NightRenderView* view = [[NightRenderView alloc] initWithFrame:frame];
    view.wantsLayer = YES;
    view.acceptsTouchEvents = YES;
    CAMetalLayer* layer = [CAMetalLayer layer];
    layer.frame = view.bounds;
    layer.pixelFormat = MTLPixelFormatBGRA8Unorm;
    view.layer = layer;
    g_window.contentView = view;
    g_window.title = [NSString stringWithUTF8String:title ? title : "NightFramework"];
    g_window_delegate = [[NightWindowDelegate alloc] init];
    g_window.delegate = g_window_delegate;
    g_window.acceptsMouseMovedEvents = YES;
    [g_window makeFirstResponder:view];
    [g_window center];
    [g_window makeKeyAndOrderFront:nil];
    [NSApp activateIgnoringOtherApps:YES];
    g_apple_width = width;
    g_apple_height = height;
    g_night.native_window = (__bridge void*)layer;
    return true;
#endif
}

void night_platform_window_destroy(void) {
#if TARGET_OS_IPHONE
    g_night.native_window = NULL;
#else
    g_window.delegate = nil;
    [g_window close];
    g_window = nil;
    g_window_delegate = nil;
    g_night.native_window = NULL;
#endif
}

bool night_platform_window_poll(void) {
#if TARGET_OS_IPHONE
    poll_gamepads();
    return !g_night.should_close;
#else
    @autoreleasepool {
        NSEvent* event;
        NSDate* limit = [NSDate dateWithTimeIntervalSinceNow:0.001];
        while ((event = [NSApp nextEventMatchingMask:NSEventMaskAny
                                           untilDate:limit
                                              inMode:NSDefaultRunLoopMode
                                             dequeue:YES])) {
            [NSApp sendEvent:event];
            [NSApp updateWindows];
            limit = [NSDate dateWithTimeIntervalSinceNow:0.0];
        }
    }
    poll_gamepads();
    return !g_night.should_close;
#endif
}

double night_platform_get_time_sec(void) {
    struct timespec time_value;
    if (clock_gettime(CLOCK_MONOTONIC, &time_value) != 0) return 0.0;
    return (double)time_value.tv_sec + (double)time_value.tv_nsec * 1.0e-9;
}

void night_platform_present_pixels(const uint32_t* pixels, int32_t width, int32_t height) {
    if (!pixels || width <= 0 || height <= 0 || !g_night.native_window) return;
    size_t count = (size_t)width * (size_t)height;
    if (count > SIZE_MAX / sizeof(uint32_t)) return;
    CFDataRef data = CFDataCreate(kCFAllocatorDefault, (const UInt8*)pixels,
                                  (CFIndex)(count * sizeof(uint32_t)));
    if (!data) return;
    CGDataProviderRef provider = CGDataProviderCreateWithCFData(data);
    CGColorSpaceRef color_space = CGColorSpaceCreateDeviceRGB();
    CGImageRef image = provider && color_space
        ? CGImageCreate((size_t)width, (size_t)height, 8, 32,
                        (size_t)width * sizeof(uint32_t), color_space,
                        kCGBitmapByteOrder32Big | kCGImageAlphaLast,
                        provider, NULL, false, kCGRenderingIntentDefault)
        : NULL;
    if (image) {
        CAMetalLayer* layer = (__bridge CAMetalLayer*)g_night.native_window;
        layer.contentsGravity = kCAGravityResizeAspect;
        layer.contents = (__bridge id)image;
        CGImageRelease(image);
    }
    if (color_space) CGColorSpaceRelease(color_space);
    if (provider) CGDataProviderRelease(provider);
    CFRelease(data);
}

#if TARGET_OS_IPHONE
void night_apple_attach_metal_layer(void* layer) {
    g_attached_layer = (__bridge CAMetalLayer*)layer;
}
#else
void night_apple_attach_metal_layer(void* layer) {
    (void)layer;
}
#endif

void night_apple_resize(int32_t width, int32_t height) {
    night_platform_apply_resize(width, height);
    if (g_night.native_window) {
        CAMetalLayer* layer = (__bridge CAMetalLayer*)g_night.native_window;
        layer.drawableSize = CGSizeMake(width, height);
    }
}

void night_apple_touch(float x, float y, bool down) {
    night_platform_apply_mouse_position((int32_t)x, (int32_t)y);
    night_platform_apply_mouse_button(0, down);
}

void night_apple_touch_id(int32_t id, float x, float y, bool down) {
    night_platform_apply_touch(id, x, y, down);
}
