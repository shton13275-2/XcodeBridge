#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#define MAX_EVENTS 32

enum EventType {
    EVENT_MOUSE_MOVE,
    EVENT_MOUSE_BUTTON_DOWN,
    EVENT_MOUSE_BUTTON_UP,
    EVENT_KEY_DOWN,
    EVENT_KEY_UP,
    EVENT_TEXT_CODE_UNIT,
    EVENT_FOCUS_GAINED,
    EVENT_FOCUS_LOST
};

enum ModifierMask {
    MODIFIER_SHIFT = 1u << 0,
    MODIFIER_CONTROL = 1u << 1,
    MODIFIER_ALT = 1u << 2
};

enum MouseButton {
    MOUSE_BUTTON_NONE,
    MOUSE_BUTTON_LEFT,
    MOUSE_BUTTON_RIGHT,
    MOUSE_BUTTON_MIDDLE
};

typedef struct NormalizedEvent {
    enum EventType type;
    UINT raw_message;
    int x;
    int y;
    UINT key_code;
    UINT scan_code;
    UINT repeat_count;
    bool extended_key;
    bool was_down;
    bool transition_up;
    WCHAR text_code_unit;
    unsigned int modifiers;
    enum MouseButton button;
} NormalizedEvent;

typedef struct EventLog {
    NormalizedEvent events[MAX_EVENTS];
    size_t count;
    unsigned int modifiers;
    bool overflow;
} EventLog;

static EventLog g_log;

static bool append_event(NormalizedEvent event) {
    if (g_log.count >= MAX_EVENTS) {
        g_log.overflow = true;
        return false;
    }
    g_log.events[g_log.count++] = event;
    return true;
}

static void update_modifier(UINT key_code, bool is_down) {
    unsigned int bit = 0;
    if (key_code == VK_SHIFT) bit = MODIFIER_SHIFT;
    if (key_code == VK_CONTROL) bit = MODIFIER_CONTROL;
    if (key_code == VK_MENU) bit = MODIFIER_ALT;
    if (bit == 0) return;
    if (is_down) {
        g_log.modifiers |= bit;
    } else {
        g_log.modifiers &= ~bit;
    }
}

static unsigned int mouse_modifiers(WPARAM wparam) {
    unsigned int result = 0;
    if ((wparam & MK_SHIFT) != 0) result |= MODIFIER_SHIFT;
    if ((wparam & MK_CONTROL) != 0) result |= MODIFIER_CONTROL;
    return result;
}

static bool normalize_message(UINT message, WPARAM wparam, LPARAM lparam) {
    NormalizedEvent event;
    DWORD key_bits;
    memset(&event, 0, sizeof(event));
    event.raw_message = message;

    switch (message) {
    case WM_MOUSEMOVE:
        event.type = EVENT_MOUSE_MOVE;
        event.x = (int)(SHORT)LOWORD(lparam);
        event.y = (int)(SHORT)HIWORD(lparam);
        event.modifiers = mouse_modifiers(wparam);
        return append_event(event);

    case WM_LBUTTONDOWN:
    case WM_RBUTTONDOWN:
    case WM_MBUTTONDOWN:
        event.type = EVENT_MOUSE_BUTTON_DOWN;
        event.button = message == WM_LBUTTONDOWN ? MOUSE_BUTTON_LEFT :
                       message == WM_RBUTTONDOWN ? MOUSE_BUTTON_RIGHT :
                                                   MOUSE_BUTTON_MIDDLE;
        event.x = (int)(SHORT)LOWORD(lparam);
        event.y = (int)(SHORT)HIWORD(lparam);
        event.modifiers = mouse_modifiers(wparam);
        return append_event(event);

    case WM_LBUTTONUP:
    case WM_RBUTTONUP:
    case WM_MBUTTONUP:
        event.type = EVENT_MOUSE_BUTTON_UP;
        event.button = message == WM_LBUTTONUP ? MOUSE_BUTTON_LEFT :
                       message == WM_RBUTTONUP ? MOUSE_BUTTON_RIGHT :
                                                 MOUSE_BUTTON_MIDDLE;
        event.x = (int)(SHORT)LOWORD(lparam);
        event.y = (int)(SHORT)HIWORD(lparam);
        event.modifiers = mouse_modifiers(wparam);
        return append_event(event);

    case WM_KEYDOWN:
    case WM_SYSKEYDOWN:
    case WM_KEYUP:
    case WM_SYSKEYUP:
        key_bits = (DWORD)(ULONG_PTR)lparam;
        event.type = (message == WM_KEYDOWN || message == WM_SYSKEYDOWN)
                         ? EVENT_KEY_DOWN : EVENT_KEY_UP;
        event.key_code = (UINT)wparam;
        event.repeat_count = (UINT)(key_bits & 0xffffu);
        event.scan_code = (UINT)((key_bits >> 16) & 0xffu);
        event.extended_key = (key_bits & (1u << 24)) != 0;
        event.was_down = (key_bits & (1u << 30)) != 0;
        event.transition_up = (key_bits & (1u << 31)) != 0;
        update_modifier(event.key_code, event.type == EVENT_KEY_DOWN);
        event.modifiers = g_log.modifiers;
        return append_event(event);

    case WM_CHAR:
    case WM_SYSCHAR:
        event.type = EVENT_TEXT_CODE_UNIT;
        event.text_code_unit = (WCHAR)wparam;
        event.repeat_count = (UINT)((ULONG_PTR)lparam & 0xffffu);
        event.modifiers = g_log.modifiers;
        return append_event(event);

    case WM_SETFOCUS:
        event.type = EVENT_FOCUS_GAINED;
        event.modifiers = g_log.modifiers;
        return append_event(event);

    case WM_KILLFOCUS:
        event.type = EVENT_FOCUS_LOST;
        event.modifiers = g_log.modifiers;
        return append_event(event);

    default:
        return false;
    }
}

static LRESULT CALLBACK probe_window_proc(HWND hwnd, UINT message,
                                          WPARAM wparam, LPARAM lparam) {
    (void)normalize_message(message, wparam, lparam);
    return DefWindowProcW(hwnd, message, wparam, lparam);
}

static bool check(bool condition, const char *description) {
    if (!condition) {
        fprintf(stderr, "FAIL: %s\n", description);
        return false;
    }
    printf("PASS: %s\n", description);
    return true;
}

static LPARAM make_key_lparam(UINT repeat, UINT scan, bool extended,
                              bool was_down, bool transition_up) {
    DWORD bits = (repeat & 0xffffu) | ((scan & 0xffu) << 16);
    if (extended) bits |= 1u << 24;
    if (was_down) bits |= 1u << 30;
    if (transition_up) bits |= 1u << 31;
    return (LPARAM)(ULONG_PTR)bits;
}

static LPARAM make_point_lparam(SHORT x, SHORT y) {
    DWORD bits = (DWORD)(WORD)x | ((DWORD)(WORD)y << 16);
    return (LPARAM)(ULONG_PTR)bits;
}

int main(void) {
    const wchar_t *class_name = L"XcodeBridgeInputNormalizationProbe";
    HINSTANCE instance = GetModuleHandleW(NULL);
    WNDCLASSW window_class;
    HWND hwnd;
    bool ok = true;
    const NormalizedEvent *event;

    memset(&g_log, 0, sizeof(g_log));
    memset(&window_class, 0, sizeof(window_class));
    window_class.lpfnWndProc = probe_window_proc;
    window_class.hInstance = instance;
    window_class.lpszClassName = class_name;

    if (RegisterClassW(&window_class) == 0) {
        fprintf(stderr, "RegisterClassW failed: %lu\n", (unsigned long)GetLastError());
        return 1;
    }

    hwnd = CreateWindowExW(0, class_name, L"Input probe", WS_OVERLAPPED,
                           0, 0, 100, 100, NULL, NULL, instance, NULL);
    if (hwnd == NULL) {
        fprintf(stderr, "CreateWindowExW failed: %lu\n", (unsigned long)GetLastError());
        (void)UnregisterClassW(class_name, instance);
        return 1;
    }

    (void)SendMessageW(hwnd, WM_SETFOCUS, 0, 0);
    (void)SendMessageW(hwnd, WM_MOUSEMOVE,
                       (WPARAM)(MK_SHIFT | MK_CONTROL),
                       make_point_lparam((SHORT)-12, (SHORT)34));
    (void)SendMessageW(hwnd, WM_LBUTTONDOWN, (WPARAM)MK_SHIFT,
                       make_point_lparam((SHORT)20, (SHORT)30));
    (void)SendMessageW(hwnd, WM_LBUTTONUP, 0,
                       make_point_lparam((SHORT)20, (SHORT)30));
    (void)SendMessageW(hwnd, WM_KEYDOWN, (WPARAM)VK_SHIFT,
                       make_key_lparam(1, 0x2a, false, false, false));
    (void)SendMessageW(hwnd, WM_KEYDOWN, (WPARAM)'A',
                       make_key_lparam(1, 0x1e, false, false, false));
    (void)SendMessageW(hwnd, WM_KEYDOWN, (WPARAM)'A',
                       make_key_lparam(2, 0x1e, false, true, false));
    (void)SendMessageW(hwnd, WM_CHAR, (WPARAM)0x0041,
                       make_key_lparam(1, 0, false, false, false));
    (void)SendMessageW(hwnd, WM_KEYUP, (WPARAM)'A',
                       make_key_lparam(1, 0x1e, false, true, true));
    (void)SendMessageW(hwnd, WM_KEYUP, (WPARAM)VK_SHIFT,
                       make_key_lparam(1, 0x2a, false, true, true));
    (void)SendMessageW(hwnd, WM_KILLFOCUS, 0, 0);

    ok &= check(!g_log.overflow, "event log remains within its fixed capacity");
    ok &= check(g_log.count == 11, "all 11 deterministic input messages were normalized");

    if (g_log.count >= 11) {
        event = &g_log.events[0];
        ok &= check(event->type == EVENT_FOCUS_GAINED,
                    "focus gain is recorded in message order");

        event = &g_log.events[1];
        ok &= check(event->type == EVENT_MOUSE_MOVE &&
                    event->x == -12 && event->y == 34 &&
                    event->modifiers == (MODIFIER_SHIFT | MODIFIER_CONTROL),
                    "mouse coordinates remain signed and mouse modifiers are normalized");

        event = &g_log.events[2];
        ok &= check(event->type == EVENT_MOUSE_BUTTON_DOWN &&
                    event->button == MOUSE_BUTTON_LEFT &&
                    event->x == 20 && event->y == 30 &&
                    event->modifiers == MODIFIER_SHIFT,
                    "left-button down captures button, position, and modifiers");

        event = &g_log.events[3];
        ok &= check(event->type == EVENT_MOUSE_BUTTON_UP &&
                    event->button == MOUSE_BUTTON_LEFT,
                    "left-button up is distinct from button down");

        event = &g_log.events[4];
        ok &= check(event->type == EVENT_KEY_DOWN &&
                    event->key_code == VK_SHIFT &&
                    (event->modifiers & MODIFIER_SHIFT) != 0,
                    "modifier key-down updates the internal modifier snapshot");

        event = &g_log.events[5];
        ok &= check(event->type == EVENT_KEY_DOWN &&
                    event->key_code == 'A' &&
                    event->scan_code == 0x1e &&
                    event->repeat_count == 1 &&
                    !event->was_down &&
                    (event->modifiers & MODIFIER_SHIFT) != 0,
                    "key-down preserves virtual key, scan code, repeat, and modifier state");

        event = &g_log.events[6];
        ok &= check(event->type == EVENT_KEY_DOWN &&
                    event->key_code == 'A' &&
                    event->repeat_count == 2 && event->was_down,
                    "repeated key-down preserves repeat count and previous-state bit");

        event = &g_log.events[7];
        ok &= check(event->type == EVENT_TEXT_CODE_UNIT &&
                    event->text_code_unit == (WCHAR)0x0041,
                    "WM_CHAR is represented as a UTF-16 code unit");

        event = &g_log.events[8];
        ok &= check(event->type == EVENT_KEY_UP &&
                    event->key_code == 'A' &&
                    event->transition_up && event->was_down,
                    "key-up preserves transition and previous-state flags");

        event = &g_log.events[9];
        ok &= check(event->type == EVENT_KEY_UP &&
                    event->key_code == VK_SHIFT &&
                    (event->modifiers & MODIFIER_SHIFT) == 0,
                    "modifier key-up clears the internal modifier snapshot");

        event = &g_log.events[10];
        ok &= check(event->type == EVENT_FOCUS_LOST,
                    "focus loss is recorded after the preceding input events");
    }

    (void)DestroyWindow(hwnd);
    (void)UnregisterClassW(class_name, instance);

    if (!ok) return 1;
    puts("XB4_INPUT_NORMALIZATION_PROBE_OK");
    return 0;
}
