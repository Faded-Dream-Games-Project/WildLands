#include "command.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "weather.h" /* WeatherKind values */

/* The game's own weather names (weather_name), lower-cased for matching. */
static const struct {
    WeatherKind kind;
    const char *name;
} WEATHER_WORDS[] = { { WEATHER_CLEAR, "clear" },
                      { WEATHER_RAIN, "rain" },
                      { WEATHER_SNOW, "snow" },
                      { WEATHER_OVERCAST, "overcast" },
                      { WEATHER_HEAVY_RAIN, "heavy rain" },
                      { WEATHER_STORM, "storm" },
                      { WEATHER_BLIZZARD, "blizzard" },
                      { WEATHER_SAND, "sandstorm" },
                      { WEATHER_FOG, "fog" },
                      { WEATHER_GUST, "gusts" } };

/* The first word of a "/cmd rest..." line: copied into out, rest is returned. */
static const char *split(const char *text, char *out, size_t size) {
    const char *p = text;
    while (*p && *p != ' ') p++;
    size_t n = (size_t)(p - text);
    if (n >= size) n = size - 1;
    memcpy(out, text, n);
    out[n] = 0;
    while (*p == ' ') p++;
    return p;
}

static Command bad(const char *fmt, const char *arg) {
    Command c = { 0 };
    c.kind = CMD_NONE;
    snprintf(c.error, sizeof c.error, fmt, arg);
    return c;
}

Command command_parse(const char *text) {
    Command c = { 0 };
    if (!text || text[0] != '/') {
        if (text && text[0] == '/') return c;
        c.error[0] = 0;
        return c;
    }
    char word[16];
    const char *rest = split(text + 1, word, sizeof word);
    if (!word[0]) return bad("Empty command (try /help)", "");

    if (strcmp(word, "help") == 0) {
        c.kind = CMD_HELP;
        return c;
    }
    if (strcmp(word, "tp") == 0) {
        c.kind = CMD_TP;
        if (sscanf(rest, "%f %f %f", &c.x, &c.y, &c.z) != 3 || !isfinite(c.x) || !isfinite(c.y) ||
            !isfinite(c.z) || fabsf(c.x) > 1e6f || fabsf(c.y) > 1e6f || fabsf(c.z) > 1e6f)
            return bad("Usage: /tp X Y Z%s", " (world blocks)");
        return c;
    }
    if (strcmp(word, "time") == 0) {
        c.kind = CMD_TIME;
        c.host_only = true;
        char when[16] = { 0 };
        if (sscanf(rest, "%15s", when) != 1) return bad("Usage: /time day|noon|night or 0..1%s", "");
        if (strcmp(when, "day") == 0 || strcmp(when, "sunrise") == 0) {
            c.time01 = 0;
            return c;
        }
        if (strcmp(when, "noon") == 0) {
            c.time01 = .25f;
            return c;
        }
        if (strcmp(when, "night") == 0 || strcmp(when, "midnight") == 0) {
            c.time01 = .75f;
            return c;
        }
        char *end = NULL;
        double v = strtod(when, &end);
        if (!end || *end || v < 0 || v >= 1) return bad("Usage: /time day|noon|night or 0..1 (got '%s')", when);
        c.time01 = (float)v;
        return c;
    }
    if (strcmp(word, "weather") == 0) {
        c.kind = CMD_WEATHER;
        c.host_only = true;
        char name[24] = { 0 };
        if (sscanf(rest, "%23[^\n]", name) != 1) return bad("Usage: /weather clear|rain|snow|storm|%s", "...");
        for (size_t i = 0; i < sizeof WEATHER_WORDS / sizeof WEATHER_WORDS[0]; i++)
            if (strcmp(WEATHER_WORDS[i].name, name) == 0) {
                c.weather = WEATHER_WORDS[i].kind;
                return c;
            }
        return bad("Unknown weather '%s' (try /help for the list)", name);
    }
    if (strcmp(word, "give") == 0) {
        c.kind = CMD_GIVE;
        c.host_only = true;
        char buf[64] = { 0 };
        if (sscanf(rest, "%63[^\n]", buf) != 1) return bad("Usage: /give <item> [count]%s", "");
        size_t len = strlen(buf);
        while (len && buf[len - 1] == ' ') buf[--len] = 0; /* trim trailing blanks */
        if (!len) return bad("Usage: /give <item> [count]%s", "");
        /* A trailing whole number is the count; the rest is the item name
         * (which may contain spaces: "Raw Meat 4"). */
        int count = 1;
        char *last = strrchr(buf, ' ');
        if (last) {
            bool digits = last[1] != 0;
            for (const char *p = last + 1; *p; p++)
                if (*p < '0' || *p > '9') digits = false;
            if (digits) {
                count = atoi(last + 1);
                *last = 0; /* cut the count away */
                if (count < 1 || count > 64) return bad("Count must be 1..64%s", "");
            }
        }
        if (!buf[0]) return bad("Usage: /give <item> [count]%s", "");
        snprintf(c.item, sizeof c.item, "%s", buf);
        c.count = count;
        return c;
    }
    if (strcmp(word, "kick") == 0 || strcmp(word, "ban") == 0) {
        c.kind = strcmp(word, "kick") == 0 ? CMD_KICK : CMD_BAN;
        c.host_only = true;
        char target[NET_NAME_MAX] = { 0 };
        if (sscanf(rest, "%15s", target) != 1 || !target[0])
            return bad("Usage: /%s <player>", word);
        snprintf(c.target, sizeof c.target, "%s", target);
        return c;
    }
    return bad("Unknown command '/%s' (try /help)", word);
}

const char *command_help(void) {
    return "/help - this list\n"
           "/tp X Y Z - teleport yourself (world blocks)\n"
           "/time day|noon|night|0..1 - set the clock (host)\n"
           "/weather clear|rain|snow|storm|... - set the weather (host)\n"
           "/give <item> [count] - grant yourself items (host)\n"
           "/kick <player> - disconnect a player (host)\n"
           "/ban <player> - disconnect and ban a player (host)";
}

bool command_allowed(const Command *c, bool sender_is_host, const char *sender_name, const char *const *ops,
                     int op_count) {
    if (!c->host_only) return true;
    if (sender_is_host) return true;
    if (!sender_name || !ops) return false;
    for (int i = 0; i < op_count; i++)
        if (ops[i] && strcmp(ops[i], sender_name) == 0) return true;
    return false;
}
