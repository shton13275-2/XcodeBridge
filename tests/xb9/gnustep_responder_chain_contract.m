#import <AppKit/AppKit.h>
#include <stdio.h>
#include <stdlib.h>

@interface XB9ActionResponder : NSResponder
{
  NSUInteger _invocationCount;
  id _receivedSender;
}
- (void) recordAction: (id)sender;
- (NSUInteger) invocationCount;
- (id) receivedSender;
@end

@implementation XB9ActionResponder
- (void) recordAction: (id)sender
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
  XB9ActionResponder *leaf = [[XB9ActionResponder alloc] init];
  XB9ActionResponder *middle = [[XB9ActionResponder alloc] init];
  XB9ActionResponder *target = [[XB9ActionResponder alloc] init];
  NSObject *sender = [[NSObject alloc] init];
  int ok = 1;

  [leaf setNextResponder: middle];
  [middle setNextResponder: target];

  ok &= check([leaf nextResponder] == middle,
              "leaf nextResponder getter returns the assigned responder");
  ok &= check([middle nextResponder] == target,
              "middle nextResponder getter returns the assigned responder");

  ok &= check([leaf tryToPerform: @selector(recordAction:) with: sender],
              "action lookup forwards to the first responder that implements it");
  ok &= check([leaf invocationCount] == 0,
              "leaf does not receive an action implemented by a later responder");
  ok &= check([middle invocationCount] == 0,
              "middle does not receive an action implemented by a later responder");
  ok &= check([target invocationCount] == 1,
              "target receives the forwarded action exactly once");
  ok &= check([target receivedSender] == sender,
              "forwarded action preserves the sender object");

  [middle setNextResponder: nil];
  ok &= check(![leaf tryToPerform: @selector(recordAction:) with: nil],
              "action lookup returns NO when the remaining chain has no target");
  ok &= check([target invocationCount] == 1,
              "a detached responder is not invoked through the shortened chain");

  [sender release];
  [target release];
  [middle release];
  [leaf release];
  [pool drain];

  if (!ok)
    return EXIT_FAILURE;

  puts("XB9_GNUSTEP_RESPONDER_CHAIN_CONTRACT_OK");
  return EXIT_SUCCESS;
}
