/* Chat commands: parsing, permissions and help. */
#include "command.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    Command c;
    /* Plain chat is not a command; a bare '/' is an error. */
    c = command_parse("hello there");
    assert(c.kind == CMD_NONE && !c.error[0]);
    c = command_parse("");
    assert(c.kind == CMD_NONE && !c.error[0]);
    c = command_parse("/");
    assert(c.kind == CMD_NONE && c.error[0]);

    /* help */
    c = command_parse("/help");
    assert(c.kind == CMD_HELP && !c.host_only);
    assert(strstr(command_help(), "/tp") && strstr(command_help(), "/ban"));

    /* tp: coordinates, limits and junk */
    c = command_parse("/tp 10 -20 30");
    assert(c.kind == CMD_TP && !c.host_only && c.x == 10 && c.y == -20 && c.z == 30);
    c = command_parse("/tp 1 2");
    assert(c.kind == CMD_NONE && strstr(c.error, "Usage"));
    c = command_parse("/tp 1 2 abc");
    assert(c.kind == CMD_NONE && strstr(c.error, "Usage"));
    c = command_parse("/tp 1e9 0 0");
    assert(c.kind == CMD_NONE && strstr(c.error, "Usage"));

    /* time: words and numbers */
    c = command_parse("/time day");
    assert(c.kind == CMD_TIME && c.host_only && c.time01 == 0);
    c = command_parse("/time noon");
    assert(c.kind == CMD_TIME && c.time01 == .25f);
    c = command_parse("/time midnight");
    assert(c.kind == CMD_TIME && c.time01 == .75f);
    c = command_parse("/time 0.5");
    assert(c.kind == CMD_TIME && c.time01 == .5f);
    c = command_parse("/time 25");
    assert(c.kind == CMD_NONE && strstr(c.error, "Usage"));
    c = command_parse("/time later");
    assert(c.kind == CMD_NONE && strstr(c.error, "Usage"));

    /* weather: every game name, in the WeatherKind order */
    const char *words[] = { "clear",  "rain",     "snow",      "overcast", "heavy rain",
                            "storm",  "blizzard", "sandstorm", "fog",      "gusts" };
    for (int i = 0; i < 10; i++) {
        char line[32];
        snprintf(line, sizeof line, "/weather %s", words[i]);
        c = command_parse(line);
        assert(c.kind == CMD_WEATHER && c.host_only && c.weather == i);
    }
    c = command_parse("/weather sunshine");
    assert(c.kind == CMD_NONE && strstr(c.error, "Unknown weather"));
    c = command_parse("/weather");
    assert(c.kind == CMD_NONE && strstr(c.error, "Usage"));

    /* give: item name kept for the caller to resolve, count rules */
    c = command_parse("/give Torch");
    assert(c.kind == CMD_GIVE && c.host_only && c.count == 1 && !strcmp(c.item, "Torch"));
    c = command_parse("/give Raw Meat 4");
    assert(c.kind == CMD_GIVE && c.count == 4 && !strcmp(c.item, "Raw Meat"));
    c = command_parse("/give Raw Meat");
    assert(c.kind == CMD_GIVE && c.count == 1 && !strcmp(c.item, "Raw Meat"));
    c = command_parse("/give Torch 0");
    assert(c.kind == CMD_NONE && strstr(c.error, "1..64"));
    c = command_parse("/give Torch 65");
    assert(c.kind == CMD_NONE && strstr(c.error, "1..64"));
    c = command_parse("/give");
    assert(c.kind == CMD_NONE && strstr(c.error, "Usage"));

    /* kick and ban name a player */
    c = command_parse("/kick Ann");
    assert(c.kind == CMD_KICK && c.host_only && !strcmp(c.target, "Ann"));
    c = command_parse("/ban Ben");
    assert(c.kind == CMD_BAN && c.host_only && !strcmp(c.target, "Ben"));
    c = command_parse("/kick");
    assert(c.kind == CMD_NONE && strstr(c.error, "Usage"));

    /* unknown commands point at /help */
    c = command_parse("/fly");
    assert(c.kind == CMD_NONE && strstr(c.error, "Unknown command") && strstr(c.error, "/help"));

    /* permissions: the host and ops run everything; players only the open set */
    const char *ops[] = { "Ann" };
    c = command_parse("/help");
    assert(command_allowed(&c, false, "Ben", NULL, 0));
    c = command_parse("/time night");
    assert(command_allowed(&c, true, "Host", NULL, 0));
    assert(!command_allowed(&c, false, "Ben", ops, 1));
    assert(command_allowed(&c, false, "Ann", ops, 1)); /* Ann is an operator */
    assert(!command_allowed(&c, false, "ann", ops, 1)); /* names match exactly */
    assert(!command_allowed(&c, false, "Ann", NULL, 0));
    c = command_parse("/tp 1 2 3");
    assert(command_allowed(&c, false, "Ben", NULL, 0)); /* anyone may move themselves */

    puts("Command tests passed");
    return 0;
}
