// In-game Help booklet pages for Mini GP.
#pragma once

#define HELP_PAGES 5
#define HELP_LINES 6

typedef struct {
    const char *title;
    const char *line[HELP_LINES];
    const char *say;
} help_page_t;

extern const help_page_t HELP[HELP_PAGES];
