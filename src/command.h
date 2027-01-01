#ifndef WILDLANDS_COMMAND_H
#define WILDLANDS_COMMAND_H

/*
 * Chat commands (LAN and single player): parsing, permissions and help text
 * as pure logic; the game (main.c) executes them. A line starting with '/'
 * is a command, anything else is chat.
 */

#include <stdbool.h>

#include "net.h" /* NET_TEXT_MAX, NET_NAME_MAX */

typedef enum {
    CMD_NONE = 0, /* not a command (or invalid: .error says why) */
    CMD_HELP,
    CMD_TP,
    CMD_TIME,
    CMD_WEATHER,
    CMD_GIVE,
    CMD_KICK,
    CMD_BAN,
    CMD_KIND_COUNT
} CmdKind;

typedef struct Command {
    CmdKind kind;
    bool host_only;               /* only the host or an operator may run it */
    float x, y, z;                /* TP: destination in world blocks */
    float time01;                 /* TIME: 0 sunrise, .25 noon, .75 midnight */
    int weather;                  /* WEATHER: WeatherKind value */
    char item[64];                /* GIVE: item name, resolved by the caller */
    int count;                    /* GIVE */
    char target[NET_NAME_MAX];    /* KICK, BAN: player name */
    char error[96];               /* CMD_NONE: why the line is not a command */
} Command;

/* Parses a chat line. Returns CMD_NONE (empty error) for plain chat and
 * CMD_NONE (with error) for a malformed command. */
Command command_parse(const char *text);

/* One line per command plus usage, separated by '\n'. */
const char *command_help(void);

/* True when the sender may run this command: the host player (id 0) and
 * names on the operator list may run anything; everyone else only the
 * non-host-only commands. ops may be NULL when op_count is 0. */
bool command_allowed(const Command *c, bool sender_is_host, const char *sender_name, const char *const *ops,
                     int op_count);

#endif
