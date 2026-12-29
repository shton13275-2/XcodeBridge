/* SDK-free fixture: the only imported API is implemented by Darling's libSystem. */
extern int puts(const char *);
int main(void) {
    puts("XCODEBRIDGE_DARLING_PROBE_OK");
    return 23;
}
