/* Local framework loaded via @rpath. The fixture is ASCII, so the byte
 * position also indexes an NSString's UTF-16 code units. */
long xb16_insertion(const char *draft, const char *member, const char *expected) {
    if (!draft || !member || !expected || !*member) return -1;
    long pos = 0;
    while (draft[pos] && draft[pos] == expected[pos]) ++pos;
    if (!pos || draft[pos - 1] != '.') return -1;
    expected += pos;
    draft += pos;
    while (*member) {
        if (*expected++ != *member++) return -1;
    }
    while (*draft && *draft == *expected) {
        ++draft;
        ++expected;
    }
    return !*draft && !*expected ? pos : -1;
}
