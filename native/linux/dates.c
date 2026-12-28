// Dates and times as the user's language writes them.
#include "files.h"
#include <langinfo.h>
#include <locale.h>
#include <pthread.h>

// What is written where, for `strftime`: a day in few letters, and in full with its weekday.
typedef struct { const char *language, *day, *full; } Order;
static const Order orders[] = {
    { "en_US", "%b %-d, %Y", "%A, %B %-d, %Y" },
    { "en_CA", "%b %-d, %Y", "%A, %B %-d, %Y" },
    { "pt_BR", "%-d de %b de %Y", "%A, %-d de %B de %Y" },
    { "pt", "%d/%m/%Y", "%A, %-d de %B de %Y" },
    { "de", "%d.%m.%Y", "%A, %-d. %B %Y" },
    { "fr", "%-d %b %Y", "%A %-d %B %Y" },
    { "es", "%-d %b %Y", "%A, %-d de %B de %Y" },
    { "it", "%-d %b %Y", "%A %-d %B %Y" },
    { "nl", "%-d %b %Y", "%A %-d %B %Y" },
    { "sv", "%-d %b %Y", "%A %-d %B %Y" },
    { "nb", "%-d. %b %Y", "%A %-d. %B %Y" },
    { "nn", "%-d. %b %Y", "%A %-d. %B %Y" },
    { "da", "%-d. %b %Y", "%A den %-d. %B %Y" },
    { "fi", "%-d.%-m.%Y", "%A %-d.%-m.%Y" },
    { "cs", "%-d. %-m. %Y", "%A %-d. %B %Y" },
    { "sk", "%-d. %-m. %Y", "%A %-d. %B %Y" },
    { "hu", "%Y. %b %-d.", "%Y. %B %-d., %A" },
    { "ru", "%-d %b %Y г.", "%A, %-d %B %Y г." },
    { "uk", "%-d %b %Y р.", "%A, %-d %B %Y р." },
    { "tr", "%-d %b %Y", "%-d %B %Y %A" },
    { "ja", "%Y/%m/%d", "%Y年%-m月%-d日%A" },
    { "zh", "%Y年%-m月%-d日", "%Y年%-m月%-d日%A" },
    { "ko", "%Y. %-m. %-d.", "%Y년 %-m월 %-d일 %A" },
};

typedef struct { locale_t words; const char *day, *full, *clock; } Way;

// How `name`, such as fr_FR, writes them. Without words when this computer does not have that language.
static Way way_of(const char *name) {
    Way way = {};
    char *full = *name && !strchr(name, '.') ? bloodcast_format("%s.UTF-8", name) : strdup(name);
    way.words = newlocale(LC_TIME_MASK | LC_CTYPE_MASK, full, (locale_t)0);
    free(full);
    if (!way.words) return way;
    if (!*name) name = getenv("LC_ALL") ?: "";
    if (!*name) name = getenv("LC_TIME") ?: "";
    if (!*name) name = getenv("LANG") ?: "";
    const char *date = nl_langinfo_l(D_FMT, way.words), *time = nl_langinfo_l(T_FMT, way.words);
    for (size_t i = 0; i < sizeof orders / sizeof *orders && !way.day; i++) {
        const Order *o = &orders[i];
        if (!strncmp(name, o->language, strlen(o->language))) way.day = o->day, way.full = o->full;
    }
    if (!way.day) {
        way.day = !strncmp(date, "%m", 2) ? "%b %-d, %Y" : !strncmp(date, "%Y", 2) ? "%Y-%m-%d" : "%-d %b %Y";
        way.full = !strncmp(date, "%m", 2) ? "%A, %B %-d, %Y" : "%A, %-d %B %Y";
    }
    bool halves = (strstr(time, "%r") || strstr(time, "%I") || strstr(time, "%p") || strstr(time, "%l")) && *nl_langinfo_l(AM_STR, way.words);
    way.clock = halves ? "%-I:%M %p" : strstr(time, "%H.%M") ? "%H.%M" : "%H:%M";
    return way;
}

static Way users;
static void find_users(void) {
    users = way_of("");
    if (!users.words) users = way_of("C");
}
static const Way *users_way(void) {
    static pthread_once_t once = PTHREAD_ONCE_INIT;
    pthread_once(&once, find_users);
    return &users;
}

static char *written(time_t when, const char *format) {
    char out[160];
    struct tm then;
    localtime_r(&when, &then);
    out[strftime_l(out, sizeof out, format, &then, users_way()->words)] = 0;
    return strdup(out);
}

static const char *near_day(time_t when) {
    time_t now = time(NULL);
    struct tm then, today, before;
    localtime_r(&when, &then);
    localtime_r(&now, &today);
    before = today;
    before.tm_mday--;
    before.tm_hour = 12;
    before.tm_isdst = -1;
    mktime(&before);
    if (then.tm_year == today.tm_year && then.tm_yday == today.tm_yday) return "Today";
    return then.tm_year == before.tm_year && then.tm_yday == before.tm_yday ? "Yesterday" : NULL;
}

void bloodcast_time_words(time_t when, char **time, char **day) {
    const char *near = near_day(when);
    *time = written(when, users_way()->clock);
    *day = near ? strdup(near) : written(when, users_way()->full);
}

char *bloodcast_time_and_day(time_t when) {
    const char *near = near_day(when);
    char *time = written(when, users_way()->clock), *day = near ? strdup(near) : written(when, users_way()->day), *both = bloodcast_format("%s, %s", day, time);
    free(time), free(day);
    return both;
}

int64_t bloodcast_utc_offset(void) {
    time_t now = time(NULL);
    struct tm local;
    tzset();
    localtime_r(&now, &local);
    return local.tm_gmtoff;
}

// A format of `strftime`'s in the letters that Unicode has for one: "d MMM y".
static void add_pattern(Text *all, const char *format) {
    static const char *const letters[][2] = { { "%-d", "d" }, { "%d", "dd" }, { "%-m", "M" }, { "%m", "MM" }, { "%b", "MMM" }, { "%B", "MMMM" }, { "%Y", "y" }, { "%A", "EEEE" }, { "%H", "HH" }, { "%-I", "h" }, { "%M", "mm" }, { "%p", "a" } };
    while (*format) {
        size_t i = 0, n = sizeof letters / sizeof *letters;
        while (i < n && strncmp(format, letters[i][0], strlen(letters[i][0]))) i++;
        if (i < n) {
            bloodcast_add(all, letters[i][1]);
            format += strlen(letters[i][0]);
            continue;
        }
        // Words stand in quotes.
        size_t len = strspn(format, "abcdefghijklmnopqrstuvwxyz");
        if (len) bloodcast_add(all, "'");
        bloodcast_add_bytes(all, format, len ? len : 1);
        if (len) bloodcast_add(all, "'");
        format += len ? len : 1;
    }
}

// Writes how dates are written in `locale`, such as fr-FR, or by the user when it is empty: the lines that `date_words`
// reads. Returns their length, or 0 for a locale that is not installed.
uint64_t bloodcast_date_words(const uint8_t *locale, size_t len, uint8_t *out, size_t cap) {
    char *name = bloodcast_text_of(locale, len);
    for (char *c = name; *c; c++) if (*c == '-') *c = '_';
    Way own = *name ? way_of(name) : (Way){}, way = *name ? own : *users_way();
    bool made_of_letters = !strpbrk(name, "./@:");
    free(name);
    if (!way.words || !made_of_letters) {
        if (own.words) freelocale(own.words);
        return 0;
    }
    static const nl_item months[] = { MON_1, MON_2, MON_3, MON_4, MON_5, MON_6, MON_7, MON_8, MON_9, MON_10, MON_11, MON_12 }, short_months[] = { ABMON_1, ABMON_2, ABMON_3, ABMON_4, ABMON_5, ABMON_6, ABMON_7, ABMON_8, ABMON_9, ABMON_10, ABMON_11, ABMON_12 };
    static const nl_item days[] = { DAY_1, DAY_2, DAY_3, DAY_4, DAY_5, DAY_6, DAY_7 }, short_days[] = { ABDAY_1, ABDAY_2, ABDAY_3, ABDAY_4, ABDAY_5, ABDAY_6, ABDAY_7 }, halves[] = { AM_STR, PM_STR };
    const struct { const nl_item *items; size_t n; } lines[] = { { months, 12 }, { short_months, 12 }, { days, 7 }, { short_days, 7 }, { halves, 2 } };
    Text all = {};
    for (size_t i = 0; i < sizeof lines / sizeof *lines; i++) {
        for (size_t k = 0; k < lines[i].n; k++) {
            if (k) bloodcast_add(&all, "\t");
            // Some languages line up their short months with spaces.
            const char *word = nl_langinfo_l(lines[i].items[k], way.words);
            word += strspn(word, " ");
            size_t n = strlen(word);
            while (n && word[n - 1] == ' ') n--;
            bloodcast_add_bytes(&all, word, n);
        }
        bloodcast_add(&all, "\n");
    }
    add_pattern(&all, way.day);
    bloodcast_add(&all, "\n");
    add_pattern(&all, way.clock);
    bloodcast_add(&all, "\n");
    add_pattern(&all, way.day);
    bloodcast_add(&all, ", ");
    add_pattern(&all, way.clock);
    if (own.words) freelocale(own.words);
    uint64_t wrote = bloodcast_put_text(all.data, out, cap);
    free(all.data);
    return wrote;
}
