// The help pages behind the menu's HELP button (see help.c).
#pragma once

#define HELP_PAGES 9
#define HELP_LINES 7

typedef struct {
    const char *title;              /* shown at the top: up to 14 characters */
    const char *line[HELP_LINES];   /* up to 19 characters each; NULL ends the page early */
    const char *say;                /* read aloud when the page opens (under 160 characters) */
} help_page_t;

extern const help_page_t HELP[HELP_PAGES];
