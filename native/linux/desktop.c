// Desktop files, and which kinds of files their apps open.
#include "desktop.h"
#include <ctype.h>
#include <fnmatch.h>
#include <locale.h>
#include <pthread.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

// --- Folders

static void add_folder(char ***all, size_t *n, char *folder) {
    size_t len = strlen(folder);
    while (len > 1 && folder[len - 1] == '/') folder[--len] = 0;
    bool there = folder[0] == '/' && access(folder, X_OK) == 0;
    for (size_t i = 0; i < *n; i++) there &= strcmp((*all)[i], folder) != 0;
    char **grown = there ? realloc(*all, (*n + 2) * sizeof *grown) : NULL;
    if (!grown) {
        free(folder);
        return;
    }
    *all = grown;
    grown[(*n)++] = folder;
    grown[*n] = NULL;
}

const char *const *bloodcast_data_dirs(void) {
    static char **all;
    if (all) return (const char *const *)all;
    size_t n = 0;
    all = calloc(1, sizeof *all);
    add_folder(&all, &n, strdup(bloodcast_data_home()));
    const char *listed = getenv("XDG_DATA_DIRS");
    char *copy = strdup(listed && *listed ? listed : "/usr/local/share:/usr/share"), *rest = copy;
    for (char *one; (one = strsep(&rest, ":"));) add_folder(&all, &n, strdup(one));
    free(copy);
    // Whoever started us may not have known of these.
    add_folder(&all, &n, bloodcast_format("%s/flatpak/exports/share", bloodcast_data_home()));
    add_folder(&all, &n, strdup("/var/lib/flatpak/exports/share"));
    add_folder(&all, &n, strdup("/var/lib/snapd/desktop"));
    add_folder(&all, &n, strdup("/usr/local/share"));
    add_folder(&all, &n, strdup("/usr/share"));
    return (const char *const *)all;
}

static char *user_dirs;
static void read_user_dirs(void) {
    char *path = bloodcast_format("%s/user-dirs.dirs", bloodcast_config_home());
    user_dirs = bloodcast_read_file(path, NULL);
    free(path);
}

const char *bloodcast_user_folder(const char *key) {
    static struct { const char *key; char *path; } known[12];
    static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
    pthread_mutex_lock(&lock);
    if (!user_dirs) read_user_dirs();
    size_t i = 0, len = strlen(key);
    while (i < 11 && known[i].key && strcmp(known[i].key, key)) i++;
    if (!known[i].key) {
        known[i].key = key;
        for (const char *line = user_dirs; line && *line; line = strchr(line, '\n') ? strchr(line, '\n') + 1 : NULL) {
            const char *value = line + len + 2, *end = strncmp(line, key, len) || strncmp(line + len, "=\"", 2) ? NULL : strpbrk(value, "\"\n");
            if (!end || *end != '"') continue;
            free(known[i].path);
            bool home = !strncmp(value, "$HOME", 5);
            known[i].path = bloodcast_format("%s%.*s", home ? bloodcast_home() : "", (int)(end - value) - (home ? 5 : 0), value + (home ? 5 : 0));
            // One that is turned off stands for the home folder.
            size_t n = strlen(known[i].path);
            if (n && known[i].path[n - 1] == '/') known[i].path[--n] = 0;
            if (!strcmp(known[i].path, bloodcast_home())) free(known[i].path), known[i].path = NULL;
        }
    }
    const char *path = known[i].path;
    pthread_mutex_unlock(&lock);
    return path;
}

bool bloodcast_desktop_is(const char *name) {
    const char *now = getenv("XDG_CURRENT_DESKTOP");
    size_t len = strlen(name);
    for (const char *at = now; at && *at; at = strchr(at, ':') ? strchr(at, ':') + 1 : NULL) {
        if (!strncasecmp(at, name, len) && (at[len] == ':' || !at[len])) return true;
    }
    return false;
}

// --- Entries

// How well a key's language, such as "de_AT", fits the user's: 0 not at all.
static int fits(const char *lang, size_t len) {
    static char wanted[8][24];
    static int count = -1;
    if (count < 0) {
        count = 0;
        const char *said = getenv("LANGUAGE");
        const char *locale = getenv("LC_ALL");
        if (!locale || !*locale) locale = getenv("LC_MESSAGES");
        if (!locale || !*locale) locale = getenv("LANG");
        char *all = bloodcast_format("%s:%s", said ? said : "", locale ? locale : ""), *rest = all;
        for (char *one; (one = strsep(&rest, ":")) && count < 7;) {
            one[strcspn(one, ".")] = 0;
            if (!*one || strlen(one) > 23 || !strcmp(one, "C") || !strcmp(one, "POSIX")) continue;
            strcpy(wanted[count++], one);
            size_t base = strcspn(one, "_@");
            if (one[base] && count < 8) {
                memcpy(wanted[count], one, base);
                wanted[count++][base] = 0;
            }
        }
        free(all);
    }
    for (int i = 0; i < count; i++) if (strlen(wanted[i]) == len && !strncmp(wanted[i], lang, len)) return 100 - i;
    return 0;
}

static char *plain(const char *from, size_t len) {
    char *out = malloc(len + 1), *to = out;
    for (size_t i = 0; out && i < len; i++) {
        if (from[i] != '\\' || i + 1 == len) {
            *to++ = from[i];
            continue;
        }
        char next = from[++i];
        switch (next) {
            case 's': *to++ = ' '; break;
            case 'n': *to++ = '\n'; break;
            case 't': *to++ = '\t'; break;
            case 'r': *to++ = '\r'; break;
            case '\\': *to++ = '\\'; break;
            default: *to++ = '\\', *to++ = next;
        }
    }
    if (to) *to = 0;
    return out;
}

char *bloodcast_entry(const char *text, const char *group, const char *key, bool shown) {
    size_t group_len = strlen(group), key_len = strlen(key);
    bool in = false;
    const char *best = NULL;
    size_t best_len = 0;
    int best_fit = -1;
    for (const char *line = text; line && *line;) {
        const char *end = strchrnul(line, '\n'), *next = *end ? end + 1 : end;
        if (*line == '[') {
            if (in) break;
            in = (size_t)(end - line) >= group_len + 2 && !strncmp(line + 1, group, group_len) && line[1 + group_len] == ']';
        } else if (in && !strncmp(line, key, key_len)) {
            const char *at = line + key_len, *lang = NULL;
            size_t lang_len = 0;
            if (*at == '[') {
                lang = at + 1;
                lang_len = strcspn(lang, "]\n");
                at = lang + lang_len + (lang[lang_len] == ']');
            }
            while (*at == ' ' || *at == '\t') at++;
            int fit = !lang ? 0 : shown ? fits(lang, lang_len) : 0;
            if (*at == '=' && (!lang || fit) && fit > best_fit) {
                at++;
                while (*at == ' ' || *at == '\t') at++;
                while (end > at && (end[-1] == '\r' || end[-1] == ' ')) end--;
                best = at;
                best_len = (size_t)(end - at);
                best_fit = fit;
            }
        }
        line = next;
    }
    return best ? plain(best, best_len) : NULL;
}

char *bloodcast_desktop_file(const char *id) {
    if (!id || !*id || strstr(id, "..")) return NULL;
    for (const char *const *dir = bloodcast_data_dirs(); *dir; dir++) {
        char *path = bloodcast_format("%s/applications/%s", *dir, id);
        if (access(path, R_OK) == 0) return path;
        // "kde-foo.desktop" may be foo.desktop in the folder kde.
        size_t from = strlen(*dir) + sizeof "/applications/" - 1;
        for (char *dash = strchr(path + from, '-'); dash; dash = strchr(dash + 1, '-')) {
            *dash = '/';
            if (access(path, R_OK) == 0) return path;
            *dash = '-';
        }
        free(path);
    }
    return NULL;
}

// --- Kinds of files

static char *mime_file(const char *name) {
    Text all = {};
    for (const char *const *dir = bloodcast_data_dirs(); *dir; dir++) {
        char *path = bloodcast_format("%s/mime/%s", *dir, name), *text = bloodcast_read_file(path, NULL);
        if (text) bloodcast_add(&all, text);
        free(path);
        free(text);
    }
    return all.data;
}

typedef struct { const char *glob; const char *kind; int weight; } Glob;
// "*.png" and the like, which nearly all are, by what follows the star. The others one after the other.
static Glob *endings, *globs;
static size_t ending_room, glob_count;

static Glob *ending_at(const char *ending) {
    uint32_t h = 2166136261u;
    for (const char *c = ending; *c; c++) h = (h ^ (uint8_t)tolower((uint8_t)*c)) * 16777619u;
    size_t at = h % ending_room;
    while (endings[at].glob && strcasecmp(endings[at].glob, ending)) at = (at + 1) % ending_room;
    return &endings[at];
}

static void read_globs(void) {
    // Kept for good: the names stay in it.
    char *text = mime_file("globs2");
    size_t lines = 1;
    for (const char *c = text; c && *c; c++) lines += *c == '\n';
    ending_room = lines * 2;
    endings = calloc(ending_room, sizeof *endings);
    globs = calloc(lines, sizeof *globs);
    if (!endings || !globs) abort();
    for (char *line = text; line && *line;) {
        char *end = strchrnul(line, '\n'), *next = *end ? end + 1 : end;
        *end = 0;
        char *kind = strchr(line, ':'), *glob = kind ? strchr(kind + 1, ':') : NULL;
        if (*line != '#' && glob) {
            *kind++ = 0;
            *glob++ = 0;
            glob[strcspn(glob, ":")] = 0;
            Glob g = { glob, kind, atoi(line) };
            if (glob[0] == '*' && glob[1] == '.' && !strpbrk(glob + 1, "*?[")) {
                g.glob++;
                Glob *there = ending_at(g.glob);
                if (!there->glob || g.weight > there->weight) *there = g;
            } else globs[glob_count++] = g;
        }
        line = next;
    }
}

const char *bloodcast_kind_by_name(const char *name) {
    static pthread_once_t once = PTHREAD_ONCE_INIT;
    pthread_once(&once, read_globs);
    const Glob *best = NULL;
    // The longest ending says most: ".tar.gz" before ".gz".
    for (const char *dot = strchr(name, '.'); dot; dot = strchr(dot + 1, '.')) {
        const Glob *g = ending_at(dot);
        if (g->glob && (!best || g->weight > best->weight)) best = g;
    }
    if (best) return best->kind;
    for (size_t i = 0; i < glob_count; i++) if (fnmatch(globs[i].glob, name, FNM_CASEFOLD) == 0 && (!best || globs[i].weight > best->weight)) best = &globs[i];
    return best ? best->kind : NULL;
}

const char *bloodcast_kind_of(const char *path) {
    struct stat st;
    if (stat(path, &st)) return "application/octet-stream";
    if (S_ISDIR(st.st_mode)) return "inode/directory";
    const char *name = strrchr(path, '/');
    const char *kind = bloodcast_kind_by_name(name ? name + 1 : path);
    if (kind) return kind;
    unsigned char head[1024];
    FILE *f = S_ISREG(st.st_mode) ? fopen(path, "re") : NULL;
    size_t n = f ? fread(head, 1, sizeof head, f) : 0;
    if (f) fclose(f);
    if (n > 4 && !memcmp(head, "\177ELF", 4)) return "application/x-executable";
    if (n > 4 && !memcmp(head, "%PDF", 4)) return "application/pdf";
    if (n > 8 && !memcmp(head, "\211PNG", 4)) return "image/png";
    if (n > 3 && !memcmp(head, "\377\330\377", 3)) return "image/jpeg";
    if (n > 2 && !memcmp(head, "#!", 2)) return "application/x-shellscript";
    return !f || memchr(head, 0, n) ? "application/octet-stream" : "text/plain";
}

// The word after "`kind`<sep>" in the lines of `text`.
static bool look_up(const char *text, const char *kind, char sep, char *out, size_t cap) {
    size_t len = strlen(kind);
    for (const char *line = text; line && *line;) {
        const char *end = strchrnul(line, '\n');
        if (!strncmp(line, kind, len) && line[len] == sep) {
            snprintf(out, cap, "%.*s", (int)(end - line - (ptrdiff_t)len - 1), line + len + 1);
            return true;
        }
        line = *end ? end + 1 : end;
    }
    return false;
}

void bloodcast_kind_icons(const char *kind, char *own, char *general, size_t cap) {
    static char *icons, *generic;
    static bool read;
    if (!read) {
        read = true;
        icons = mime_file("icons");
        generic = mime_file("generic-icons");
    }
    if (!look_up(icons, kind, ':', own, cap)) {
        snprintf(own, cap, "%s", kind);
        for (char *at = own; *at; at++) if (*at == '/') *at = '-';
    }
    if (!look_up(generic, kind, ':', general, cap)) snprintf(general, cap, "%.*s-x-generic", (int)strcspn(kind, "/"), kind);
}

// --- Which apps open them

typedef struct { char **out; size_t n, most; char *not[32]; size_t not_count; } Apps;

static void add_apps(Apps *a, const char *ids) {
    char *copy = ids ? strdup(ids) : NULL, *rest = copy;
    for (char *id; (id = strsep(&rest, ";")) && a->n < a->most;) {
        bool skip = !*id;
        for (size_t i = 0; i < a->not_count; i++) skip |= !strcmp(a->not[i], id);
        char *path = skip ? NULL : bloodcast_desktop_file(id);
        for (size_t i = 0; path && i < a->n; i++) {
            if (strcmp(a->out[i], path)) continue;
            free(path);
            path = NULL;
        }
        char *text = path ? bloodcast_read_file(path, NULL) : NULL, *hidden = text ? bloodcast_entry(text, "Desktop Entry", "Hidden", false) : NULL;
        if (text && (!hidden || strcmp(hidden, "true"))) a->out[a->n++] = path;
        else free(path);
        free(text);
        free(hidden);
    }
    free(copy);
}

static void add_from(Apps *a, const char *path, const char *group, const char *kind) {
    char *text = bloodcast_read_file(path, NULL), *ids = text ? bloodcast_entry(text, group, kind, false) : NULL;
    add_apps(a, ids);
    free(ids);
    free(text);
}

static bool is_editor(const char *path) {
    char *text = bloodcast_read_file(path, NULL), *kinds = text ? bloodcast_entry(text, "Desktop Entry", "Categories", false) : NULL, *terminal = text ? bloodcast_entry(text, "Desktop Entry", "Terminal", false) : NULL;
    bool is = kinds && strstr(kinds, "TextEditor") && !(terminal && !strcmp(terminal, "true"));
    free(kinds);
    free(terminal);
    free(text);
    return is;
}

// Word processors open plain text too, but an editor is what it is for. So those come first when nobody chose.
static void add_for_text(Apps *a) {
    char *found[32];
    Apps all = { found, 0, 32, {}, a->not_count };
    memcpy(all.not, a->not, sizeof all.not);
    for (const char *const *dir = bloodcast_data_dirs(); *dir; dir++) {
        char *path = bloodcast_format("%s/applications/mimeinfo.cache", *dir);
        add_from(&all, path, "MIME Cache", "text/plain");
        free(path);
    }
    for (int rest = 0; rest < 2; rest++) for (size_t i = 0; i < all.n; i++) {
        if (!found[i] || (!rest && !is_editor(found[i]))) continue;
        bool there = a->n >= a->most;
        for (size_t k = 0; k < a->n; k++) there |= !strcmp(a->out[k], found[i]);
        if (there) free(found[i]);
        else a->out[a->n++] = found[i];
        found[i] = NULL;
    }
}

static void add_kind(Apps *a, const char *kind) {
    // The lists of the desktop at hand come before those for all.
    char *lists[64];
    size_t n = 0;
    const char *now = getenv("XDG_CURRENT_DESKTOP"), *dirs = getenv("XDG_CONFIG_DIRS");
    char *folders = bloodcast_format("%s:%s", bloodcast_config_home(), dirs && *dirs ? dirs : "/etc/xdg"), *rest = folders;
    for (char *folder; (folder = strsep(&rest, ":"));) {
        char *desks = strdup(now ? now : ""), *left = desks;
        for (char *desk; (desk = strsep(&left, ":")) && n < 40;) {
            for (char *c = desk; *c; c++) *c = (char)tolower(*c);
            if (*desk) lists[n++] = bloodcast_format("%s/%s-mimeapps.list", folder, desk);
        }
        free(desks);
        if (n < 40) lists[n++] = bloodcast_format("%s/mimeapps.list", folder);
    }
    free(folders);
    for (const char *const *dir = bloodcast_data_dirs(); *dir && n < 62; dir++) {
        lists[n++] = bloodcast_format("%s/applications/mimeapps.list", *dir);
        lists[n++] = bloodcast_format("%s/applications/defaults.list", *dir);
    }
    size_t before = a->n;
    for (size_t i = 0; i < n; i++) add_from(a, lists[i], "Default Applications", kind);
    for (size_t i = 0; i < n; i++) {
        add_from(a, lists[i], "Added Associations", kind);
        char *text = bloodcast_read_file(lists[i], NULL), *gone = text ? bloodcast_entry(text, "Removed Associations", kind, false) : NULL, *left = gone;
        for (char *id; (id = strsep(&left, ";"));) if (*id && a->not_count < 32) a->not[a->not_count++] = strdup(id);
        free(gone);
        free(text);
    }
    if (a->n == before && !strcmp(kind, "text/plain")) add_for_text(a);
    for (const char *const *dir = bloodcast_data_dirs(); *dir; dir++) {
        char *path = bloodcast_format("%s/applications/mimeinfo.cache", *dir);
        add_from(a, path, "MIME Cache", kind);
        free(path);
    }
    for (size_t i = 0; i < n; i++) free(lists[i]);
}

size_t bloodcast_apps_for(const char *kind, char **out, size_t most) {
    static char *parents;
    if (!parents) parents = mime_file("subclasses");
    Apps a = { out, 0, most, {}, 0 };
    char now[256], up[256];
    snprintf(now, sizeof now, "%s", kind);
    add_kind(&a, now);
    // An app for text also opens a program's source.
    for (int depth = 0; depth < 4 && look_up(parents, now, ' ', up, sizeof up); depth++) {
        add_kind(&a, up);
        memcpy(now, up, sizeof now);
    }
    if (!strncmp(kind, "text/", 5)) add_kind(&a, "text/plain");
    for (size_t i = 0; i < a.not_count; i++) free(a.not[i]);
    return a.n;
}
