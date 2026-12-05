#import <AppKit/AppKit.h>
#include <stdio.h>
#include <stdlib.h>

@interface XB9KeyboardEventProbeView : NSView
{
  NSUInteger _keyDownCount;
}
- (NSUInteger)keyDownCount;
@end

@implementation XB9KeyboardEventProbeView
- (BOOL)acceptsFirstResponder
{
  return YES;
}

- (void)keyDown:(NSEvent *)event
{
  _keyDownCount++;
  [super keyDown:event];
}

- (NSUInteger)keyDownCount
{
  return _keyDownCount;
}
@end

static int
check(BOOL condition, const char *message)
{
  if (!condition)
    {
      fprintf(stderr, "FAIL: %s\n", message);
      return 0;
    }
  return 1;
}

static NSEvent *
makeTabEvent(NSWindow *window, NSUInteger modifiers)
{
  return [NSEvent keyEventWithType: NSKeyDown
                          location: NSZeroPoint
                     modifierFlags: modifiers
                         timestamp: [[NSDate date]
                                      timeIntervalSinceReferenceDate]
                      windowNumber: [window windowNumber]
                           context: [window graphicsContext]
                        characters: @"\t"
       charactersIgnoringModifiers: @"\t"
                          isARepeat: NO
                            keyCode: 48];
}

int
main(void)
{
  NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
  NSApplication *application = [NSApplication sharedApplication];
  NSWindow *window = nil;
  NSView *content = nil;
  XB9KeyboardEventProbeView *first = nil;
  XB9KeyboardEventProbeView *second = nil;
  XB9KeyboardEventProbeView *third = nil;
  NSEvent *tab = nil;
  NSEvent *shiftTab = nil;
  int ok = 1;

  window = [[NSWindow alloc]
    initWithContentRect: NSMakeRect(0, 0, 320, 240)
              styleMask: NSBorderlessWindowMask
                backing: NSBackingStoreBuffered
                  defer: YES];
  content = [[NSView alloc] initWithFrame: NSMakeRect(0, 0, 320, 240)];
  first = [[XB9KeyboardEventProbeView alloc]
    initWithFrame: NSMakeRect(10, 10, 100, 40)];
  second = [[XB9KeyboardEventProbeView alloc]
    initWithFrame: NSMakeRect(10, 60, 100, 40)];
  third = [[XB9KeyboardEventProbeView alloc]
    initWithFrame: NSMakeRect(10, 110, 100, 40)];

  [window setContentView: content];
  [content addSubview: first];
  [content addSubview: second];
  [content addSubview: third];
  [first setNextKeyView: second];
  [second setNextKeyView: third];
  [third setNextKeyView: first];

  /* A visible but non-key window is enough for GNUstep's sendEvent path. */
  [window orderFrontRegardless];
  ok &= check([window isVisible],
              "orderFrontRegardless makes the test window visible");
  ok &= check(![window isKeyWindow],
              "the test window remains non-key; no key-window activation is requested");
  ok &= check([window windowNumber] != 0,
              "the visible test window has a routable window number");

  ok &= check([window makeFirstResponder: first],
              "first view becomes the initial first responder");

  tab = [makeTabEvent(window, 0) retain];
  ok &= check(tab != nil, "synthetic Tab NSEvent is created");
  if (tab != nil)
    {
      [application sendEvent: tab];
      ok &= check([first keyDownCount] == 1,
                  "Tab key-down reaches the current first responder");
      ok &= check([window firstResponder] == second,
                  "Tab delivered through NSApplication advances to the second view");
    }

  shiftTab = [makeTabEvent(window, NSShiftKeyMask) retain];
  ok &= check(shiftTab != nil, "synthetic Shift-Tab NSEvent is created");
  if (shiftTab != nil)
    {
      [application sendEvent: shiftTab];
      ok &= check([second keyDownCount] == 1,
                  "Shift-Tab key-down reaches the current first responder");
      ok &= check([window firstResponder] == first,
                  "Shift-Tab delivered through NSApplication returns to the first view");
    }

  ok &= check(![window isKeyWindow],
              "event dispatch did not make the test window the key window");

  [window orderOut: nil];
  [shiftTab release];
  [tab release];
  [window release];
  [third release];
  [second release];
  [first release];
  [content release];
  [pool drain];

  if (!ok)
    return EXIT_FAILURE;

  puts("XB9_GNUSTEP_KEYBOARD_EVENT_DISPATCH_OK");
  return EXIT_SUCCESS;
}
