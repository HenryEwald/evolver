/* Stand-in for evolver-gui.exe in regressions-fixtures.ps1 (review R1).
 * It reads "--verify-<route> DIR" and writes the checks.txt shape that the
 * route name asks for, then exits as that shape requires. It never starts an
 * engine or a window. Build: gcc -O1 -o evolver-gui.exe fake-route.c */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

static void write_lines(const char *dir, const char *text)
{
    char path[1024];
    FILE *f;
    snprintf(path, sizeof path, "%s/checks.txt", dir);
    f = fopen(path, "w");
    if (!f) exit(3);
    fputs(text, f);
    fclose(f);
}

int main(int argc, char **argv)
{
    const char *route = NULL, *dir = NULL;
    char marker[1024];
    int i;
    for (i = 1; i + 1 < argc; i++)
        if (strncmp(argv[i], "--verify-", 9) == 0) { route = argv[i] + 9; dir = argv[i + 1]; break; }
    if (!route) return 2;
    if (!strcmp(route, "fx-pass")) { write_lines(dir, "PASS a\nPASS b\nROUTE-EXIT 0\n"); return 0; }
    /* Review R1: changes the engine it was given, as a rebuild during a run would. */
    if (!strcmp(route, "fx-change-engine")) {
        FILE *e = NULL;
        for (i = 1; i + 1 < argc; i++)
            if (!strcmp(argv[i], "--engine")) { e = fopen(argv[i + 1], "ab"); break; }
        if (!e) return 4;
        fputs("rebuilt", e);
        fclose(e);
        write_lines(dir, "PASS a\nROUTE-EXIT 0\n");
        return 0;
    }
    /* FIX-312: changes the unit executable beside the GUI, which no route is given. */
    if (!strcmp(route, "fx-change-unit")) {
        char path[1024];
        char *slash;
        FILE *u;
        GetModuleFileNameA(NULL, path, sizeof path);
        slash = strrchr(path, '\\');
        if (!slash || slash - path > 900) return 4;
        strcpy(slash + 1, "evolver-gui-unit.exe");
        u = fopen(path, "ab");
        if (!u) return 4;
        fputs("rebuilt", u);
        fclose(u);
        write_lines(dir, "PASS a\nROUTE-EXIT 0\n");
        return 0;
    }
    /* Review R1: a child that reports it resolved another engine. */
    if (!strcmp(route, "fx-other-engine")) {
        char path[1024];
        FILE *t;
        snprintf(path, sizeof path, "%s/resolved-tools.txt", dir);
        t = fopen(path, "w");
        if (!t) return 3;
        fputs("engine 0000000000000000000000000000000000000000000000000000000000000000 C:\\elsewhere\\evolver-engine.exe\n", t);
        fclose(t);
        write_lines(dir, "PASS a\nROUTE-EXIT 0\n");
        return 0;
    }
    if (!strcmp(route, "fx-missing")) return 0;
    if (!strcmp(route, "fx-empty")) { write_lines(dir, ""); return 0; }
    if (!strcmp(route, "fx-notes")) { write_lines(dir, "note only\nchecks 0\nROUTE-EXIT 0\n"); return 0; }
    if (!strcmp(route, "fx-partial")) { write_lines(dir, "PASS a\n"); return 0; }
    if (!strcmp(route, "fx-fail")) { write_lines(dir, "PASS a\nFAIL b\nROUTE-EXIT 1\n"); return 1; }
    if (!strcmp(route, "fx-verdict-fail")) { write_lines(dir, "PASS a\nRESULT FAIL\nROUTE-EXIT 0\n"); return 0; }
    if (!strcmp(route, "fx-two-exits")) { write_lines(dir, "PASS a\nROUTE-EXIT 0\nROUTE-EXIT 0\n"); return 0; }
    if (!strcmp(route, "fx-timeout")) { write_lines(dir, "PASS a\n"); Sleep(60000); return 0; }
    /* 0xC0000005 after the terminal line: a crash during window teardown. */
    if (!strcmp(route, "fx-crash-after-pass")) { write_lines(dir, "PASS a\nRESULT PASS\nROUTE-EXIT 0\n"); return (int)0xC0000005; }
    if (!strcmp(route, "fx-crash")) { write_lines(dir, "PASS a\n"); return (int)0xC0000005; }
    /* Fails on its first run and passes on every later one. */
    if (!strcmp(route, "fx-flaky") || !strcmp(route, "fx-flaky-no-retry")) {
        FILE *m;
        /* Keyed by route beside the directory: a retry runs in a new one. */
        const char *slash = strrchr(dir, '\\'), *fwd = strrchr(dir, '/');
        int len = (int)((fwd > slash ? fwd : slash) ? (fwd > slash ? fwd : slash) - dir : 0);
        snprintf(marker, sizeof marker, "%.*s/%s.marker", len, dir, route);
        m = fopen(marker, "r");
        if (!m) {
            m = fopen(marker, "w"); if (m) fclose(m);
            write_lines(dir, "PASS a\nFAIL b\nROUTE-EXIT 1\n");
            return 1;
        }
        fclose(m);
        write_lines(dir, "PASS a\nPASS b\nROUTE-EXIT 0\n");
        return 0;
    }
    return 2;
}
