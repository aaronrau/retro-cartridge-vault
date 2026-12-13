// In-game Help booklet pages for GigaWatt.
#pragma once

#define HELP_PAGES 5
#define HELP_LINES 6

typedef struct {
    const char *title;
    const char *line[HELP_LINES];
} help_page_t;

extern const help_page_t HELP[HELP_PAGES];
