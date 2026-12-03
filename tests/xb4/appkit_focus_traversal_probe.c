#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

#define MAX_CHILDREN 8
#define MAX_FOCUS_ORDER 8

typedef struct ViewNode {
    const char *name;
    struct ViewNode *parent;
    struct ViewNode *children[MAX_CHILDREN];
    size_t child_count;
    bool hidden;
    bool focusable;
} ViewNode;

typedef struct FocusState {
    ViewNode *root;
    ViewNode *focused;
    size_t gained_count;
    size_t lost_count;
} FocusState;

static bool is_descendant_or_self(const ViewNode *ancestor,
                                  const ViewNode *candidate) {
    const ViewNode *node = candidate;
    while (node != NULL) {
        if (node == ancestor) return true;
        node = node->parent;
    }
    return false;
}

static bool is_visible_attached(const ViewNode *root,
                                const ViewNode *candidate) {
    const ViewNode *node;
    if (root == NULL || candidate == NULL ||
        !is_descendant_or_self(root, candidate)) return false;
    for (node = candidate; node != NULL; node = node->parent) {
        if (node->hidden) return false;
        if (node == root) return true;
    }
    return false;
}

static bool attach_child(ViewNode *parent, ViewNode *child) {
    if (parent == NULL || child == NULL || parent == child ||
        child->parent != NULL || parent->child_count >= MAX_CHILDREN ||
        is_descendant_or_self(child, parent)) return false;
    parent->children[parent->child_count++] = child;
    child->parent = parent;
    return true;
}

static bool focus_set(FocusState *state, ViewNode *candidate) {
    if (state == NULL || candidate == NULL || !candidate->focusable ||
        !is_visible_attached(state->root, candidate)) return false;
    if (state->focused == candidate) return true;
    if (state->focused != NULL) state->lost_count++;
    state->focused = candidate;
    state->gained_count++;
    return true;
}

static bool focus_clear(FocusState *state) {
    if (state == NULL) return false;
    if (state->focused != NULL) {
        state->focused = NULL;
        state->lost_count++;
    }
    return true;
}

/* Traversal order is supplied explicitly by the caller; it is not inferred. */
static bool move_focus(FocusState *state, ViewNode *const *order,
                       size_t count, bool forward) {
    size_t current_index = count;
    size_t start;
    size_t offset;
    size_t i;
    if (state == NULL || (count > 0 && order == NULL) ||
        count > MAX_FOCUS_ORDER) return false;
    for (i = 0; i < count; ++i) {
        if (order[i] == state->focused) {
            current_index = i;
            break;
        }
    }
    if (count == 0) return focus_clear(state);
    if (current_index == count)
        start = forward ? 0 : count - 1;
    else if (forward)
        start = (current_index + 1) % count;
    else
        start = (current_index + count - 1) % count;

    for (offset = 0; offset < count; ++offset) {
        size_t index = forward ? (start + offset) % count
                               : (start + count - offset) % count;
        ViewNode *candidate = order[index];
        if (candidate != NULL && candidate->focusable &&
            is_visible_attached(state->root, candidate))
            return focus_set(state, candidate);
    }
    return focus_clear(state);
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
    ViewNode root = {"window", NULL, {0}, 0, false, false};
    ViewNode first = {"first", NULL, {0}, 0, false, true};
    ViewNode hidden = {"hidden", NULL, {0}, 0, true, true};
    ViewNode last = {"last", NULL, {0}, 0, false, true};
    ViewNode *order[MAX_FOCUS_ORDER] = {&first, &hidden, &last};
    FocusState state = {&root, NULL, 0, 0};
    bool ok = true;

    ok &= check(attach_child(&root, &first) &&
                attach_child(&root, &hidden) &&
                attach_child(&root, &last),
                "constructs an explicit three-item focus order");

    ok &= check(move_focus(&state, order, 3, true) &&
                state.focused == &first,
                "forward traversal selects the first eligible view");

    ok &= check(move_focus(&state, order, 3, true) &&
                state.focused == &last,
                "forward traversal skips hidden views");

    ok &= check(move_focus(&state, order, 3, true) &&
                state.focused == &first,
                "forward traversal wraps at the end");

    ok &= check(move_focus(&state, order, 3, false) &&
                state.focused == &last,
                "reverse traversal wraps at the beginning");

    last.focusable = false;
    ok &= check(move_focus(&state, order, 3, true) &&
                state.focused == &first,
                "traversal skips views that are not focusable");

    first.focusable = false;
    ok &= check(move_focus(&state, order, 3, true) &&
                state.focused == NULL,
                "traversal clears focus when no eligible view exists");

    ok &= check(move_focus(&state, NULL, 0, true) &&
                state.focused == NULL,
                "empty traversal order is handled safely");

    if (!ok) return 1;
    puts("XB4_FOCUS_TRAVERSAL_PROBE_OK");
    return 0;
}
