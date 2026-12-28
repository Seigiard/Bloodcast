// What is in a folder, for walking through them by typing and for what was downloaded last. Reading one can take its time: a server may not answer, and
// macOS may ask first whether Bloodcast may look into it. So it happens on a thread of its own, and as nearly every
// folder is there within a moment, the asker waits that long and no longer.
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <sys/stat.h>
#include <time.h>

#define FOLDER_WAIT_NS 40000000
#define FOLDER_MOST 20000
// So many may hang on folders that do not answer before there is no asking for more.
#define FOLDER_THREADS 8

static struct {
    pthread_mutex_t lock;
    pthread_cond_t read;
    uint64_t wanted;
    unsigned threads;
    // The answer to the last request, and whether nobody took it yet.
    char *text;
    size_t len;
    bool there;
} g_folder = { .lock = PTHREAD_MUTEX_INITIALIZER, .read = PTHREAD_COND_INITIALIZER };

typedef struct { uint64_t number; bool dated; char path[]; } FolderAsked;

// A name can be any bytes on Linux, and one that is no text can neither be shown nor typed.
static bool is_name(const char *name) {
    for (const unsigned char *c = (const unsigned char *)name; *c;) {
        int more = *c < 0x80 ? 0 : (*c & 0xE0) == 0xC0 ? 1 : (*c & 0xF0) == 0xE0 ? 2 : (*c & 0xF8) == 0xF0 ? 3 : -1;
        if (more < 0 || *c == '\n' || *c == '\t' || *c == 0xC0 || *c == 0xC1 || *c > 0xF4) return false;
        if ((*c == 0xE0 && c[1] < 0xA0) || (*c == 0xED && c[1] > 0x9F) || (*c == 0xF0 && c[1] < 0x90) || (*c == 0xF4 && c[1] > 0x8F)) return false;
        for (c++; more > 0; more--, c++) if ((*c & 0xC0) != 0x80) return false;
    }
    return true;
}

static void *read_folder(void *arg) {
    FolderAsked *asked = arg;
    size_t cap = 4096, len = 0;
    char *text = malloc(cap);
    DIR *d = text ? opendir(asked->path) : NULL;
    if (text) text[len++] = d ? '+' : errno == EACCES || errno == EPERM ? '-' : '?', text[len++] = '\n';
    unsigned n = 0;
    for (struct dirent *e; d && n < FOLDER_MOST && (e = readdir(d));) {
        const char *name = e->d_name;
        if (!strcmp(name, ".") || !strcmp(name, "..") || !is_name(name)) continue;
        bool folder = e->d_type == DT_DIR;
        struct stat st;
        bool known = false;
        if (asked->dated || e->d_type == DT_LNK || e->d_type == DT_UNKNOWN) {
            known = fstatat(dirfd(d), name, &st, 0) == 0;
            folder = known && S_ISDIR(st.st_mode);
        }
        size_t more = strlen(name);
        while (len + more + 32 > cap) {
            char *bigger = realloc(text, cap * 2);
            if (!bigger) goto enough;
            text = bigger, cap *= 2;
        }
        text[len++] = folder ? (folder_is_file(asked->path, name) ? 'p' : 'd') : 'f';
        // Since when it is there. Linux keeps no such time that every disk has, and the one it has goes with a new name.
#ifdef __APPLE__
        if (asked->dated) len += (size_t)snprintf(text + len, 24, "%lld\t", known ? (long long)st.st_birthtimespec.tv_sec : 0LL);
#else
        if (asked->dated) len += (size_t)snprintf(text + len, 24, "%lld\t", known ? (long long)st.st_ctim.tv_sec : 0LL);
#endif
        memcpy(text + len, name, more);
        len += more;
        text[len++] = '\n';
        n++;
    }
enough:
    if (d) closedir(d);
    pthread_mutex_lock(&g_folder.lock);
    g_folder.threads--;
    bool mine = asked->number == g_folder.wanted && text;
    if (mine) {
        free(g_folder.text);
        g_folder.text = text, g_folder.len = len, g_folder.there = true;
        pthread_cond_signal(&g_folder.read);
    }
    pthread_mutex_unlock(&g_folder.lock);
    if (mine) bloodcast_wake_loop();
    else free(text);
    free(asked);
    return NULL;
}

// Reads the folder at `path`, and with `dated` since when things are there. A newer request takes the place of an older
// one, and an empty path only ends that.
void bloodcast_list_folder(uint64_t dated, const uint8_t *path, size_t len) {
    pthread_mutex_lock(&g_folder.lock);
    uint64_t number = ++g_folder.wanted;
    free(g_folder.text);
    g_folder.text = NULL, g_folder.len = 0, g_folder.there = false;
    FolderAsked *asked = len && g_folder.threads < FOLDER_THREADS ? malloc(sizeof *asked + len + 1) : NULL;
    if (asked) {
        asked->number = number;
        asked->dated = dated != 0;
        memcpy(asked->path, path, len);
        asked->path[len] = 0;
        pthread_t thread;
        if (pthread_create(&thread, NULL, read_folder, asked) == 0) {
            pthread_detach(thread);
            g_folder.threads++;
            struct timespec until;
            clock_gettime(CLOCK_REALTIME, &until);
            until.tv_nsec += FOLDER_WAIT_NS;
            if (until.tv_nsec >= 1000000000) until.tv_sec++, until.tv_nsec -= 1000000000;
            while (!g_folder.there && pthread_cond_timedwait(&g_folder.read, &g_folder.lock, &until) == 0) {}
        } else {
            free(asked);
        }
    }
    pthread_mutex_unlock(&g_folder.lock);
}

// Writes what is in the folder, once: a line with `+`, `-` when Bloodcast may not look into it or `?` when it is none,
// then a line for each entry, with `d` for a folder, `p` for one that passes for a file and `f` for a file before its
// name. When it was asked for, the time and a tab come in between. Returns the length, or 0 while there is nothing new. When `out` is too small it only returns the length.
uint64_t bloodcast_folder(uint8_t *out, size_t cap) {
    pthread_mutex_lock(&g_folder.lock);
    size_t need = g_folder.there ? g_folder.len : 0;
    if (need && need <= cap) {
        memcpy(out, g_folder.text, need);
        free(g_folder.text);
        g_folder.text = NULL, g_folder.len = 0, g_folder.there = false;
    }
    pthread_mutex_unlock(&g_folder.lock);
    return need;
}
