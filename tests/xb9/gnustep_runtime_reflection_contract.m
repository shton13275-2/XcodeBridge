#import <Foundation/Foundation.h>
#include <objc/runtime.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

@interface XB9RuntimeBase : NSObject
{
@public
  long _baseValue;
}
- (long)baseValue;
+ (const char *)baseMarker;
@end

@implementation XB9RuntimeBase
- (long)baseValue { return _baseValue; }
+ (const char *)baseMarker { return "base"; }
@end

@interface XB9RuntimeChild : XB9RuntimeBase
{
@public
  int _childValue;
}
- (long)childValueForDelta:(long)delta;
@end

@implementation XB9RuntimeChild
- (long)childValueForDelta:(long)delta { return (long)_childValue + delta; }
@end

static int check(int condition, const char *message)
{
  if (!condition)
    {
      fprintf(stderr, "FAIL: %s\n", message);
      return 0;
    }
  return 1;
}

int main(void)
{
  NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
  int ok = 1;
  unsigned int methodCount = 0;
  Method *methods = NULL;
  Method inheritedMethod = NULL;
  Method ownMethod = NULL;
  Method classMethod = NULL;
  Ivar childIvar = NULL;
  XB9RuntimeChild *object = nil;
  Class childClass = objc_getClass("XB9RuntimeChild");
  Class baseClass = objc_getClass("XB9RuntimeBase");
  Class metaClass = Nil;
  const char *encoding = NULL;
  ptrdiff_t ivarOffset = -1;
  unsigned int i;
  int foundOwnMethod = 0;
  int foundInheritedMethod = 0;

  ok &= check(childClass != Nil, "compiled child class is registered");
  ok &= check(baseClass != Nil, "compiled base class is registered");
  if (!ok)
    {
      [pool drain];
      return EXIT_FAILURE;
    }

  ok &= check(class_getName(childClass) != NULL &&
              strcmp(class_getName(childClass), "XB9RuntimeChild") == 0,
              "class_getName reports the registered class name");
  ok &= check(class_getSuperclass(childClass) == baseClass,
              "class_getSuperclass reports the direct superclass");

  metaClass = object_getClass((id)childClass);
  ok &= check(metaClass != Nil && class_isMetaClass(metaClass),
              "object_getClass on a class returns its metaclass");

  inheritedMethod = class_getInstanceMethod(childClass, @selector(baseValue));
  ok &= check(inheritedMethod != NULL,
              "class_getInstanceMethod finds a method inherited from a superclass");
  if (inheritedMethod != NULL)
    {
      ok &= check(sel_isEqual(method_getName(inheritedMethod), @selector(baseValue)),
                  "method_getName returns the inherited method selector");
      ok &= check(method_getNumberOfArguments(inheritedMethod) == 2,
                  "zero-parameter instance method reports self and _cmd");
      encoding = method_getTypeEncoding(inheritedMethod);
      ok &= check(encoding != NULL && encoding[0] != '\0',
                  "method_getTypeEncoding returns a non-empty method encoding");
    }

  ownMethod = class_getInstanceMethod(childClass,
                                      @selector(childValueForDelta:));
  ok &= check(ownMethod != NULL,
              "class_getInstanceMethod finds a method implemented by the class");
  if (ownMethod != NULL)
    {
      ok &= check(method_getNumberOfArguments(ownMethod) == 3,
                  "one-parameter instance method reports self, _cmd, and its argument");
      ok &= check(method_getTypeEncoding(ownMethod) != NULL,
                  "method type encoding is available for the child method");
    }

  methods = class_copyMethodList(childClass, &methodCount);
  ok &= check(methods != NULL && methodCount > 0,
              "class_copyMethodList returns methods implemented by the child");
  for (i = 0; methods != NULL && i < methodCount; i++)
    {
      SEL selector = method_getName(methods[i]);
      if (sel_isEqual(selector, @selector(childValueForDelta:)))
        foundOwnMethod = 1;
      if (sel_isEqual(selector, @selector(baseValue)))
        foundInheritedMethod = 1;
    }
  ok &= check(foundOwnMethod,
              "class_copyMethodList includes the child implementation");
  ok &= check(!foundInheritedMethod,
              "class_copyMethodList excludes methods implemented only by a superclass");
  free(methods);
  methods = NULL;

  classMethod = class_getClassMethod(childClass, @selector(baseMarker));
  ok &= check(classMethod != NULL,
              "class_getClassMethod finds an inherited class method");
  if (classMethod != NULL)
    {
      ok &= check(sel_isEqual(method_getName(classMethod), @selector(baseMarker)),
                  "class method metadata reports its selector");
    }

  childIvar = class_getInstanceVariable(childClass, "_childValue");
  ok &= check(childIvar != NULL,
              "class_getInstanceVariable finds the child instance variable");
  if (childIvar != NULL)
    {
      ok &= check(strcmp(ivar_getName(childIvar), "_childValue") == 0,
                  "ivar_getName reports the instance variable name");
      encoding = ivar_getTypeEncoding(childIvar);
      ok &= check(encoding != NULL && encoding[0] != '\0',
                  "ivar_getTypeEncoding returns a non-empty type encoding");
      ivarOffset = ivar_getOffset(childIvar);
      ok &= check(ivarOffset >= (ptrdiff_t)sizeof(id),
                  "instance variable offset is beyond the object header");
      ok &= check(class_getInstanceSize(childClass) >=
                    (size_t)ivarOffset + sizeof(int),
                  "class_getInstanceSize covers the child instance variable");
    }

  object = [[childClass alloc] init];
  ok &= check(object != nil, "runtime-registered child class can be allocated");
  if (object != nil)
    {
      ok &= check(object_getClass(object) == childClass,
                  "object_getClass reports the allocated object's class");
      object->_childValue = 7;
      ok &= check([object childValueForDelta:5] == 12,
                  "message dispatch invokes the child method");
      ok &= check([object baseValue] == 0,
                  "message dispatch resolves an inherited instance method");
      [object release];
    }

  [pool drain];
  if (!ok) return EXIT_FAILURE;
  puts("XB9_GNUSTEP_RUNTIME_REFLECTION_CONTRACT_OK");
  return EXIT_SUCCESS;
}
