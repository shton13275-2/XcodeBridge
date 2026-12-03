#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#define MAX_CHILDREN 8
#define MAX_DELIVERIES 16

typedef struct Rect { int x, y, width, height; } Rect;
typedef struct ViewNode {
    const char *name;
    Rect frame;
    struct ViewNode *parent;
    struct ViewNode *children[MAX_CHILDREN];
    size_t child_count;
    bool hidden, handles_pointer, handles_keyboard, handles_focus;
} ViewNode;
enum EventType {
    EVENT_MOUSE_MOVE, EVENT_MOUSE_BUTTON_DOWN, EVENT_MOUSE_BUTTON_UP,
    EVENT_KEY_DOWN, EVENT_KEY_UP, EVENT_TEXT_CODE_UNIT,
    EVENT_FOCUS_GAINED, EVENT_FOCUS_LOST
};
typedef struct InputEvent {
    enum EventType type;
    int window_x, window_y, key_code;
    unsigned int modifiers;
    unsigned short text_code_unit;
} InputEvent;
typedef struct Delivery {
    const char *view_name;
    int local_x, local_y;
    enum EventType type;
} Delivery;
typedef struct DispatchResult {
    ViewNode *hit_target;
    size_t delivery_count;
    Delivery deliveries[MAX_DELIVERIES];
    bool overflow;
} DispatchResult;

static bool contains(Rect r, int x, int y) {
    return r.width > 0 && r.height > 0 && x >= r.x && y >= r.y &&
           x < r.x + r.width && y < r.y + r.height;
}
static bool belongs_to(const ViewNode *root, const ViewNode *candidate) {
    const ViewNode *n = candidate;
    while (n) { if (n == root) return true; n = n->parent; }
    return false;
}
static bool visible_from(const ViewNode *root, const ViewNode *candidate) {
    const ViewNode *n = candidate;
    if (!belongs_to(root, candidate)) return false;
    while (n) {
        if (n->hidden) return false;
        if (n == root) return true;
        n = n->parent;
    }
    return false;
}
static bool attach(ViewNode *parent, ViewNode *child) {
    size_t i;
    if (!parent || !child || parent == child || child->parent ||
        parent->child_count >= MAX_CHILDREN || belongs_to(child, parent))
        return false;
    for (i = 0; i < parent->child_count; ++i)
        if (parent->children[i] == child) return false;
    parent->children[parent->child_count++] = child;
    child->parent = parent;
    return true;
}
static bool detach(ViewNode *parent, ViewNode *child) {
    size_t i;
    if (!parent || !child || child->parent != parent) return false;
    for (i = 0; i < parent->child_count; ++i) {
        if (parent->children[i] == child) {
            size_t j;
            for (j = i + 1; j < parent->child_count; ++j)
                parent->children[j - 1] = parent->children[j];
            parent->children[--parent->child_count] = NULL;
            child->parent = NULL;
            return true;
        }
    }
    return false;
}
static bool to_local(const ViewNode *node, int wx, int wy, int *lx, int *ly) {
    const ViewNode *n;
    int ox = 0, oy = 0;
    if (!node || !lx || !ly) return false;
    for (n = node; n; n = n->parent) {
        ox += n->frame.x;
        oy += n->frame.y;
    }
    *lx = wx - ox;
    *ly = wy - oy;
    return true;
}
static ViewNode *hit_test(ViewNode *node, int wx, int wy) {
    int lx, ly;
    size_t i;
    if (!node || node->hidden || !to_local(node, wx, wy, &lx, &ly) ||
        !contains((Rect){0, 0, node->frame.width, node->frame.height}, lx, ly))
        return NULL;
    for (i = node->child_count; i > 0; --i) {
        ViewNode *hit = hit_test(node->children[i - 1], wx, wy);
        if (hit) return hit;
    }
    return node;
}
static bool append(DispatchResult *r, ViewNode *v, const InputEvent *e) {
    Delivery *d;
    if (r->delivery_count >= MAX_DELIVERIES) { r->overflow = true; return false; }
    d = &r->deliveries[r->delivery_count++];
    d->view_name = v->name; d->type = e->type; d->local_x = 0; d->local_y = 0;
    if (e->type == EVENT_MOUSE_MOVE || e->type == EVENT_MOUSE_BUTTON_DOWN ||
        e->type == EVENT_MOUSE_BUTTON_UP)
        return to_local(v, e->window_x, e->window_y, &d->local_x, &d->local_y);
    return true;
}
static bool pointer_event(enum EventType t) {
    return t == EVENT_MOUSE_MOVE || t == EVENT_MOUSE_BUTTON_DOWN ||
           t == EVENT_MOUSE_BUTTON_UP;
}
static bool keyboard_event(enum EventType t) {
    return t == EVENT_KEY_DOWN || t == EVENT_KEY_UP || t == EVENT_TEXT_CODE_UNIT;
}
static bool dispatch(ViewNode *root, ViewNode *focused, const InputEvent *e,
                     DispatchResult *r) {
    ViewNode *target, *n;
    bool handled = false;
    if (!root || !e || !r) return false;
    memset(r, 0, sizeof(*r));
    if (pointer_event(e->type)) {
        target = hit_test(root, e->window_x, e->window_y);
        r->hit_target = target;
        if (!target) return false;
        for (n = target; n; n = n->parent) {
            if (n->handles_pointer) {
                if (!append(r, n, e)) return false;
                handled = true;
            }
            if (n == root) break;
        }
        return handled;
    }
    if (keyboard_event(e->type)) {
        if (!focused || !visible_from(root, focused)) return false;
        for (n = focused; n; n = n->parent) {
            if (n->handles_keyboard) {
                if (!append(r, n, e)) return false;
                handled = true;
            }
            if (n == root) break;
        }
        return handled;
    }
    return false;
}
static bool change_focus(ViewNode *root, ViewNode **focused, ViewNode *next,
                         DispatchResult *lost, DispatchResult *gained) {
    InputEvent e = {0};
    if (!root || !focused || !lost || !gained) return false;
    if (next && !visible_from(root, next)) return false;
    memset(lost, 0, sizeof(*lost)); memset(gained, 0, sizeof(*gained));
    if (*focused == next) return true;
    if (*focused && (*focused)->handles_focus) {
        e.type = EVENT_FOCUS_LOST;
        if (!append(lost, *focused, &e)) return false;
    }
    *focused = next;
    if (next && next->handles_focus) {
        e.type = EVENT_FOCUS_GAINED;
        if (!append(gained, next, &e)) return false;
    }
    return true;
}
static bool check(bool ok, const char *name) {
    if (!ok) { fprintf(stderr, "FAIL: %s\n", name); return false; }
    printf("PASS: %s\n", name); return true;
}
int main(void) {
    ViewNode root = {"window", {0,0,400,300}, NULL, {0}, 0, false,true,true,false};
    ViewNode panel = {"panel", {20,30,200,150}, NULL, {0}, 0, false,true,true,false};
    ViewNode button = {"button", {10,15,60,40}, NULL, {0}, 0, false,true,true,true};
    ViewNode hidden = {"hidden", {100,20,50,50}, NULL, {0}, 0, true,true,true,true};
    ViewNode detached = {"detached", {0,0,20,20}, NULL, {0}, 0, false,true,true,true};
    InputEvent mouse = {EVENT_MOUSE_BUTTON_DOWN,35,50,0,0,0};
    InputEvent key = {EVENT_KEY_DOWN,0,0,65,1,0};
    DispatchResult r, lost, gained;
    ViewNode *focused = NULL;
    bool ok = true;
    ok &= check(attach(&root,&panel) && attach(&panel,&button) &&
                attach(&panel,&hidden), "builds a nested logical view hierarchy");
    ok &= check(attach(&root,&detached) && detach(&root,&detached),
                "detaches a view before routing tests");
    ok &= check(dispatch(&root,NULL,&mouse,&r) && r.hit_target == &button &&
                r.delivery_count == 3, "pointer hit-test targets deepest view and bubbles");
    if (r.delivery_count == 3) {
        ok &= check(strcmp(r.deliveries[0].view_name,"button")==0 &&
                    strcmp(r.deliveries[1].view_name,"panel")==0 &&
                    strcmp(r.deliveries[2].view_name,"window")==0,
                    "pointer delivery order is target then ancestors");
        ok &= check(r.deliveries[0].local_x==5 && r.deliveries[0].local_y==5 &&
                    r.deliveries[1].local_x==15 && r.deliveries[1].local_y==20 &&
                    r.deliveries[2].local_x==35 && r.deliveries[2].local_y==50,
                    "pointer coordinates are converted for each recipient");
    }
    mouse.window_x=100; mouse.window_y=100;
    ok &= check(dispatch(&root,NULL,&mouse,&r) && r.hit_target==&panel,
                "pointer outside a child targets its containing view");
    mouse.window_x=125; mouse.window_y=60;
    ok &= check(dispatch(&root,NULL,&mouse,&r) && r.hit_target==&panel,
                "hidden children are excluded from hit testing");
    ok &= check(change_focus(&root,&focused,&button,&lost,&gained) &&
                focused==&button && gained.delivery_count==1 &&
                gained.deliveries[0].type==EVENT_FOCUS_GAINED,
                "visible attached view can receive focus");
    ok &= check(dispatch(&root,focused,&key,&r) && r.delivery_count==3 &&
                strcmp(r.deliveries[0].view_name,"button")==0 &&
                strcmp(r.deliveries[1].view_name,"panel")==0 &&
                strcmp(r.deliveries[2].view_name,"window")==0,
                "keyboard input bubbles from focused view through ancestors");
    ok &= check(change_focus(&root,&focused,NULL,&lost,&gained) &&
                focused==NULL && lost.delivery_count==1 &&
                lost.deliveries[0].type==EVENT_FOCUS_LOST,
                "clearing focus emits focus-lost notification");
    ok &= check(!change_focus(&root,&focused,&hidden,&lost,&gained),
                "hidden views cannot receive focus");
    ok &= check(!change_focus(&root,&focused,&detached,&lost,&gained),
                "detached views cannot receive focus");
    ok &= check(change_focus(&root,&focused,&button,&lost,&gained) &&
                change_focus(&root,&focused,&button,&lost,&gained) &&
                lost.delivery_count==0 && gained.delivery_count==0,
                "unchanged focus does not duplicate notifications");
    if (!ok) return 1;
    puts("XB4_INPUT_VIEW_DISPATCH_PROBE_OK");
    return 0;
}
