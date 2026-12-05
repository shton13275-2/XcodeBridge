#import <AppKit/AppKit.h>
#include <stdio.h>
#include <stdlib.h>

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

static BOOL
chain_reaches_window(NSResponder *start, NSWindow *window)
{
  NSResponder *cursor = start;
  NSUInteger hops = 0;

  while (cursor != nil && hops < 16)
    {
      if (cursor == window)
        return YES;
      cursor = [cursor nextResponder];
      hops++;
    }
  return NO;
}

int
main(void)
{
  NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
  NSApplication *application = [NSApplication sharedApplication];
  NSWindow *window = nil;
  NSView *content = nil;
  NSView *parent = nil;
  NSView *child = nil;
  int ok = 1;

  (void)application;
  window = [[NSWindow alloc]
    initWithContentRect: NSMakeRect(0, 0, 320, 240)
              styleMask: NSBorderlessWindowMask
                backing: NSBackingStoreBuffered
                  defer: YES];
  content = [[NSView alloc] initWithFrame: NSMakeRect(0, 0, 320, 240)];
  parent = [[NSView alloc] initWithFrame: NSMakeRect(10, 10, 200, 160)];
  child = [[NSView alloc] initWithFrame: NSMakeRect(5, 5, 80, 60)];

  [window setContentView: content];
  [content addSubview: parent];
  [parent addSubview: child];

  ok &= check([child nextResponder] == parent,
              "adding a child view sets its next responder to the superview");
  ok &= check([parent nextResponder] == content,
              "adding a parent view sets its next responder to the content view");
  ok &= check([child superview] == parent,
              "child view is attached to the expected parent");
  ok &= check([parent superview] == content,
              "parent view is attached to the content view");
  ok &= check([child window] == window,
              "nested view resolves the containing window");
  ok &= check(chain_reaches_window(child, window),
              "automatic next-responder chain reaches its NSWindow");

  [child removeFromSuperview];
  ok &= check([child superview] == nil,
              "removed child has no superview");
  ok &= check([child nextResponder] == nil,
              "removing a child clears its automatic next-responder link");

  [parent addSubview: child];
  ok &= check([child superview] == parent,
              "reattaching the child restores its superview");
  ok &= check([child nextResponder] == parent,
              "reattaching the child restores its next-responder link");
  ok &= check(chain_reaches_window(child, window),
              "reattached child again reaches the containing window");

  if (window != nil)
    [window release];
  [child release];
  [parent release];
  [content release];
  [pool drain];

  if (!ok)
    return EXIT_FAILURE;

  puts("XB9_GNUSTEP_VIEW_HIERARCHY_RESPONDER_CHAIN_OK");
  return EXIT_SUCCESS;
}
