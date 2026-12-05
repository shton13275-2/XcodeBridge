#import <AppKit/AppKit.h>
#include <stdio.h>
#include <stdlib.h>

@interface XB9KeyLoopProbeView : NSView
{
  BOOL _allowsFirstResponder;
}
- (void)setAllowsFirstResponder:(BOOL)value;
@end

@implementation XB9KeyLoopProbeView
- (id)initWithFrame:(NSRect)frame
{
  self = [super initWithFrame:frame];
  if (self != nil)
    {
      _allowsFirstResponder = YES;
    }
  return self;
}

- (BOOL)acceptsFirstResponder
{
  return _allowsFirstResponder;
}

- (void)setAllowsFirstResponder:(BOOL)value
{
  _allowsFirstResponder = value;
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

int
main(void)
{
  NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
  NSApplication *application = [NSApplication sharedApplication];
  NSWindow *window = nil;
  NSView *content = nil;
  XB9KeyLoopProbeView *first = nil;
  XB9KeyLoopProbeView *second = nil;
  XB9KeyLoopProbeView *third = nil;
  int ok = 1;

  (void)application;
  window = [[NSWindow alloc]
    initWithContentRect: NSMakeRect(0, 0, 320, 240)
              styleMask: NSBorderlessWindowMask
                backing: NSBackingStoreBuffered
                  defer: YES];
  content = [[NSView alloc] initWithFrame: NSMakeRect(0, 0, 320, 240)];
  first = [[XB9KeyLoopProbeView alloc]
    initWithFrame: NSMakeRect(10, 10, 100, 40)];
  second = [[XB9KeyLoopProbeView alloc]
    initWithFrame: NSMakeRect(10, 60, 100, 40)];
  third = [[XB9KeyLoopProbeView alloc]
    initWithFrame: NSMakeRect(10, 110, 100, 40)];

  [window setContentView: content];
  [content addSubview: first];
  [content addSubview: second];
  [content addSubview: third];

  [first setNextKeyView: second];
  [second setNextKeyView: third];
  [third setNextKeyView: first];

  ok &= check([first window] == window
              && [second window] == window
              && [third window] == window,
              "all key-loop views belong to the tested window");
  ok &= check([first nextKeyView] == second
              && [second nextKeyView] == third
              && [third nextKeyView] == first,
              "nextKeyView links form the configured cycle");
  ok &= check([second previousKeyView] == first
              && [third previousKeyView] == second
              && [first previousKeyView] == third,
              "setNextKeyView maintains reciprocal previousKeyView links");

  ok &= check([first nextValidKeyView] == second,
              "nextValidKeyView returns the next eligible view");
  ok &= check([third previousValidKeyView] == second,
              "previousValidKeyView returns the previous eligible view");

  ok &= check([window makeFirstResponder: first],
              "first view can become the initial first responder");
  [window selectNextKeyView: nil];
  ok &= check([window firstResponder] == second,
              "selectNextKeyView advances from the first view to the second");
  [window selectNextKeyView: nil];
  ok &= check([window firstResponder] == third,
              "selectNextKeyView advances from the second view to the third");
  [window selectPreviousKeyView: nil];
  ok &= check([window firstResponder] == second,
              "selectPreviousKeyView moves back to the second view");

  [second setAllowsFirstResponder: NO];
  ok &= check([first nextValidKeyView] == third,
              "nextValidKeyView skips a view that refuses first-responder status");
  ok &= check([third previousValidKeyView] == first,
              "previousValidKeyView skips a view that refuses first-responder status");

  ok &= check([window makeFirstResponder: first],
              "first view can be reselected before testing the skipped view");
  [window selectNextKeyView: nil];
  ok &= check([window firstResponder] == third,
              "selectNextKeyView skips the ineligible second view");

  [window selectPreviousKeyView: nil];
  ok &= check([window firstResponder] == first,
              "selectPreviousKeyView skips the ineligible second view");

  if (window != nil)
    [window release];
  [third release];
  [second release];
  [first release];
  [content release];
  [pool drain];

  if (!ok)
    return EXIT_FAILURE;

  puts("XB9_GNUSTEP_KEY_VIEW_LOOP_NAVIGATION_OK");
  return EXIT_SUCCESS;
}
