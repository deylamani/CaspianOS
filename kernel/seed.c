#include "seed.h"
#include "kstring.h"

static int wr(const char *n, const char *s) { return fs_write(n, s, (uint32_t)strlen(s)); }

static void append(char *out, uint32_t *pos, const char *text) {
    while (*text) out[(*pos)++] = *text++;
}

static void append_uint(char *out, uint32_t *pos, uint32_t value) {
    char digits[10];
    uint32_t count = 0;
    do {
        digits[count++] = (char)('0' + value % 10);
        value /= 10;
    } while (value);
    while (count) out[(*pos)++] = digits[--count];
}

static int wr_cpk(const char *path, const char *name, const char *version,
                  const char *description, const char *payload) {
    char data[1024];
    uint32_t pos = 0, payload_size = (uint32_t)strlen(payload);
    append(data, &pos, "CPK/1\nname="); append(data, &pos, name);
    append(data, &pos, "\nversion="); append(data, &pos, version);
    append(data, &pos, "\ndescription="); append(data, &pos, description);
    append(data, &pos, "\npayload-size="); append_uint(data, &pos, payload_size);
    append(data, &pos, "\n\n");
    memcpy(data + pos, payload, payload_size);
    pos += payload_size;
    return fs_write(path, data, pos);
}

/* Build "<home>/<name>" into out (max 40 bytes); returns length or -1. */
static int home_path(char *out, const char *home, const char *name) {
    int n = 0;
    while (home && *home && n < 39) out[n++] = *home++;
    out[n++] = '/';
    while (name && *name && n < 39) out[n++] = *name++;
    out[n] = 0;
    return n;
}

static void wr_if_missing(const char *path, const char *text) {
    uint32_t sz = 0;
    if (strlen(path) > 31) return;
    if (fs_size(path, &sz) == FS_OK) return;
    (void)fs_write(path, text, (uint32_t)strlen(text));
}

/* Materialize a user's home folder tree on flat CaspianFS. Directories are
 * represented by zero-length .keep entries; the Files app derives folders
 * from the path components. Also drops a few small starter documents. */
int seed_user_home(const char *username) {
    if (!username || !username[0]) return FS_ERR_BADNAME;
    char home[24]; int h = 0;
    if (!strcmp(username, "root")) {
        const char *r = "root"; while (*r) home[h++] = *r++;
    } else {
        const char *p = "home/"; while (*p) home[h++] = *p++;
        const char *u = username; while (*u && h < 22) home[h++] = *u++;
    }
    home[h] = 0;
    static const char *const dirs[] = {
        "Desktop", "Documents", "Downloads", "Music", "Pictures", "Public", "Videos"
    };
    for (uint32_t i = 0; i < sizeof(dirs) / sizeof(dirs[0]); i++) {
        char sub[24], path[40];
        int s = 0; const char *d = dirs[i]; while (*d && s < 23) sub[s++] = *d++;
        sub[s++] = '/'; const char *k = ".keep"; while (*k) sub[s++] = *k++;
        sub[s] = 0;
        home_path(path, home, sub);
        if (strlen(path) <= 31) (void)fs_write(path, "", 0);
    }
    char path[40];
    home_path(path, home, "Documents/Welcome.txt");
    wr_if_missing(path,
        "Welcome to CaspianOS v1!\n\n"
        "This is your Documents folder. Files is a flat\n"
        "CaspianFS volume, so folders are virtual and live\n"
        "under your home directory.\n\n"
        "Try the other folders: Downloads, Music, Pictures,\n"
        "Videos, Desktop and Public.\n");
    home_path(path, home, "Downloads/README.txt");
    wr_if_missing(path, "Downloads land here.\n");
    home_path(path, home, "Music/README.txt");
    wr_if_missing(path, "Your music folder is empty.\n");
    home_path(path, home, "Pictures/README.txt");
    wr_if_missing(path, "Screenshots and pictures go here.\n");
    home_path(path, home, "Videos/README.txt");
    wr_if_missing(path, "Recorded videos go here.\n");
    home_path(path, home, "Desktop/README.txt");
    wr_if_missing(path, "Files on the desktop live in the root of CaspianFS.\n");
    return FS_OK;
}

int seed_default_fs(void) {
    int rc;
    if (!fs_mounted()) return FS_ERR_NOFS;
#define SEED_WRITE(expr) do { rc = (expr); if (rc) return rc; } while (0)
    SEED_WRITE(wr("etc/hostname", "caspian\n"));
    SEED_WRITE(wr("etc/motd", "Welcome to CaspianOS v1\n"));
    SEED_WRITE(wr("etc/os-release", "NAME=CaspianOS\nVERSION=1\nID=caspian\n"));
    SEED_WRITE(wr("etc/passwd", "root:x:0:0:/root\nuser:x:1000:1000:/home/user\n"));
    SEED_WRITE(wr("etc/shadow", "root:\nuser:\n"));
    SEED_WRITE(wr("var/cpk/installed", ""));
    SEED_WRITE(wr_cpk("cpk/hello.cpk", "hello", "1.0.0", "A small package-format example",
                      "Hello from a CaspianOS CPK package.\n"));
    SEED_WRITE(wr_cpk("cpk/notes.cpk", "notes-template", "1.2.0", "A reusable note template",
                      "Title: \nDate: \n\nNotes:\n- \n"));
    SEED_WRITE(wr_cpk("cpk/commands.cpk", "shell-reference", "1.0.0", "A quick shell command reference",
                      "Files: ls cat write append cp mv rm nano\n"
                      "System: version uname mem df uptime cpu pci drivers\n"
                      "Packages: cpk-get list|search|install|remove|update\n"));
    SEED_WRITE(seed_user_home("root"));
    SEED_WRITE(seed_user_home("user"));
    SEED_WRITE(wr("opt/.keep", ""));
    SEED_WRITE(wr("usr/bin/.keep", ""));
    SEED_WRITE(wr("p/.keep", ""));
    SEED_WRITE(wr("tmp/.keep", ""));
    SEED_WRITE(wr("Welcome.txt",
        "Welcome to CaspianOS v1!\n"
        "\n"
        "You are running a freestanding 64-bit desktop\n"
        "built from scratch: kernel, filesystem, window\n"
        "manager and applications.\n"
        "\n"
        "Things to try:\n"
        " - Double-click a desktop file to open it here\n"
        " - Right-click the desktop for file actions\n"
        " - Settings: change theme, accent and wallpaper\n"
        " - Drag a window by its title bar; double-click\n"
        "   the title bar to maximize it\n"));
    SEED_WRITE(wr("Ideas.txt",
        "Scratch pad\n"
        "\n"
        "- Try the calculator\n"
        "- Switch to the light theme\n"
        "- Pick a new wallpaper\n"
        "- Write something in Notepad\n"));
#undef SEED_WRITE
    return FS_OK;
}
