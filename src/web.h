/* The settings page on port 8112. One program can answer for the game at a time. */
#pragma once
#include <stddef.h>
#include <stdint.h>
#define WEB_PORT 8112
struct web_app {
    size_t (*state)(char *out,size_t size);                     /* JSON */
    const char *(*command)(const char *name,const char *value); /* NULL = done, else what is wrong */
};
/* 1 or 0. Closed until told otherwise. 0 closes the port at once. */
void web_enable(int on);
/* Never waits. app NULL: no game runs. */
void web_tick(const struct web_app *app);
int web_busy(void);
