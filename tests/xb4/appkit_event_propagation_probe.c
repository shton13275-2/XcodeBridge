#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#define MAX_CHILDREN 8
#define MAX_DELIVERIES 16

typedef struct Rect { int x, y, width, height; } Rect;

typedef enum EventType {
    EVENT_POINTER_DOWN,
    EVENT_POINTER_UP,
    EVENT_POINTER_MOVE,
    EVENT_KEY_DOWN,
    EVENT_KEY_UP,
    EVENT_TEXT
} EventType;

typedef enum HandlerDecision {
    HANDLER_PASS,
    HANDLER_HANDLE_CONTINUE,
    HANDLER_HANDLE_STOP
} HandlerDecision;

typedef struct ViewNode {
    const char *name;
    Rect frame;
    struct ViewNode *parent;
    struct ViewNode *children[MAX_CHILDREN];
    size_t child_count;
    bool hidden;
    HandlerDecision pointer_decision;
    HandlerDecision keyboard_decision;
} ViewNode;

typedef struct InputEvent {
    EventType type;
    int window_x;
    int window_y;
    unsigned int code;
} InputEvent;

typedef struct Delivery {
    const char *view_name;
    EventType type;
    int local_x;
    int local_y;
} Delivery;

typedef struct DispatchResult {
    ViewNode *hit_target;
    Delivery deliveries[MAX_DELIVERIES];
    size_t delivery_count;
    bool handled;
    bool propagation_stopped;
    bool overflow;
} DispatchResult;

static bool rect_contains(Rect r, int x, int y) {
    return r.width > 0 && r.height > 0 &&
           x >= r.x && y >= r.y &&
           x < r.x + r.width && y < r.y + r.height;
}

static bool is_descendant_or_self(const ViewNode *root,
                                  const ViewNode *candidate) {
    const ViewNode *node = candidate;
    while (node != NULL) {
        if (node == root) return true;
        node = node->parent;
    }
    return false;
}

static bool attach_child(ViewNode *parent, ViewNode *child) {
    size_t i;
    if (parent == NULL || child == NULL || parent == child ||
        child->parent != NULL || parent->child_count >= MAX_CHILDREN ||
        is_descendant_or_self(child, parent)) return false;
    for (i = 0; i < parent->child_count; ++i) {
        if (parent->children[i] == child) return false;
    }
    parent->children[parent->child_count++] = child;
    child->parent = parent;
    return true;
}

static bool window_to_local(const ViewNode *view, int wx, int wy,
                            int *lx, int *ly) {
    const ViewNode *node;
    int origin_x = 0;
    int origin_y = 0;
    if (view == NULL || lx == NULL || ly == NULL) return false;
    for (node = view; node != NULL; node = node->parent) {
        origin_x += node->frame.x;
        origin_y += node->frame.y;
    }
    *lx = wx - origin_x;
    *ly = wy - origin_y;
    return true;
}

static ViewNode *hit_test(ViewNode *node, int wx, int wy) {
    int lx;
    int ly;
    size_t i;
    if (node == NULL || node->hidden ||
        !window_to_local(node, wx, wy, &lx, &ly) ||
        !rect_contains((Rect){0, 0, node->frame.width, node->frame.height},
                       lx, ly)) return NULL;
    for (i = node->child_count; i > 0; --i) {
        ViewNode *hit = hit_test(node->children[i - 1], wx, wy);
        if (hit != NULL) return hit;
    }
    return node;
}

static bool is_pointer_event(EventType type) {
    return type == EVENT_POINTER_DOWN || type == EVENT_POINTER_UP ||
           type == EVENT_POINTER_MOVE;
}

static bool is_keyboard_event(EventType type) {
    return type == EVENT_KEY_DOWN || type == EVENT_KEY_UP ||
           type == EVENT_TEXT;
}

static HandlerDecision decision_for(const ViewNode *node, EventType type) {
    return is_pointer_event(type) ? node->pointer_decision
                                  : node->keyboard_decision;
}

static bool append_delivery(DispatchResult *result, ViewNode *view,
                            const InputEvent *event) {
    Delivery *delivery;
    if (result->delivery_count >= MAX_DELIVERIES) {
        result->overflow = true;
        return false;
    }
    delivery = &result->deliveries[result->delivery_count++];
    delivery->view_name = view->name;
    delivery->type = event->type;
    delivery->local_x = 0;
    delivery->local_y = 0;
    if (is_pointer_event(event->type) &&
        !window_to_local(view, event->window_x, event->window_y,
                         &delivery->local_x, &delivery->local_y)) return false;
    return true;
}

static bool dispatch_event(ViewNode *root, ViewNode *focused,
                           const InputEvent *event, DispatchResult *result) {
    ViewNode *target;
    ViewNode *current;
    if (root == NULL || event == NULL || result == NULL) return false;
    memset(result, 0, sizeof(*result));

    if (is_pointer_event(event->type)) {
        target = hit_test(root, event->window_x, event->window_y);
        result->hit_target = target;
        if (target == NULL) return false;
    } else if (is_keyboard_event(event->type)) {
        if (focused == NULL || !is_descendant_or_self(root, focused)) return false;
        target = focused;
    } else {
        return false;
    }

    for (current = target; current != NULL; current = current->parent) {
        HandlerDecision decision = decision_for(current, event->type);
        if (decision != HANDLER_PASS) {
            if (!append_delivery(result, current, event)) return false;
            result->handled = true;
        }
        if (decision == HANDLER_HANDLE_STOP) {
            result->propagation_stopped = true;
            break;
        }
        if (current == root) break;
    }
    return result->handled;
}

static bool check(bool condition, const char *description) {
    if (!condition) {
        fprintf(stderr, "FAIL: %s\n", description);
        return false;
    }
    printf("PASS: %s\n", description);
    return true;
}

int main(void) {
    ViewNode root = {"window", {0,0,300,200}, NULL, {0}, 0, false,
                     HANDLER_HANDLE_CONTINUE, HANDLER_HANDLE_STOP};
    ViewNode panel = {"panel", {20,20,180,120}, NULL, {0}, 0, false,
                      HANDLER_HANDLE_STOP, HANDLER_HANDLE_CONTINUE};
    ViewNode leaf = {"leaf", {10,10,60,40}, NULL, {0}, 0, false,
                     HANDLER_PASS, HANDLER_PASS};
    InputEvent pointer = {EVENT_POINTER_DOWN, 35, 35, 1};
    InputEvent key = {EVENT_KEY_DOWN, 0, 0, 65};
    DispatchResult result;
    bool ok = true;

    ok &= check(attach_child(&root, &panel) && attach_child(&panel, &leaf),
                "constructs a three-level logical view hierarchy");

    ok &= check(dispatch_event(&root, NULL, &pointer, &result) &&
                result.hit_target == &leaf && result.handled &&
                result.propagation_stopped && result.delivery_count == 1 &&
                strcmp(result.deliveries[0].view_name, "panel") == 0,
                "pointer handler can stop propagation before the root");

    panel.pointer_decision = HANDLER_HANDLE_CONTINUE;
    leaf.pointer_decision = HANDLER_HANDLE_CONTINUE;
    ok &= check(dispatch_event(&root, NULL, &pointer, &result) &&
                result.delivery_count == 3 && result.handled &&
                !result.propagation_stopped &&
                strcmp(result.deliveries[0].view_name, "leaf") == 0 &&
                strcmp(result.deliveries[1].view_name, "panel") == 0 &&
                strcmp(result.deliveries[2].view_name, "window") == 0,
                "continue decisions deliver in target-to-root order");

    leaf.pointer_decision = HANDLER_PASS;
    panel.pointer_decision = HANDLER_PASS;
    root.pointer_decision = HANDLER_PASS;
    ok &= check(!dispatch_event(&root, NULL, &pointer, &result) &&
                result.delivery_count == 0 && !result.handled &&
                !result.propagation_stopped,
                "pass decisions leave the event unhandled");

    panel.keyboard_decision = HANDLER_HANDLE_CONTINUE;
    root.keyboard_decision = HANDLER_HANDLE_STOP;
    ok &= check(dispatch_event(&root, &leaf, &key, &result) &&
                result.handled && result.propagation_stopped &&
                result.delivery_count == 2 &&
                strcmp(result.deliveries[0].view_name, "panel") == 0 &&
                strcmp(result.deliveries[1].view_name, "window") == 0,
                "keyboard dispatch starts at focus and stops when requested");

    leaf.hidden = true;
    ok &= check(!dispatch_event(&root, NULL, &pointer, &result) &&
                result.hit_target == &panel,
                "hidden child is excluded from pointer hit testing");

    if (!ok) return 1;
    puts("XB4_EVENT_PROPAGATION_PROBE_OK");
    return 0;
}
