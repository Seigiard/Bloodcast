// What WordNet says about a word, where it is installed, see meaning.blood. Its files are sorted lines of text: an index of
// the words for each part of speech, which tells where in another file each meaning stands, and a list of irregular forms.
#include "host.h"
#include <ctype.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#define MOST_EACH 6

typedef struct { const char *data; size_t len; } Lines;

static const char *const places[] = { "/usr/share/wordnet", "/usr/share/wordnet/dict", "/usr/share/wordnet-3.0/dict", "/usr/share/wordnet-3.1/dict", "/usr/local/share/wordnet/dict", "/usr/local/WordNet-3.0/dict" };

static Lines open_lines(const char *place, const char *kind, const char *part) {
    char path[200];
    snprintf(path, sizeof path, "%s/%s", place, kind);
    size_t n = strlen(path);
    // `index.noun`, but `noun.exc`
    if (*kind) snprintf(path + n, sizeof path - n, ".%s", part); else snprintf(path + n, sizeof path - n, "%s.exc", part);
    Lines l = {};
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    struct stat st;
    if (fd >= 0 && fstat(fd, &st) == 0 && st.st_size > 0) {
        void *data = mmap(NULL, (size_t)st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
        if (data != MAP_FAILED) l = (Lines){ data, (size_t)st.st_size };
    }
    if (fd >= 0) close(fd);
    return l;
}

static void close_lines(Lines l) { if (l.data) munmap((void *)l.data, l.len); }

// The line that begins with `word` and a space, as a string to free, or NULL.
static char *line_of(Lines l, const char *word) {
    size_t lo = 0, hi = l.len, n = strlen(word);
    while (lo < hi) {
        size_t s = lo + (hi - lo) / 2;
        while (s > lo && l.data[s - 1] != '\n') s--;
        const char *nl = memchr(l.data + s, '\n', l.len - s);
        size_t e = nl ? (size_t)(nl - l.data) : l.len, len = 0;
        while (s + len < e && l.data[s + len] != ' ') len++;
        int order = memcmp(word, l.data + s, n < len ? n : len);
        if (!order) order = n < len ? -1 : n > len;
        if (!order) return strndup(l.data + s, e - s);
        if (order < 0) hi = s; else lo = e + 1;
    }
    return NULL;
}

// Adds what the words in the line `found` of an index mean. Returns how many of its meanings are known to be common.
static int add_meanings(Text *out, const char *place, const char *part, const char *name, const char *found) {
    int all = 0, links = 0, common = 0, used = 0;
    if (sscanf(found, "%*s %*s %d %d%n", &all, &links, &used) != 2 || all < 1 || links < 0) return 0;
    const char *at = found + used;
    for (int i = 0, n; i < links; i++, at += n) if (n = 0, sscanf(at, "%*s%n", &n), !n) return 0;
    if (sscanf(at, "%*d %d%n", &common, &used) != 1) return 0;
    at += used;
    Lines l = open_lines(place, "data", part);
    for (int i = 0; i < all && i < MOST_EACH; i++) {
        char *end;
        unsigned long where = strtoul(at, &end, 10);
        if (end == at || where >= l.len) break;
        at = end;
        const char *nl = memchr(l.data + where, '\n', l.len - where);
        if (!nl) break;
        char *line = strndup(l.data + where, (size_t)(nl - l.data) - where), *text = strstr(line, " | ");
        if (text) {
            text += 3;
            // Examples follow it, in quotes.
            char *quote = strstr(text, "; \"");
            if (quote) *quote = 0;
            size_t n = strlen(text);
            while (n && (isspace((unsigned char)text[n - 1]) || text[n - 1] == ';')) text[--n] = 0;
            for (char *c = text; *c; c++) if (*c == '\t') *c = ' ';
            bloodcast_add(out, strcmp(part, "adj") ? strcmp(part, "adv") ? part : "adverb" : "adjective");
            bloodcast_add(out, "\t");
            size_t from = out->len;
            bloodcast_add_bytes(out, name, strcspn(name, " "));
            for (char *c = out->data + from; *c; c++) if (*c == '_') *c = ' ';
            bloodcast_add(out, "\t");
            bloodcast_add(out, text);
            bloodcast_add(out, "\n");
        }
        free(line);
    }
    close_lines(l);
    return common;
}

// The line of an index for `word` or for what it is a form of: `goose` for `geese`, `run` for `running`.
static char *line_for(const char *place, const char *part, const char *word) {
    static const struct { const char *part, *end, *instead; } forms[] = {
        { "noun", "ches", "ch" }, { "noun", "shes", "sh" }, { "noun", "ses", "s" }, { "noun", "xes", "x" }, { "noun", "zes", "z" }, { "noun", "men", "man" }, { "noun", "ies", "y" }, { "noun", "s", "" },
        { "verb", "ies", "y" }, { "verb", "es", "e" }, { "verb", "es", "" }, { "verb", "s", "" }, { "verb", "ed", "e" }, { "verb", "ed", "" }, { "verb", "ing", "e" }, { "verb", "ing", "" },
        { "adj", "er", "e" }, { "adj", "er", "" }, { "adj", "est", "e" }, { "adj", "est", "" },
    };
    Lines index = open_lines(place, "index", part);
    char *found = line_of(index, word);
    if (!found) {
        Lines odd = open_lines(place, "", part);
        char *line = line_of(odd, word), *base = line ? strchr(line, ' ') : NULL;
        if (base) {
            base++;
            base[strcspn(base, " ")] = 0;
            found = line_of(index, base);
        }
        free(line);
        close_lines(odd);
    }
    size_t n = strlen(word);
    for (size_t i = 0; !found && i < sizeof forms / sizeof *forms; i++) {
        size_t cut = strlen(forms[i].end);
        if (strcmp(forms[i].part, part) || n < cut + 2 || strcmp(word + n - cut, forms[i].end)) continue;
        char *base = bloodcast_format("%.*s%s", (int)(n - cut), word, forms[i].instead);
        found = line_of(index, base);
        free(base);
    }
    close_lines(index);
    return found;
}

// Writes a line for each meaning: the part of speech, the word it is about, and the meaning, apart by tabs. The part of
// speech that people use most comes first. Only a tab when WordNet is not installed.
uint64_t bloodcast_meaning(const uint8_t *word, size_t len, uint8_t *out, size_t cap) {
    static const char *const parts[] = { "noun", "verb", "adj", "adv" };
    const char *place = NULL;
    for (size_t i = 0; !place && i < sizeof places / sizeof *places; i++) {
        char *path = bloodcast_format("%s/index.noun", places[i]);
        if (access(path, R_OK) == 0) place = places[i];
        free(path);
    }
    if (!place) return bloodcast_put_text("\t", out, cap);
    if (!len || len > 100 || memchr(word, 0, len)) return 0;
    char *text = bloodcast_text_of(word, len);
    for (char *c = text; *c; c++) *c = *c == ' ' ? '_' : (char)tolower((unsigned char)*c);
    Text said[4] = {};
    int common[4] = {};
    for (int i = 0; i < 4; i++) {
        char *found = line_for(place, parts[i], text);
        if (found) common[i] = add_meanings(&said[i], place, parts[i], found, found);
        free(found);
    }
    free(text);
    Text all = {};
    for (int turn = 0; turn < 4; turn++) {
        int best = -1;
        for (int i = 0; i < 4; i++) if (said[i].len && (best < 0 || common[i] > common[best])) best = i;
        if (best < 0) break;
        bloodcast_add(&all, said[best].data);
        free(said[best].data);
        said[best] = (Text){};
    }
    uint64_t n = all.len ? bloodcast_put_text(all.data, out, cap) : 0;
    free(all.data);
    return n;
}
