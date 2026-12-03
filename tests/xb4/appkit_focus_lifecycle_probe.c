#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#define MAX_CHILDREN 8

typedef struct ViewNode {
    const char *name;
    struct ViewNode *parent;
    struct ViewNode *children[MAX_CHILDREN];
    size_t child_count;
    bool hidden;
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

static bool focus_clear(FocusState *state) {
    if (state == NULL) return false;
    if (state->focused != NULL) {
        state->focused = NULL;
        state->lost_count++;
    }
    return true;
}

static bool focus_set(FocusState *state, ViewNode *candidate) {
    if (state == NULL ||
        !is_visible_attached(state->root, candidate)) return false;
    if (state->focused == candidate) return true;
    if (state->focused != NULL) state->lost_count++;
    state->focused = candidate;
    state->gained_count++;
    return true;
}

static bool set_hidden(FocusState *state, ViewNode *node, bool hidden) {
    if (state == NULL || node == NULL ||
        !is_descendant_or_self(state->root, node)) return false;
    node->hidden = hidden;
    if (hidden && state->focused != NULL &&
        is_descendant_or_self(node, state->focused))
        return focus_clear(state);
    return true;
}

static bool detach_child(FocusState *state, ViewNode *parent,
                         ViewNode *child) {
    size_t i;
    if (state == NULL || parent == NULL || child == NULL ||
        child->parent != parent) return false;
    for (i = 0; i < parent->child_count; ++i) {
        if (parent->children[i] == child) {
            size_t j;
            if (state->focused != NULL &&
                is_descendant_or_self(child, state->focused))
                (void)focus_clear(state);
            for (j = i + 1; j < parent->child_count; ++j)
                parent->children[j - 1] = parent->children[j];
            parent->children[--parent->child_count] = NULL;
            child->parent = NULL;
            return true;
        }
    }
    return false;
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
    ViewNode root = {"window", NULL, {0}, 0, false};
    ViewNode panel = {"panel", NULL, {0}, 0, false};
    ViewNode leaf = {"editor", NULL, {0}, 0, false};
    FocusState focus = {&root, NULL, 0, 0};
    bool ok = true;

    ok &= check(attach_child(&root, &panel) &&
                attach_child(&panel, &leaf),
                "constructs a nested view hierarchy");

    ok &= check(focus_set(&focus, &leaf) && focus.focused == &leaf &&
                focus.gained_count == 1 && focus.lost_count == 0,
                "assigns focus to a visible attached view");

    ok &= check(focus_set(&focus, &leaf) &&
                focus.gained_count == 1 && focus.lost_count == 0,
                "setting the existing focus does not duplicate notifications");

    ok &= check(set_hidden(&focus, &panel, true) &&
                focus.focused == NULL && focus.lost_count == 1,
                "hiding an ancestor clears descendant focus");

    ok &= check(!focus_set(&focus, &leaf) && focus.focused == NULL,
                "hidden descendants cannot receive focus");

    ok &= check(set_hidden(&focus, &panel, false) &&
                focus_set(&focus, &leaf) &&
                focus.gained_count == 2 && focus.focused == &leaf,
                "restoring visibility allows focus to be assigned again");

    ok &= check(detach_child(&focus, &panel, &leaf) &&
                focus.focused == NULL && focus.lost_count == 2 &&
                !focus_set(&focus, &leaf),
                "detaching a focused view clears focus and rejects reassignment");

    ok &= check(focus_clear(&focus) && focus.lost_count == 2,
                "clearing an already-empty focus is idempotent");

    if (!ok) return 1;
    puts("XB4_FOCUS_LIFECYCLE_PROBE_OK");
    return 0;
}
