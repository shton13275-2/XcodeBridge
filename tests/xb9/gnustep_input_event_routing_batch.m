#import <AppKit/AppKit.h>
#include <stdio.h>
#include <stdlib.h>

@interface XB9InputProbeView : NSView
{
  NSUInteger _keyDownCount;
  NSUInteger _mouseDownCount;
  NSUInteger _lastModifierFlags;
}
- (NSUInteger)keyDownCount;
- (NSUInteger)mouseDownCount;
- (NSUInteger)lastModifierFlags;
@end

@implementation XB9InputProbeView
- (BOOL)acceptsFirstResponder { return YES; }
- (void)keyDown:(NSEvent *)event
{
  _keyDownCount++;
  _lastModifierFlags = [event modifierFlags];
  [super keyDown:event];
}
- (void)mouseDown:(NSEvent *)event
{
  _mouseDownCount++;
  _lastModifierFlags = [event modifierFlags];
}
- (NSUInteger)keyDownCount { return _keyDownCount; }
- (NSUInteger)mouseDownCount { return _mouseDownCount; }
- (NSUInteger)lastModifierFlags { return _lastModifierFlags; }
@end

static int check(BOOL condition, const char *message)
{
  if (!condition) { fprintf(stderr, "FAIL: %s\n", message); return 0; }
  return 1;
}

int main(void)
{
  NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
  NSApplication *app = [NSApplication sharedApplication];
  NSWindow *window = [[NSWindow alloc]
    initWithContentRect:NSMakeRect(0, 0, 240, 160)
              styleMask:NSTitledWindowMask
                backing:NSBackingStoreBuffered defer:YES];
  NSView *content = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 240, 160)];
  XB9InputProbeView *view = [[XB9InputProbeView alloc]
    initWithFrame:NSMakeRect(20, 20, 100, 80)];
  NSEvent *key = nil;
  NSEvent *mouse = nil;
  int ok = 1;

  [window setContentView:content];
  [content addSubview:view];

  /* GNUstep's NSWindow implementation only permits titled or resizable
     windows to become key by default. A borderless test window silently
     rejects makeKeyAndOrderFront:, so use a titled window for this probe. */
  ok &= check([window canBecomeKeyWindow],
              "titled test window is eligible to become key");
  [app activateIgnoringOtherApps:YES];
  [window makeKeyAndOrderFront:nil];

  ok &= check([window isVisible], "window is visible for synthetic event routing");
  ok &= check([window isKeyWindow], "window is key before keyboard and mouse dispatch");
  ok &= check([window makeFirstResponder:view], "view becomes first responder");

  key = [[NSEvent keyEventWithType:NSKeyDown
                          location:NSZeroPoint
                     modifierFlags:NSCommandKeyMask
                         timestamp:[[NSDate date] timeIntervalSinceReferenceDate]
                      windowNumber:[window windowNumber]
                           context:[window graphicsContext]
                        characters:@"a"
       charactersIgnoringModifiers:@"a"
                          isARepeat:NO
                            keyCode:0] retain];
  ok &= check(key != nil, "synthetic command-modified key event is created");
  if (key != nil)
    {
      [app sendEvent:key];
      ok &= check([view keyDownCount] == 1, "key-down reaches the first responder");
      ok &= check(([view lastModifierFlags] & NSCommandKeyMask) != 0,
                  "key-down preserves the Command modifier flag");
    }

  mouse = [[NSEvent mouseEventWithType:NSLeftMouseDown
                              location:NSMakePoint(40, 40)
                         modifierFlags:NSControlKeyMask
                             timestamp:[[NSDate date] timeIntervalSinceReferenceDate]
                          windowNumber:[window windowNumber]
                               context:[window graphicsContext]
                           eventNumber:1
                            clickCount:1
                              pressure:1.0] retain];
  ok &= check(mouse != nil, "synthetic left mouse-down event is created");
  if (mouse != nil)
    {
      ok &= check([mouse window] == window, "mouse event resolves to the target window");
      ok &= check([content hitTest:[mouse locationInWindow]] == view,
                  "mouse event location hit-tests to the probe view");
      [app sendEvent:mouse];
      ok &= check([view mouseDownCount] == 1,
                  "mouse-down is delivered to the view under the event location");
      ok &= check(([view lastModifierFlags] & NSControlKeyMask) != 0,
                  "mouse-down preserves the Control modifier flag");
    }

  ok &= check([window isKeyWindow], "synthetic dispatch keeps the target window key");
  [window orderOut:nil];
  [mouse release];
  [key release];
  [view release];
  [content release];
  [window release];
  [pool drain];

  if (!ok) return EXIT_FAILURE;
  puts("XB9_GNUSTEP_INPUT_EVENT_ROUTING_BATCH_OK");
  return EXIT_SUCCESS;
}
