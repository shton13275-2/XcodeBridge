#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#define MAX_CHILDREN 8

typedef struct View {
    const char *name;
    struct View *parent;
    struct View *children[MAX_CHILDREN];
    size_t child_count;
    bool hidden;
    bool focusable;
    unsigned key_events;
    unsigned captured_pointer_events;
} View;

typedef struct Host {
    View *root;
    View *focused;
    View *pointer_capture;
} Host;

static bool check(bool condition, const char *message) {
    if (!condition) {
        fprintf(stderr, "FAIL: %s\n", message);
        return false;
    }
    printf("PASS: %s\n", message);
    return true;
}

static bool is_descendant_or_self(const View *ancestor, const View *node) {
    const View *current;
    for (current = node; current != NULL; current = current->parent)
        if (current == ancestor) return true;
    return false;
}

static bool is_attached_to_root(const Host *host, const View *node) {
    const View *current;
    if (host == NULL || host->root == NULL || node == NULL) return false;
    for (current = node; current != NULL; current = current->parent)
        if (current == host->root) return true;
    return false;
}

static bool is_effectively_visible(const View *node) {
    const View *current;
    for (current = node; current != NULL; current = current->parent)
        if (current->hidden) return false;
    return node != NULL;
}

static void clear_references_in_subtree(Host *host, View *subtree) {
    if (host == NULL || subtree == NULL) return;
    if (is_descendant_or_self(subtree, host->focused))
        host->focused = NULL;
    if (is_descendant_or_self(subtree, host->pointer_capture))
        host->pointer_capture = NULL;
}

static bool attach_child(View *parent, View *child) {
    size_t i;
    const View *current;
    if (parent == NULL || child == NULL || parent == child ||
        child->parent != NULL || parent->child_count >= MAX_CHILDREN)
        return false;
    for (current = parent; current != NULL; current = current->parent)
        if (current == child) return false;
    for (i = 0; i < parent->child_count; ++i)
        if (parent->children[i] == child) return false;
    parent->children[parent->child_count++] = child;
    child->parent = parent;
    return true;
}

static bool detach_child(Host *host, View *parent, View *child) {
    size_t i;
    if (host == NULL || parent == NULL || child == NULL) return false;
    for (i = 0; i < parent->child_count; ++i) {
        if (parent->children[i] == child) {
            size_t j;
            clear_references_in_subtree(host, child);
            for (j = i + 1; j < parent->child_count; ++j)
                parent->children[j - 1] = parent->children[j];
            parent->children[--parent->child_count] = NULL;
            child->parent = NULL;
            return true;
        }
    }
    return false;
}

static bool set_hidden(Host *host, View *view, bool hidden) {
    if (host == NULL || view == NULL ||
        !is_attached_to_root(host, view)) return false;
    if (view->hidden == hidden) return true;
    view->hidden = hidden;
    if (hidden) clear_references_in_subtree(host, view);
    return true;
}

static bool set_focus(Host *host, View *view) {
    if (host == NULL) return false;
    if (view != NULL &&
        (!view->focusable || !is_attached_to_root(host, view) ||
         !is_effectively_visible(view))) return false;
    host->focused = view;
    return true;
}

static bool set_pointer_capture(Host *host, View *view) {
    if (host == NULL) return false;
    if (view != NULL &&
        (!is_attached_to_root(host, view) ||
         !is_effectively_visible(view))) return false;
    host->pointer_capture = view;
    return true;
}

static bool dispatch_key(Host *host) {
    View *target;
    if (host == NULL) return false;
    target = host->focused;
    if (target == NULL || !is_attached_to_root(host, target) ||
        !is_effectively_visible(target) || !target->focusable) return false;
    ++target->key_events;
    return true;
}

static bool dispatch_captured_pointer(Host *host) {
    View *target;
    if (host == NULL) return false;
    target = host->pointer_capture;
    if (target == NULL || !is_attached_to_root(host, target) ||
        !is_effectively_visible(target)) return false;
    ++target->captured_pointer_events;
    return true;
}

int main(void) {
    View root, panel, button;
    Host host;
    bool ok = true;

    memset(&root, 0, sizeof(root));
    memset(&panel, 0, sizeof(panel));
    memset(&button, 0, sizeof(button));
    memset(&host, 0, sizeof(host));
    root.name = "root";
    panel.name = "panel";
    button.name = "button";
    button.focusable = true;
    host.root = &root;

    ok &= check(attach_child(&root, &panel) &&
                attach_child(&panel, &button),
                "constructs an attached root/panel/button tree");
    ok &= check(set_focus(&host, &button) &&
                set_pointer_capture(&host, &button),
                "attached visible button accepts focus and pointer capture");
    ok &= check(dispatch_key(&host) &&
                dispatch_captured_pointer(&host) &&
                button.key_events == 1 &&
                button.captured_pointer_events == 1,
                "focused and captured button receives its input");

    ok &= check(set_hidden(&host, &panel, true) &&
                host.focused == NULL && host.pointer_capture == NULL,
                "hiding an ancestor clears descendant focus and pointer capture");
    ok &= check(!dispatch_key(&host) && !dispatch_captured_pointer(&host) &&
                button.key_events == 1 &&
                button.captured_pointer_events == 1,
                "hidden subtree receives no stale keyboard or captured-pointer input");
    ok &= check(!set_focus(&host, &button) &&
                !set_pointer_capture(&host, &button),
                "hidden descendant cannot reacquire focus or pointer capture");

    ok &= check(set_hidden(&host, &panel, false) &&
                set_focus(&host, &button) &&
                set_pointer_capture(&host, &button),
                "showing the ancestor allows explicit focus and capture again");
    ok &= check(set_hidden(&host, &button, true) &&
                host.focused == NULL && host.pointer_capture == NULL,
                "hiding the target clears its own focus and pointer capture");
    ok &= check(!dispatch_key(&host) && !dispatch_captured_pointer(&host),
                "hidden target receives no input after its state changes");

    ok &= check(set_hidden(&host, &button, false) &&
                set_focus(&host, &button) &&
                set_pointer_capture(&host, &button),
                "visible target can reacquire focus and capture");
    ok &= check(detach_child(&host, &panel, &button) &&
                host.focused == NULL && host.pointer_capture == NULL &&
                !is_attached_to_root(&host, &button),
                "detaching a focused/captured child clears host references");
    ok &= check(!dispatch_key(&host) && !dispatch_captured_pointer(&host) &&
                button.key_events == 1 &&
                button.captured_pointer_events == 1,
                "detached child receives no stale input");

    ok &= check(attach_child(&panel, &button) &&
                set_focus(&host, &button) &&
                set_pointer_capture(&host, &button),
                "reattached child can explicitly reacquire focus and capture");
    ok &= check(detach_child(&host, &root, &panel) &&
                host.focused == NULL && host.pointer_capture == NULL &&
                !is_attached_to_root(&host, &button),
                "detaching an ancestor clears references to nested descendants");
    ok &= check(!dispatch_key(&host) && !dispatch_captured_pointer(&host),
                "detached ancestor subtree receives no stale input");

    ok &= check(attach_child(&root, &panel) &&
                is_attached_to_root(&host, &button),
                "reattaching the ancestor restores tree membership only");
    ok &= check(host.focused == NULL && host.pointer_capture == NULL &&
                !dispatch_key(&host) && !dispatch_captured_pointer(&host),
                "reattachment does not silently restore stale focus or capture");

    if (!ok) return 1;
    puts("XB8_FOCUS_CAPTURE_LIFECYCLE_OK");
    return 0;
}
