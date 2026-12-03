#include "swift_abi_c_bridge.h"

extern int64_t xb5_swift_c_entry(int64_t value);

int64_t xb5_c_add_one(int64_t value) {
    return value + 1;
}

int64_t xb5_c_call_swift(int64_t value) {
    return xb5_swift_c_entry(value);
}
