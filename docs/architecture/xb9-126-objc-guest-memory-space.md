# XB9-126: Build a sealed guest memory space for Objective-C dispatch

## Goal

Connect the checked `objc_super` reader from XB9-125 to the real root and dependency mappings, while allowing callers to explicitly register the live guest stack interval that contains a super descriptor.

## Implemented

- Add `objc_guest_memory` with a fixed-capacity region table. Each entry translates one guest-visible address interval to a host mapping interval.
- Import readable segments from the already mapped root executable and every completed/bound dependency dylib. The application mapping is added transactionally: invalid dependency transaction state, bad segment geometry, address overflow, or overlapping guest ranges leaves the caller's memory space unchanged.
- Register each readable segment under its preferred Mach-O VM address and under its rebased host address when the two differ. This supports both metadata-derived VM addresses and pointer values already rewritten by the loader.
- Skip segments without the initial read protection. Registration also calls `VirtualQuery` and rejects uncommitted, no-access, guard, or otherwise non-readable Windows pages.
- Allow a caller to explicitly add a live host range as an identity-mapped guest range. This is how the current x86_64 dispatch caller registers a stack interval containing an `objc_super` descriptor.
- Seal the table after all application and stack ranges are registered. Sealing sorts ranges for binary lookup and prevents further mutation; reads are safe for concurrent and recursive dispatch use.
- A read succeeds only when the entire requested byte range lies inside one registered region. Unregistered addresses, cross-region reads, range overflows, and ranges crossing unreadable segments fail closed.
- Connect the XB9-124/125 dispatch integration probe to `xb9_objc_guest_memory_space_read`; the super2 descriptor now resides on the test function's stack and is read only after that exact stack range is registered.
- Add a separate Windows probe for root/dylib VM and host aliases, execute-only segment rejection, boundary-crossing rejection, explicit stack ranges, immutable sealing, application-build atomicity, overlap/overflow rejection, and real `PAGE_NOACCESS` rejection.

## Validation

The Windows 2025 workflow compiles with Clang `-Wall -Wextra -Werror`, runs the registry/dispatch integration and its stack-backed super2 test, runs the standalone guest-memory-space probe, and preserves the inherited XB9-117 gateway regression.

## Lifetime and safety contract

The memory-space table does not own or pin mapped images or stack storage. The root and dylib mappings, plus every explicitly registered host range, must remain committed, readable, and at the same addresses until all dispatch thunks using the reader have been destroyed. `VirtualQuery` verifies the current page state at registration time; it cannot prevent a caller from later freeing or changing protection on a range.

The table is read-only after sealing. It does not provide allocation, writes, page remapping, stack creation, stack growth, guard-page management, or a general Mach-O process address-space implementation. It deliberately rejects ambiguous overlapping guest ranges. It also does not decode object `isa`, register Apple runtime classes, implement `+load`, or prove execution of an Apple-built Xcode binary.

## Next boundary

The remaining gap is lifecycle integration: the runtime must own the memory-space object and keep its mapped images and registered stack intervals alive for every active dispatch thunk, then tear them down only after no guest frame can reference them. A real application stack-registration hook and reentrant dispatch lifetime management are required before this is more than a controlled integration fixture.