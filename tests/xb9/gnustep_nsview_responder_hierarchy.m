#import <AppKit/AppKit.h>
#include <stdio.h>
#include <stdlib.h>

@interface XB9HierarchyActionView : NSView
{
  NSUInteger _invocationCount;
  id _receivedSender;
}
- (void) recordHierarchyAction: (id)sender;
- (NSUInteger) invocationCount;
- (id) receivedSender;
@end

@implementation XB9HierarchyActionView
- (void) recordHierarchyAction: (id)sender
{
  _invocationCount++;
  _receivedSender = sender;
}
- (NSUInteger) invocationCount
{
  return _invocationCount;
}
- (id) receivedSender
{
  return _receivedSender;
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
  XB9HierarchyActionView *root =
    [[XB9HierarchyActionView alloc] initWithFrame: NSMakeRect(0, 0, 200, 200)];
  NSView *middle = [[NSView alloc] initWithFrame: NSMakeRect(0, 0, 100, 100)];
  NSView *leaf = [[NSView alloc] initWithFrame: NSMakeRect(0, 0, 50, 50)];
  NSObject *sender = [[NSObject alloc] init];
  int ok = 1;

  [root addSubview: middle];
  [middle addSubview: leaf];

  ok &= check([leaf superview] == middle,
              "adding leaf establishes its superview");
  ok &= check([middle superview] == root,
              "adding middle establishes its superview");
  ok &= check([leaf nextResponder] == middle,
              "adding leaf automatically links its next responder to middle");
  ok &= check([middle nextResponder] == root,
              "adding middle automatically links its next responder to root");

  ok &= check([leaf tryToPerform: @selector(recordHierarchyAction:)
                            with: sender],
              "action travels through the nested view hierarchy to root");
  ok &= check([root invocationCount] == 1,
              "root handles the hierarchy action exactly once");
  ok &= check([root receivedSender] == sender,
              "hierarchy forwarding preserves the sender object");

  [middle removeFromSuperview];
  ok &= check([middle superview] == nil,
              "removing middle clears its superview");
  ok &= check([middle nextResponder] == nil,
              "removing middle clears its responder link to root");
  ok &= check([leaf nextResponder] == middle,
              "removing an ancestor does not rewrite the leaf-to-middle link");
  ok &= check(![leaf tryToPerform: @selector(recordHierarchyAction:)
                             with: sender],
              "action no longer reaches root after middle is detached");
  ok &= check([root invocationCount] == 1,
              "detached root receives no additional action");

  [sender release];
  [leaf release];
  [middle release];
  [root release];
  [pool drain];

  if (!ok)
    return EXIT_FAILURE;

  puts("XB9_GNUSTEP_NSVIEW_RESPONDER_HIERARCHY_OK");
  return EXIT_SUCCESS;
}
