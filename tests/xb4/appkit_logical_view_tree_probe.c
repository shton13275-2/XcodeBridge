#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#define MAX_CHILDREN 8

typedef struct Rect {
    int x;
    int y;
    int width;
    int height;
} Rect;

typedef struct ViewNode {
    const char *name;
    Rect frame;
    struct ViewNode *parent;
    struct ViewNode *children[MAX_CHILDREN];
    size_t child_count;
    bool hidden;
    bool clips_to_bounds;
    bool dirty;
    Rect dirty_rect;
} ViewNode;

static bool rect_is_valid(Rect rect) {
    return rect.width > 0 && rect.height > 0;
}

static bool rect_contains(Rect rect, int x, int y) {
    return rect_is_valid(rect) && x >= rect.x && y >= rect.y &&
           x < rect.x + rect.width && y < rect.y + rect.height;
}

static Rect rect_intersection(Rect a, Rect b) {
    const int left = a.x > b.x ? a.x : b.x;
    const int top = a.y > b.y ? a.y : b.y;
    const int right_a = a.x + a.width;
    const int right_b = b.x + b.width;
    const int bottom_a = a.y + a.height;
    const int bottom_b = b.y + b.height;
    const int right = right_a < right_b ? right_a : right_b;
    const int bottom = bottom_a < bottom_b ? bottom_a : bottom_b;
    Rect result = {left, top, right - left, bottom - top};
    if (!rect_is_valid(result)) {
        Rect empty = {0, 0, 0, 0};
        return empty;
    }
    return result;
}

static Rect rect_union(Rect a, Rect b) {
    if (!rect_is_valid(a)) return b;
    if (!rect_is_valid(b)) return a;
    const int left = a.x < b.x ? a.x : b.x;
    const int top = a.y < b.y ? a.y : b.y;
    const int right_a = a.x + a.width;
    const int right_b = b.x + b.width;
    const int bottom_a = a.y + a.height;
    const int bottom_b = b.y + b.height;
    const int right = right_a > right_b ? right_a : right_b;
    const int bottom = bottom_a > bottom_b ? bottom_a : bottom_b;
    Rect result = {left, top, right - left, bottom - top};
    return result;
}

static bool rect_equal(Rect a, Rect b) {
    return a.x == b.x && a.y == b.y &&
           a.width == b.width && a.height == b.height;
}

static Rect node_bounds(const ViewNode *node) {
    Rect bounds = {0, 0, node->frame.width, node->frame.height};
    return bounds;
}

static bool is_ancestor_of(const ViewNode *candidate,
                           const ViewNode *node) {
    const ViewNode *current = node;
    while (current != NULL) {
        if (current == candidate) return true;
        current = current->parent;
    }
    return false;
}

static bool attach_child(ViewNode *parent, ViewNode *child) {
    size_t i;
    if (parent == NULL || child == NULL || parent == child ||
        child->parent != NULL || parent->child_count >= MAX_CHILDREN ||
        is_ancestor_of(child, parent)) {
        return false;
    }
    for (i = 0; i < parent->child_count; ++i) {
        if (parent->children[i] == child) return false;
    }
    parent->children[parent->child_count++] = child;
    child->parent = parent;
    return true;
}

static bool detach_child(ViewNode *parent, ViewNode *child) {
    size_t i;
    if (parent == NULL || child == NULL || child->parent != parent) {
        return false;
    }
    for (i = 0; i < parent->child_count; ++i) {
        if (parent->children[i] == child) {
            size_t j;
            for (j = i + 1; j < parent->child_count; ++j) {
                parent->children[j - 1] = parent->children[j];
            }
            parent->children[--parent->child_count] = NULL;
            child->parent = NULL;
            return true;
        }
    }
    return false;
}

static bool local_to_window(const ViewNode *node, int local_x, int local_y,
                            int *window_x, int *window_y) {
    const ViewNode *current;
    int x = local_x;
    int y = local_y;
    if (node == NULL || window_x == NULL || window_y == NULL) return false;
    current = node;
    while (current != NULL) {
        x += current->frame.x;
        y += current->frame.y;
        current = current->parent;
    }
    *window_x = x;
    *window_y = y;
    return true;
}

static bool window_to_local(const ViewNode *node, int window_x, int window_y,
                            int *local_x, int *local_y) {
    int origin_x;
    int origin_y;
    if (node == NULL || local_x == NULL || local_y == NULL ||
        !local_to_window(node, 0, 0, &origin_x, &origin_y)) {
        return false;
    }
    *local_x = window_x - origin_x;
    *local_y = window_y - origin_y;
    return true;
}

static ViewNode *hit_test_recursive(ViewNode *node,
                                    int window_x, int window_y) {
    int local_x;
    int local_y;
    size_t i;
    if (node == NULL || node->hidden ||
        !window_to_local(node, window_x, window_y, &local_x, &local_y) ||
        !rect_contains(node_bounds(node), local_x, local_y)) {
        return NULL;
    }

    for (i = node->child_count; i > 0; --i) {
        ViewNode *hit = hit_test_recursive(node->children[i - 1],
                                           window_x, window_y);
        if (hit != NULL) return hit;
    }
    return node;
}

static bool invalidate_rect(ViewNode *node, Rect local_dirty) {
    ViewNode *current;
    Rect dirty;
    if (node == NULL || !rect_is_valid(local_dirty)) return false;
    dirty = rect_intersection(local_dirty, node_bounds(node));
    if (!rect_is_valid(dirty)) return false;

    current = node;
    while (current != NULL) {
        current->dirty_rect = current->dirty
            ? rect_union(current->dirty_rect, dirty) : dirty;
        current->dirty = true;

        if (current->parent != NULL) {
            dirty.x += current->frame.x;
            dirty.y += current->frame.y;
            dirty = rect_intersection(dirty,
                                      node_bounds(current->parent));
            if (!rect_is_valid(dirty)) return true;
        }
        current = current->parent;
    }
    return true;
}

static bool check(bool condition, const char *message) {
    if (!condition) {
        fprintf(stderr, "FAIL: %s\n", message);
        return false;
    }
    printf("PASS: %s\n", message);
    return true;
}

int main(void) {
    ViewNode window = {
        "window", {0, 0, 500, 400}, NULL, {0}, 0, false, true, false, {0}
    };
    ViewNode panel = {
        "panel", {20, 30, 200, 150}, NULL, {0}, 0, false, true, false, {0}
    };
    ViewNode back = {
        "back", {10, 10, 70, 60}, NULL, {0}, 0, false, true, false, {0}
    };
    ViewNode front = {
        "front", {30, 20, 80, 70}, NULL, {0}, 0, false, true, false, {0}
    };
    ViewNode overflow = {
        "overflow", {170, 100, 70, 60}, NULL, {0}, 0, false, true, false, {0}
    };
    bool ok = true;
    int x;
    int y;
    int local_x;
    int local_y;
    Rect expected;

    ok &= check(attach_child(&window, &panel),
                "root accepts a logical child");
    ok &= check(attach_child(&panel, &back) &&
                attach_child(&panel, &front) &&
                attach_child(&panel, &overflow),
                "parent accepts multiple logical children in insertion order");
    ok &= check(!attach_child(&front, &window),
                "attachment rejects a cycle");
    ok &= check(!attach_child(&window, &panel),
                "attachment rejects a child that already has a parent");

    ok &= check(local_to_window(&front, 7, 9, &x, &y) &&
                x == 57 && y == 59,
                "nested local-to-window conversion sums ancestor offsets");
    ok &= check(window_to_local(&front, 57, 59, &local_x, &local_y) &&
                local_x == 7 && local_y == 9,
                "window-to-local conversion reverses the nested offset");

    ok &= check(hit_test_recursive(&window, 55, 55) == &front,
                "hit testing selects the last-added overlapping sibling");
    ok &= check(hit_test_recursive(&window, 35, 45) == &back,
                "hit testing reaches the lower sibling outside the overlap");

    ok &= check(hit_test_recursive(&window, 230, 150) == &window,
                "parent clipping prevents hits in a child outside parent bounds");

    expected = (Rect){35, 26, 10, 12};
    ok &= check(invalidate_rect(&front, (Rect){5, 6, 10, 12}) &&
                front.dirty && rect_equal(front.dirty_rect,
                                          (Rect){5, 6, 10, 12}) &&
                panel.dirty && rect_equal(panel.dirty_rect, expected) &&
                window.dirty &&
                rect_equal(window.dirty_rect, (Rect){55, 56, 10, 12}),
                "invalidation propagates translated dirty rectangles to ancestors");

    ok &= check(invalidate_rect(&front, (Rect){20, 10, 10, 10}) &&
                rect_equal(front.dirty_rect, (Rect){5, 6, 25, 14}),
                "repeated invalidation unions dirty rectangles in local coordinates");

    ok &= check(detach_child(&panel, &front) && front.parent == NULL &&
                panel.child_count == 2,
                "removal detaches a child and updates the parent list");
    ok &= check(hit_test_recursive(&window, 55, 55) == &back,
                "detached node is no longer part of hit testing");
    ok &= check(!detach_child(&panel, &front),
                "removal rejects a node that is no longer a child");

    if (!ok) return 1;
    puts("XB4_LOGICAL_VIEW_TREE_PROBE_OK");
    return 0;
}
