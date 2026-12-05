#import <AppKit/AppKit.h>
#include <stdio.h>
#include <stdlib.h>

@interface XB9FirstResponderProbeView : NSView
{
  BOOL _allowsBecome;
  BOOL _allowsResign;
  NSUInteger _becomeCount;
  NSUInteger _resignCount;
}
- (void)setAllowsBecome:(BOOL)value;
- (void)setAllowsResign:(BOOL)value;
- (NSUInteger)becomeCount;
- (NSUInteger)resignCount;
@end

@implementation XB9FirstResponderProbeView
- (id)initWithFrame:(NSRect)frame
{
  self = [super initWithFrame:frame];
  if (self != nil)
    {
      _allowsBecome = YES;
      _allowsResign = YES;
      _becomeCount = 0;
      _resignCount = 0;
    }
  return self;
}

- (BOOL)acceptsFirstResponder
{
  return YES;
}

- (BOOL)becomeFirstResponder
{
  _becomeCount++;
  return _allowsBecome;
}

- (BOOL)resignFirstResponder
{
  _resignCount++;
  return _allowsResign;
}

- (void)setAllowsBecome:(BOOL)value
{
  _allowsBecome = value;
}

- (void)setAllowsResign:(BOOL)value
{
  _allowsResign = value;
}

- (NSUInteger)becomeCount
{
  return _becomeCount;
}

- (NSUInteger)resignCount
{
  return _resignCount;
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
  XB9FirstResponderProbeView *first = nil;
  XB9FirstResponderProbeView *second = nil;
  NSUInteger secondBecomeCount = 0;
  int ok = 1;
  BOOL changed = NO;

  (void)application;
  window = [[NSWindow alloc]
    initWithContentRect: NSMakeRect(0, 0, 320, 240)
              styleMask: NSBorderlessWindowMask
                backing: NSBackingStoreBuffered
                  defer: YES];
  content = [[NSView alloc] initWithFrame: NSMakeRect(0, 0, 320, 240)];
  first = [[XB9FirstResponderProbeView alloc]
    initWithFrame: NSMakeRect(10, 10, 100, 40)];
  second = [[XB9FirstResponderProbeView alloc]
    initWithFrame: NSMakeRect(10, 60, 100, 40)];

  [window setContentView: content];
  [content addSubview: first];
  [content addSubview: second];

  ok &= check([first window] == window && [second window] == window,
              "both probe views belong to the tested window");

  changed = [window makeFirstResponder: first];
  ok &= check(changed, "window accepts the initial first-responder change");
  ok &= check([window firstResponder] == first,
              "the requested view becomes first responder");

  [first setAllowsResign: NO];
  secondBecomeCount = [second becomeCount];
  changed = [window makeFirstResponder: second];
  ok &= check(!changed,
              "window rejects a change when the current responder refuses to resign");
  ok &= check([window firstResponder] == first,
              "the current responder remains first responder after refusing to resign");
  ok &= check([second becomeCount] == secondBecomeCount,
              "the proposed responder is not asked to become first responder after resignation fails");

  [first setAllowsResign: YES];
  [second setAllowsBecome: NO];
  changed = [window makeFirstResponder: second];
  ok &= check(changed,
              "window completes the transition when the proposed responder refuses to become first responder");
  ok &= check([window firstResponder] == window,
              "window becomes first responder when the proposed responder refuses promotion");

  [second setAllowsBecome: YES];
  changed = [window makeFirstResponder: second];
  ok &= check(changed, "window accepts a later successful responder transition");
  ok &= check([window firstResponder] == second,
              "the second view becomes first responder when it accepts promotion");

  changed = [window makeFirstResponder: nil];
  ok &= check(changed, "nil request successfully returns first-responder status to the window");
  ok &= check([window firstResponder] == window,
              "window is first responder after a nil request");

  if (window != nil)
    [window release];
  [second release];
  [first release];
  [content release];
  [pool drain];

  if (!ok)
    return EXIT_FAILURE;

  puts("XB9_GNUSTEP_WINDOW_FIRST_RESPONDER_TRANSITIONS_OK");
  return EXIT_SUCCESS;
}
