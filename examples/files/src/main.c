/* Archive files with stdio.h and with the CE's fileioc.h. */
#include <errno.h>
#include <fileioc.h>
#include <stdio.h>
#include <string.h>
#include "evo_runtime.h"

/* A text file that gets one more line on every launch. */
static void add_visit(void)
{
    char line[40];
    int visits = 0;
    FILE *f = fopen("VISITS", "a+");

    if (!f) {
        perror("VISITS");
        return;
    }
    while (fgets(line, sizeof line, f)) visits++;
    fprintf(f, "Visit %d\n", visits + 1);
    /* The file is stored here, so this is where a full archive shows up. */
    if (fclose(f)) perror("VISITS");
    else printf("This is visit %d.\n\n", visits + 1);
}

/* A record in binary, as CE programs keep high scores. */
static void add_score(void)
{
    struct { char tag[4]; unsigned best, plays; } score = { "FSCR", 0, 0 };
    uint8_t file = ti_Open("FSCORE", "r");

    if (file) {
        ti_Read(&score, sizeof score, 1, file);
        ti_Close(file);
    }
    score.plays++;
    score.best += 10;
    file = ti_Open("FSCORE", "w");
    if (!file || ti_Write(&score, sizeof score, 1, file) != 1 || !ti_Close(file))
        printf("The score was not saved.\n");
    printf("Best %u after %u plays.\n\n", score.best, score.plays);
}

int main(void)
{
    void *position = NULL;
    const char *name;
    int shown = 0;

    evo_console_clear();
    add_visit();
    add_score();

    printf("Files starting with FSCR:");
    while ((name = ti_Detect(&position, "FSCR")) != NULL) printf(" %s", name);
    printf("\nAll files:");
    for (position = NULL; (name = ti_Detect(&position, NULL)) != NULL; shown++)
        if (shown < 40) printf(" %s", name);
    printf("\n%d files. A new one can have %lu KB.\n\nDEL deletes the two files.\nAny other key leaves them.\n",
           shown, (unsigned long)evo_api()->file_space() / 1024);

    if (evo_api()->wait_key() == K_DEL) {
        remove("VISITS");
        ti_Delete("FSCORE");
    }
    return 0;
}
