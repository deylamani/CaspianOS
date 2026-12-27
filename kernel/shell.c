#include <stdint.h>
#include <stddef.h>
#include "shell.h"
#include "console.h"
#include "keyboard.h"
#include "pit.h"
#include "pmm.h"
#include "heap.h"
#include "pci.h"
#include "io.h"
#include "kstring.h"
#include "selftest.h"
#include "ata.h"
#include "fs.h"
#include "version.h"
#include "nano.h"
#include "users.h"
#include "cpk.h"
#include "installer.h"
#include "seed.h"

#define LINE_MAX 120
#define HIST_MAX 16
#define MAXARGS  8
#define HEAP_KIB 4096

static char line[LINE_MAX];
static int len;
static char hist[HIST_MAX][LINE_MAX];
static int hist_n, hist_browse;

typedef void (*cmd_fn)(int argc, char **argv);
struct cmd { const char *name; const char *help; cmd_fn fn; };

static void cmd_help(int, char **);     static void cmd_clear(int, char **);
static void cmd_echo(int, char **);     static void cmd_version(int, char **);
static void cmd_uptime(int, char **);   static void cmd_mem(int, char **);
static void cmd_memtest(int, char **);  static void cmd_cpu(int, char **);
static void cmd_pci(int, char **);      static void cmd_drivers(int, char **);
static void cmd_calc(int, char **);
static void cmd_color(int, char **);    static void cmd_history(int, char **);
static void cmd_neofetch(int, char **);
static void cmd_ls(int, char **);       static void cmd_cat(int, char **);
static void cmd_write(int, char **);    static void cmd_append(int, char **);
static void cmd_rm(int, char **);       static void cmd_mv(int, char **);
static void cmd_cp(int, char **);       static void cmd_df(int, char **);
static void cmd_mkdir(int, char **);    static void cmd_rmdir(int, char **);
static void cmd_find(int, char **);
static void cmd_format(int, char **);


static void cmd_nano(int, char **);
static void cmd_reboot(int, char **);   static void cmd_shutdown(int, char **);
static void cmd_panic(int, char **);
static void cmd_grep(int, char **);     static void cmd_wc(int, char **);
static void cmd_head(int, char **);     static void cmd_tail(int, char **);
static void cmd_touch(int, char **);    static void cmd_stat(int, char **);
static void cmd_uname(int, char **);    static void cmd_top(int, char **);

static void cmd_whoami(int, char **);   static void cmd_id(int, char **);
static void cmd_su(int, char **);       static void cmd_sudo(int, char **);
static void cmd_passwd(int, char **);   static void cmd_login(int, char **);
static void cmd_cpkget(int, char **);   static void cmd_install(int, char **);
static void cmd_man(int, char **);      static void cmd_disk(int, char **);
static void cmd_date(int, char **);
static void cmd_setclock(int, char **);
static void cmd_sync(int, char **);
static const struct cmd cmds[] = {
    {"help",     "list commands",                          cmd_help},
    {"clear",    "clear the screen",                       cmd_clear},
    {"echo",     "print arguments",                        cmd_echo},
    {"version",  "show OS and kernel version",             cmd_version},
    {"neofetch", "system information",                     cmd_neofetch},
    {"uptime",   "time since boot",                        cmd_uptime},
    {"mem",      "physical memory and heap usage",         cmd_mem},
    {"memtest",  "rerun allocator self-tests",             cmd_memtest},
    {"cpu",      "CPU vendor and model (CPUID)",           cmd_cpu},
    {"pci",      "list PCI devices",                       cmd_pci},
    {"drivers",  "show compiled-in hardware drivers",       cmd_drivers},
    {"calc",     "calc <a> <+|-|*|/|%> <b>",               cmd_calc},
    {"color",    "color blue|green|amber|white",           cmd_color},
    {"history",  "show command history",                   cmd_history},
    {"ls",       "ls [path]: list files or directory contents", cmd_ls},
    {"cat",      "cat <file>: show a file",                cmd_cat},
    {"nano",     "nano [file]: text editor",               cmd_nano},
    {"notes",    "same as nano (Caspian Notes)",           cmd_nano},
    {"write",    "write <file> <text>: create/replace",    cmd_write},
    {"append",   "append <file> <text>: add a line",       cmd_append},
    {"cp",       "cp <from> <to>",                         cmd_cp},
    {"mv",       "mv <from> <to>: rename",                 cmd_mv},
    {"rm",       "rm <file>",                              cmd_rm},
    {"mkdir",    "mkdir [-p] <path>: create logical directories", cmd_mkdir},
    {"rmdir",    "rmdir <path>: remove an empty logical directory", cmd_rmdir},
    {"find",     "find [path] [text] or find -name TEXT", cmd_find},
    {"df",       "disk and filesystem usage",              cmd_df},
    {"grep",     "grep <text> <file>: find matching lines", cmd_grep},
    {"wc",       "wc <file>: count lines, words, bytes",   cmd_wc},
    {"head",     "head <file> [lines]: show first lines",  cmd_head},
    {"tail",     "tail <file> [lines]: show last lines",   cmd_tail},
    {"touch",    "touch <file>: create an empty file",    cmd_touch},
    {"stat",     "stat <file>: show file size",            cmd_stat},
    {"uname",    "uname [-a]: show system information",   cmd_uname},
    {"top",      "top: live system resource summary",      cmd_top},
    {"format",   "format yes: ERASE disk, make CaspianFS", cmd_format},
    {"reboot",   "restart the machine",                    cmd_reboot},
    {"shutdown", "power off (QEMU only for now)",          cmd_shutdown},
    {"panic",    "panic [gp|ud|pf|div]: crash on purpose", cmd_panic},
    {"whoami",   "print current user",                    cmd_whoami},
    {"id",       "print uid/gid",                          cmd_id},
    {"su",       "su [user]: switch user",                 cmd_su},
    {"sudo",     "sudo <cmd>: run as root",                cmd_sudo},
    {"passwd",   "change password",                        cmd_passwd},
    {"login",    "login as another user",                  cmd_login},
    {"cpk-get",  "list [installed|available], search [term], install/remove NAME, update [NAME|all]", cmd_cpkget},
    {"install-caspian", "run the installer",               cmd_install},
    {"man",      "man <cmd>: show help",                   cmd_man},
    {"disk",     "disk list|format|install",               cmd_disk},
    {"date",     "show date and time",                     cmd_date},
    {"setclock", "setclock HH:MM[:SS]: set RTC clock",      cmd_setclock},
    {"sync",     "flush disk cache to stable storage",   cmd_sync},
};
#define NCMDS (sizeof(cmds) / sizeof(cmds[0]))

static void cpuid(uint32_t leaf, uint32_t *a, uint32_t *b, uint32_t *c, uint32_t *d) {
    __asm__ volatile("cpuid" : "=a"(*a), "=b"(*b), "=c"(*c), "=d"(*d) : "a"(leaf), "c"(0));
}
static const char *cpu_brand(char *buf) {          /* buf must hold 49 bytes */
    uint32_t a, b, c, d;
    cpuid(0x80000000, &a, &b, &c, &d);
    if (a < 0x80000004) return "unknown";
    for (uint32_t i = 0; i < 3; i++) {
        cpuid(0x80000002 + i, &a, &b, &c, &d);
        memcpy(buf + 16 * i, &a, 4); memcpy(buf + 16 * i + 4, &b, 4);
        memcpy(buf + 16 * i + 8, &c, 4); memcpy(buf + 16 * i + 12, &d, 4);
    }
    buf[48] = 0;
    const char *p = buf; while (*p == ' ') p++;
    return p;
}

static int need_fs(void) {
    if (!fs_mounted()) { kprintf("%s\n", fs_strerror(FS_ERR_NOFS)); return 0; }
    return 1;
}
static void fail(int rc) { kprintf("error: %s\n", fs_strerror(rc)); }

static void cmd_help(int argc, char **argv) {
    (void)argc; (void)argv;
    for (size_t i = 0; i < NCMDS; i++) {
        kprintf("  \x1b[32m%s\x1b[0m", cmds[i].name);
        for (size_t p = strlen(cmds[i].name); p < 10; p++) kprintf(" ");
        kprintf("%s\n", cmds[i].help);
    }
}
static void cmd_clear(int argc, char **argv) { (void)argc; (void)argv; console_clear(); }
static void cmd_echo(int argc, char **argv) {
    for (int i = 1; i < argc; i++) kprintf("%s%s", i > 1 ? " " : "", argv[i]);
    kprintf("\n");
}
static void cmd_version(int argc, char **argv) {
    (void)argc; (void)argv;
    kprintf("CaspianOS v%s - Caspian Kernel (x86-64, Limine boot)\n", CASPIAN_VERSION);
}
static void cmd_uptime(int argc, char **argv) {
    (void)argc; (void)argv;
    uint64_t s = pit_ticks() / 100;
    kprintf("up %lu:%02lu:%02lu\n", s / 3600, (s / 60) % 60, s % 60);
}
static void cmd_mem(int argc, char **argv) {
    (void)argc; (void)argv;
    uint64_t usable = pmm_usable_count() * 4 / 1024, free = pmm_free_count() * 4 / 1024;
    kprintf("physical: %lu MiB usable, %lu MiB free, %lu MiB used\n", usable, free, usable - free);
    kprintf("heap:     %lu KiB free of %d KiB\n", (uint64_t)(heap_free_bytes() / 1024), HEAP_KIB);
}
static void cmd_memtest(int argc, char **argv) { (void)argc; (void)argv; memory_selftest(); }

static void cmd_cpu(int argc, char **argv) {
    (void)argc; (void)argv;
    uint32_t a, b, c, d;
    char vendor[13], brand[49];
    cpuid(0, &a, &b, &c, &d);
    memcpy(vendor, &b, 4); memcpy(vendor + 4, &d, 4); memcpy(vendor + 8, &c, 4); vendor[12] = 0;
    kprintf("vendor: %s\nmodel:  %s\n", vendor, cpu_brand(brand));
}
static void cmd_pci(int argc, char **argv) { (void)argc; (void)argv; pci_list(); }
static void cmd_drivers(int argc, char **argv) {
    (void)argc; (void)argv;
    kprintf("CaspianOS built-in x86_64 drivers\n");
    kprintf("  framebuffer   Limine RGB framebuffer (software renderer)\n");
    kprintf("  pci           PCI configuration-space enumeration\n");
    kprintf("  ata-pio       legacy primary-master ATA LBA28 polling\n");
    kprintf("  ps2-keyboard  PS/2 keyboard input (basic US map)\n");
    kprintf("  ps2-mouse     PS/2 auxiliary mouse input\n");
    kprintf("  pic           8259 legacy interrupt controller\n");
    kprintf("  pit           PIT channel 0 system tick\n");
    kprintf("  serial        COM1 diagnostic output\n");
    kprintf("Not yet supported: USB, AHCI, NVMe, Ethernet, Wi-Fi, audio, GPU acceleration.\n");
    if (ata_sector_count()) kprintf("Storage status: %s\n", ata_model());
    else kprintf("Storage status: no supported ATA disk detected\n");
}

static int parse_i64(const char *s, long long *out) {
    int neg = 0; long long v = 0;
    if (*s == '-') { neg = 1; s++; }
    if (!*s) return -1;
    for (; *s; s++) { if (*s < '0' || *s > '9') return -1; v = v * 10 + (*s - '0'); }
    *out = neg ? -v : v;
    return 0;
}
static void cmd_calc(int argc, char **argv) {
    long long a, b, r;
    if (argc != 4 || parse_i64(argv[1], &a) || parse_i64(argv[3], &b) || strlen(argv[2]) != 1) {
        kprintf("usage: calc <a> <+|-|*|/|%%> <b>   (integers)\n"); return;
    }
    switch (argv[2][0]) {
    case '+': r = a + b; break;
    case '-': r = a - b; break;
    case '*': r = a * b; break;
    case '/': if (!b) { kprintf("division by zero\n"); return; } r = a / b; break;
    case '%': if (!b) { kprintf("division by zero\n"); return; } r = a % b; break;
    default: kprintf("unknown operator '%s'\n", argv[2]); return;
    }
    kprintf("%ld\n", r);
}
static void cmd_color(int argc, char **argv) {
    if (argc == 2) {
        if (!strcmp(argv[1], "blue"))  { console_set_fg(COL_ACCENT); return; }
        if (!strcmp(argv[1], "green")) { console_set_fg(COL_GOOD);   return; }
        if (!strcmp(argv[1], "amber")) { console_set_fg(COL_WARN);   return; }
        if (!strcmp(argv[1], "white")) { console_set_fg(COL_FG);     return; }
    }
    kprintf("usage: color blue|green|amber|white\n");
}
static void cmd_history(int argc, char **argv) {
    (void)argc; (void)argv;
    for (int i = 0; i < hist_n; i++) kprintf("%3d  %s\n", i + 1, hist[i]);
}

static void nf_row(int row, const char *label) {
    static const char *logo[] = {
        "   ____   ", "  / ___|  ", " | |      ", " | |___   ", "  \\____|  ", "          " };
    console_set_fg(COL_ACCENT);
    kprintf("%s%s", logo[row < 5 ? row : 5], label);
    console_set_fg(COL_FG);
}
static void cmd_neofetch(int argc, char **argv) {
    (void)argc; (void)argv;
    char brand[49];
    uint64_t w, h; console_pixels(&w, &h);
    uint64_t s = pit_ticks() / 100;
    uint64_t usable = pmm_usable_count() * 4 / 1024;
    uint64_t used = (pmm_usable_count() - pmm_free_count()) * 4 / 1024;
    kprintf("\n");
    nf_row(0, "caspian@caspianos\n");
    nf_row(1, "OS: ");      kprintf("CaspianOS v%s x86_64\n", CASPIAN_VERSION);
    nf_row(2, "Kernel: ");  kprintf("Caspian Kernel (CK)\n");
    nf_row(3, "Uptime: ");  kprintf("%lu:%02lu:%02lu\n", s / 3600, (s / 60) % 60, s % 60);
    nf_row(4, "Shell: ");   kprintf("caspian-sh\n");
    nf_row(5, "Display: "); kprintf("%lux%lu framebuffer\n", w, h);
    nf_row(6, "CPU: ");     kprintf("%s\n", cpu_brand(brand));
    nf_row(7, "Memory: ");  kprintf("%lu MiB / %lu MiB\n", used, usable);
    nf_row(8, "Disk: ");
    if (ata_sector_count()) kprintf("%s, %lu MiB%s\n", ata_model(), (uint64_t)ata_sector_count() / 2048, fs_mounted() ? " (CaspianFS)" : " (no filesystem)");
    else kprintf("none\n");
    nf_row(9, "Theme: ");  kprintf("dark navy\n");
    nf_row(10, "");
    console_set_fg(COL_ACCENT); kprintf("### "); console_set_fg(COL_GOOD); kprintf("### ");
    console_set_fg(COL_WARN);   kprintf("### "); console_set_fg(COL_BAD);  kprintf("###");
    console_set_fg(COL_FG);     kprintf("\n\n");
}

static int valid_cfs_path(const char *path) {
    if (!path || !path[0] || strlen(path) > 31 || path[0] == '/') return 0;
    size_t part = 0;
    for (const char *p = path; ; p++) {
        if (*p == '/' || !*p) {
            size_t len = (size_t)(p - path) - part;
            const char *component = path + part;
            if (!len || (len == 1 && component[0] == '.') ||
                (len == 2 && component[0] == '.' && component[1] == '.')) return 0;
            if (!*p) break;
            part = (size_t)(p - path) + 1;
        } else if ((unsigned char)*p < 0x20 || *p == ':') {
            return 0;
        }
    }
    return 1;
}

static int path_child(const char *directory, const char *entry, char *child,
                      int *is_directory) {
    size_t prefix = strlen(directory);
    const char *rest = entry;
    if (prefix) {
        if (strncmp(entry, directory, prefix) || entry[prefix] != '/') return 0;
        rest = entry + prefix + 1;
        if (!strcmp(rest, ".keep")) return 0;
    }
    if (!rest[0]) return 0;
    const char *slash = rest;
    while (*slash && *slash != '/') slash++;
    size_t len = (size_t)(slash - rest);
    if (!len || len >= 32) return 0;
    memcpy(child, rest, len);
    child[len] = 0;
    *is_directory = *slash != 0;
    return 1;
}

static int directory_exists(const char *path) {
    if (!path[0]) return 1;
    size_t len = strlen(path);
    if (len <= 25) {
        char marker[32];
        memcpy(marker, path, len);
        memcpy(marker + len, "/.keep", 7);
        uint32_t size;
        int rc = fs_size(marker, &size);
        if (rc == FS_OK) return 1;
        if (rc != FS_ERR_NOTFOUND) return -1;
    }
    const char *entry;
    uint32_t size;
    for (int i = 0; fs_nth(i, &entry, &size) == 0; i++) {
        if (strlen(entry) > len && !strncmp(entry, path, len) && entry[len] == '/')
            return 1;
    }
    return 0;
}

static int make_directory(const char *path) {
    size_t len = strlen(path);
    char marker[32];
    memcpy(marker, path, len);
    memcpy(marker + len, "/.keep", 7);
    uint32_t size;
    int rc = fs_size(marker, &size);
    if (rc == FS_OK) return FS_ERR_EXISTS;
    if (rc != FS_ERR_NOTFOUND) return rc;
    rc = fs_size(path, &size);
    if (rc == FS_OK) return FS_ERR_EXISTS;
    if (rc != FS_ERR_NOTFOUND) return rc;
    return fs_write(marker, "", 0);
}

static int path_parent(const char *path, char *parent) {
    size_t len = strlen(path), end = len;
    while (end && path[end - 1] != '/') end--;
    if (!end) { parent[0] = 0; return 1; }
    size_t n = end - 1;
    memcpy(parent, path, n);
    parent[n] = 0;
    return 1;
}

static void cmd_ls(int argc, char **argv) {
    if (argc > 2) { kprintf("usage: ls [path]\n"); return; }
    if (!need_fs()) return;
    const char *path = argc == 2 && strcmp(argv[1], ".") ? argv[1] : "";
    if (path[0] && !valid_cfs_path(path)) {
        kprintf("ls: invalid CaspianFS path\n");
        return;
    }
    if (path[0]) {
        uint32_t file_size;
        int rc = fs_size(path, &file_size);
        if (rc == FS_OK) {
            kprintf("%8u  \x1b[36m%s\x1b[0m\n", file_size, path);
            return;
        }
        if (rc != FS_ERR_NOTFOUND) { fail(rc); return; }
    }
    int exists = directory_exists(path);
    if (exists < 0) { kprintf("ls: could not inspect directory\n"); return; }
    if (!exists) { kprintf("ls: no such file or directory: %s\n", path); return; }

    const char *entry;
    uint32_t size;
    int count = 0;
    for (int i = 0; fs_nth(i, &entry, &size) == 0; i++) {
        char child[32];
        int is_directory;
        if (!path_child(path, entry, child, &is_directory)) continue;
        if (is_directory) {
            int duplicate = 0;
            const char *previous;
            uint32_t ignored;
            for (int j = 0; j < i && fs_nth(j, &previous, &ignored) == 0; j++) {
                char prior_child[32];
                int prior_is_directory;
                if (path_child(path, previous, prior_child, &prior_is_directory) &&
                    prior_is_directory && !strcmp(child, prior_child)) {
                    duplicate = 1;
                    break;
                }
            }
            if (duplicate) continue;
            kprintf("       <DIR>  \x1b[36m%s/\x1b[0m\n", child);
        } else {
            kprintf("%8u  %s\n", size, child);
        }
        count++;
    }
    if (!count) kprintf("empty directory\n");
    else kprintf("%d item(s)\n", count);
}

static void cmd_mkdir(int argc, char **argv) {
    int parents = 0;
    const char *path;
    if (argc == 2) path = argv[1];
    else if (argc == 3 && !strcmp(argv[1], "-p")) { parents = 1; path = argv[2]; }
    else { kprintf("usage: mkdir [-p] <path>\n"); return; }
    if (!need_fs()) return;
    size_t len = strlen(path);
    if (!valid_cfs_path(path) || len > 25) {
        kprintf("mkdir: path must be valid and at most 25 characters\n");
        return;
    }

    char current[32];
    memcpy(current, path, len + 1);
    if (parents) {
        for (size_t i = 1; i <= len; i++) {
            if (current[i] != '/' && current[i] != 0) continue;
            char saved = current[i];
            current[i] = 0;
            int exists = directory_exists(current);
            if (exists < 0) { kprintf("mkdir: could not inspect directory\n"); return; }
            if (!exists) {
                char parent[32];
                path_parent(current, parent);
                if (parent[0]) {
                    int parent_exists = directory_exists(parent);
                    if (parent_exists <= 0) {
                        kprintf("mkdir: parent directory does not exist: %s\n", parent);
                        return;
                    }
                }
                int rc = make_directory(current);
                if (rc) { fail(rc); return; }
            } else {
                uint32_t file_size;
                if (fs_size(current, &file_size) == FS_OK) {
                    kprintf("mkdir: path component is a file: %s\n", current);
                    return;
                }
            }
            current[i] = saved;
        }
    } else {
        char parent[32];
        path_parent(path, parent);
        if (parent[0]) {
            int exists = directory_exists(parent);
            if (exists < 0) { kprintf("mkdir: could not inspect parent directory\n"); return; }
            if (!exists) {
                kprintf("mkdir: parent directory does not exist: %s\n", parent);
                return;
            }
        }
        int exists = directory_exists(path);
        if (exists < 0) { kprintf("mkdir: could not inspect directory\n"); return; }
        if (exists) { kprintf("mkdir: directory already exists: %s\n", path); return; }
        int rc = make_directory(path);
        if (rc) { fail(rc); return; }
    }
    kprintf("created directory: %s\n", path);
}

static void cmd_rmdir(int argc, char **argv) {
    if (argc != 2) { kprintf("usage: rmdir <path>\n"); return; }
    if (!need_fs()) return;
    size_t len = strlen(argv[1]);
    if (!valid_cfs_path(argv[1]) || len > 25) {
        kprintf("rmdir: path must be valid and at most 25 characters\n");
        return;
    }
    char marker[32];
    memcpy(marker, argv[1], len);
    memcpy(marker + len, "/.keep", 7);
    uint32_t size;
    int rc = fs_size(marker, &size);
    if (rc) { if (rc == FS_ERR_NOTFOUND) kprintf("rmdir: directory not found: %s\n", argv[1]); else fail(rc); return; }
    const char *entry;
    for (int i = 0; fs_nth(i, &entry, &size) == 0; i++) {
        if (strlen(entry) > len && !strncmp(entry, argv[1], len) && entry[len] == '/' &&
            strcmp(entry, marker)) {
            kprintf("rmdir: directory is not empty: %s\n", argv[1]);
            return;
        }
    }
    rc = fs_delete(marker);
    if (rc) fail(rc);
    else kprintf("removed directory: %s\n", argv[1]);
}

static void cmd_find(int argc, char **argv) {
    if (argc > 3) { kprintf("usage: find [path] [text]\n"); return; }
    if (!need_fs()) return;
    const char *path = "";
    const char *term = "";
    if (argc == 2) {
        if (!strcmp(argv[1], "-name")) {
            kprintf("usage: find -name <text>\n");
            return;
        }
        path = !strcmp(argv[1], ".") ? "" : argv[1];
    } else if (argc == 3 && !strcmp(argv[1], "-name")) {
        term = argv[2];
    } else if (argc == 3) {
        path = !strcmp(argv[1], ".") ? "" : argv[1];
        term = argv[2];
    }
    if (path[0] && !valid_cfs_path(path)) { kprintf("find: invalid CaspianFS path\n"); return; }
    if (path[0]) {
        uint32_t file_size;
        int rc = fs_size(path, &file_size);
        if (rc == FS_OK) {
            if (!term[0] || strstr(path, term)) kprintf("%8u  %s\n", file_size, path);
            else kprintf("0 file(s)\n");
            return;
        }
        if (rc != FS_ERR_NOTFOUND) { fail(rc); return; }
        int exists = directory_exists(path);
        if (exists < 0) { kprintf("find: could not inspect directory\n"); return; }
        if (!exists) { kprintf("find: no such directory: %s\n", path); return; }
    }
    const char *entry;
    uint32_t size;
    int count = 0;
    size_t prefix = strlen(path);
    for (int i = 0; fs_nth(i, &entry, &size) == 0; i++) {
        if (prefix && (strlen(entry) <= prefix || strncmp(entry, path, prefix) ||
                       entry[prefix] != '/')) continue;
        size_t len = strlen(entry);
        if (len >= 6 && !memcmp(entry + len - 6, "/.keep", 6)) continue;
        if (!term[0] || strstr(entry, term)) {
            kprintf("%8u  %s\n", size, entry);
            count++;
        }
    }
    kprintf("%d file(s)\n", count);
}
static void cmd_cat(int argc, char **argv) {
    if (argc != 2) { kprintf("usage: cat <file>\n"); return; }
    if (!need_fs()) return;
    uint32_t size; int rc = fs_size(argv[1], &size);
    if (rc) { fail(rc); return; }
    if (!size) return;
    uint8_t *buf = kmalloc(size);
    if (!buf) { kprintf("error: out of memory\n"); return; }
    rc = fs_read(argv[1], buf, size, NULL);
    if (rc) fail(rc);
    else { for (uint32_t i = 0; i < size; i++) kprintf("%c", buf[i]); if (buf[size - 1] != '\n') kprintf("\n"); }
    kfree(buf);
}
static char *join_args(int argc, char **argv, int from, size_t *outlen) {   /* "a b c\n" */
    size_t n = 1;
    for (int i = from; i < argc; i++) n += strlen(argv[i]) + 1;
    char *t = kmalloc(n + 1);
    if (!t) return NULL;
    size_t p = 0;
    for (int i = from; i < argc; i++) {
        size_t l = strlen(argv[i]);
        memcpy(t + p, argv[i], l); p += l;
        if (i < argc - 1) t[p++] = ' ';
    }
    t[p++] = '\n';
    *outlen = p;
    return t;
}
static void cmd_write(int argc, char **argv) {
    if (argc < 3) { kprintf("usage: write <file> <text...>\n"); return; }
    if (!need_fs()) return;
    size_t n; char *t = join_args(argc, argv, 2, &n);
    if (!t) { kprintf("error: out of memory\n"); return; }
    int rc = fs_write(argv[1], t, (uint32_t)n);
    if (rc) fail(rc);
    kfree(t);
}
static void cmd_append(int argc, char **argv) {
    if (argc < 3) { kprintf("usage: append <file> <text...>\n"); return; }
    if (!need_fs()) return;
    uint32_t old = 0; int rc = fs_size(argv[1], &old);
    if (rc && rc != FS_ERR_NOTFOUND) { fail(rc); return; }
    if (rc == FS_ERR_NOTFOUND) old = 0;
    size_t n; char *t = join_args(argc, argv, 2, &n);
    if (!t) { kprintf("error: out of memory\n"); return; }
    uint8_t *all = kmalloc(old + n);
    if (!all) { kfree(t); kprintf("error: out of memory\n"); return; }
    if (old) { rc = fs_read(argv[1], all, old, NULL); if (rc) { fail(rc); kfree(all); kfree(t); return; } }
    memcpy(all + old, t, n);
    rc = fs_write(argv[1], all, old + (uint32_t)n);
    if (rc) fail(rc);
    kfree(all); kfree(t);
}
static void cmd_rm(int argc, char **argv) {
    if (argc != 2) { kprintf("usage: rm <file>\n"); return; }
    if (!need_fs()) return;
    int rc = fs_delete(argv[1]);
    if (rc) fail(rc);
}
static void cmd_mv(int argc, char **argv) {
    if (argc != 3) { kprintf("usage: mv <from> <to>\n"); return; }
    if (!need_fs()) return;
    int rc = fs_rename(argv[1], argv[2]);
    if (rc) fail(rc);
}
static void cmd_cp(int argc, char **argv) {
    if (argc != 3) { kprintf("usage: cp <from> <to>\n"); return; }
    if (!need_fs()) return;
    uint32_t size; int rc = fs_size(argv[1], &size);
    if (rc) { fail(rc); return; }
    uint8_t *buf = kmalloc(size ? size : 1);
    if (!buf) { kprintf("error: out of memory\n"); return; }
    rc = size ? fs_read(argv[1], buf, size, NULL) : FS_OK;
    if (!rc) rc = fs_write(argv[2], buf, size);
    if (rc) fail(rc);
    kfree(buf);
}
static void cmd_df(int argc, char **argv) {
    (void)argc; (void)argv;
    if (!ata_sector_count()) { kprintf("no disk detected\n"); return; }
    kprintf("disk: %s, %lu MiB\n", ata_model(), (uint64_t)ata_sector_count() / 2048);
    if (!fs_mounted()) { kprintf("filesystem: none (run 'format yes')\n"); return; }
    uint32_t files, total, free;
    fs_stats(&files, &total, &free);
    kprintf("CaspianFS: %u file(s), %lu KiB used, %lu KiB free\n", files, (uint64_t)(total - free) / 2, (uint64_t)free / 2);
}
static void cmd_format(int argc, char **argv) {
    if (!ata_sector_count()) { kprintf("no disk detected\n"); return; }
    if (argc < 2 || strcmp(argv[1], "yes")) { kprintf("This ERASES all files on the disk. To continue run: format yes [cfs|fat32|ext2|exfat|ntfs]\n"); return; }
    if (argc >= 3 && strcmp(argv[2], "cfs")) { kprintf("format: '%s' not implemented in 0.5 (only cfs)\n", argv[2]); return; }
    int rc = fs_format();
    if (rc) { fail(rc); return; }
    rc = seed_default_fs();
    if (rc) fail(rc); else kprintf("formatted: CaspianFS ready\n");
}


/* Small POSIX-inspired file inspection commands. These operate on CaspianFS,
   not on a Unix process model or host filesystem. */
static int load_text_file(const char *name, uint8_t **out, uint32_t *size) {
    if (!need_fs()) return -1;
    int rc = fs_size(name, size);
    if (rc) { fail(rc); return -1; }
    *out = kmalloc(*size ? *size : 1);
    if (!*out) { kprintf("error: out of memory\n"); return -1; }
    if (*size) {
        rc = fs_read(name, *out, *size, NULL);
        if (rc) { fail(rc); kfree(*out); *out = NULL; return -1; }
    }
    return 0;
}
static int contains_text(const uint8_t *linep, size_t n, const char *needle) {
    size_t m = strlen(needle);
    if (!m) return 1;
    if (m > n) return 0;
    for (size_t i = 0; i + m <= n; i++)
        if (!memcmp(linep + i, needle, m)) return 1;
    return 0;
}
static void cmd_grep(int argc, char **argv) {
    if (argc != 3) { kprintf("usage: grep <text> <file>\n"); return; }
    uint8_t *data; uint32_t size;
    if (load_text_file(argv[2], &data, &size)) return;
    uint32_t start = 0, line_no = 1, matches = 0;
    for (uint32_t i = 0; i <= size; i++) {
        if (i == size || data[i] == '\n') {
            if (contains_text(data + start, i - start, argv[1])) {
                kprintf("%u: ", line_no);
                for (uint32_t j = start; j < i; j++) kprintf("%c", data[j]);
                kprintf("\n"); matches++;
            }
            start = i + 1; line_no++;
        }
    }
    kprintf("%u matching line(s)\n", matches);
    kfree(data);
}
static void cmd_wc(int argc, char **argv) {
    if (argc != 2) { kprintf("usage: wc <file>\n"); return; }
    uint8_t *data; uint32_t size;
    if (load_text_file(argv[1], &data, &size)) return;
    uint32_t lines = 0, words = 0; int in_word = 0;
    for (uint32_t i = 0; i < size; i++) {
        uint8_t c = data[i];
        if (c == '\n') lines++;
        if (c == ' ' || c == '\n' || c == '\t' || c == '\r') in_word = 0;
        else if (!in_word) { words++; in_word = 1; }
    }
    kprintf("%u lines  %u words  %u bytes  %s\n", lines, words, size, argv[1]);
    kfree(data);
}
static int line_count_arg(const char *s, uint32_t *out) {
    uint32_t n = 0;
    if (!*s) return -1;
    for (; *s; s++) {
        if (*s < '0' || *s > '9') return -1;
        uint32_t digit = (uint32_t)(*s - '0');
        if (n > (10000 - digit) / 10) return -1;
        n = n * 10 + digit;
    }
    *out = n; return 0;
}
static void print_file_lines(const uint8_t *data, uint32_t size, uint32_t first, uint32_t last) {
    uint32_t line_no = 0, start = 0;
    for (uint32_t i = 0; i <= size; i++) {
        if (i == size || data[i] == '\n') {
            if (line_no >= first && line_no < last) {
                for (uint32_t j = start; j < i; j++) kprintf("%c", data[j]);
                kprintf("\n");
            }
            line_no++; start = i + 1;
        }
    }
}
static void cmd_head(int argc, char **argv) {
    uint32_t n = 10;
    if (argc < 2 || argc > 3 || (argc == 3 && line_count_arg(argv[2], &n))) {
        kprintf("usage: head <file> [lines]\n"); return;
    }
    uint8_t *data; uint32_t size;
    if (load_text_file(argv[1], &data, &size)) return;
    print_file_lines(data, size, 0, n);
    kfree(data);
}
static void cmd_tail(int argc, char **argv) {
    uint32_t n = 10;
    if (argc < 2 || argc > 3 || (argc == 3 && line_count_arg(argv[2], &n))) {
        kprintf("usage: tail <file> [lines]\n"); return;
    }
    uint8_t *data; uint32_t size;
    if (load_text_file(argv[1], &data, &size)) return;
    uint32_t total = 0;
    for (uint32_t i = 0; i < size; i++) if (data[i] == '\n') total++;
    if (size && data[size - 1] != '\n') total++;
    print_file_lines(data, size, total > n ? total - n : 0, total);
    kfree(data);
}
static void cmd_touch(int argc, char **argv) {
    if (argc != 2) { kprintf("usage: touch <file>\n"); return; }
    if (!need_fs()) return;
    uint32_t size;
    int rc = fs_size(argv[1], &size);
    if (!rc) { kprintf("touch: file already exists: %s\n", argv[1]); return; }
    if (rc != FS_ERR_NOTFOUND) { fail(rc); return; }
    rc = fs_write(argv[1], "", 0);
    if (rc) fail(rc);
}
static void cmd_stat(int argc, char **argv) {
    if (argc != 2) { kprintf("usage: stat <file>\n"); return; }
    if (!need_fs()) return;
    uint32_t size;
    int rc = fs_size(argv[1], &size);
    if (rc) { fail(rc); return; }
    kprintf("  File: %s\n  Size: %u bytes\n  Type: regular file (CaspianFS)\n", argv[1], size);
}
static void cmd_uname(int argc, char **argv) {
    if (argc > 2 || (argc == 2 && strcmp(argv[1], "-a"))) {
        kprintf("usage: uname [-a]\n"); return;
    }
    if (argc == 1) kprintf("CaspianOS\n");
    else kprintf("CaspianOS caspian x86_64 Caspian-Kernel %s\n", CASPIAN_VERSION);
}
static void cmd_top(int argc, char **argv) {
    (void)argv;
    if (argc != 1) { kprintf("usage: top\n"); return; }
    uint64_t usable = pmm_usable_count() * 4 / 1024;
    uint64_t free = pmm_free_count() * 4 / 1024;
    uint64_t seconds = pit_ticks() / 100;
    kprintf("CaspianOS resource monitor (no process scheduler yet)\n");
    kprintf("Uptime: %lu:%02lu:%02lu\n", seconds / 3600, (seconds / 60) % 60, seconds % 60);
    kprintf("RAM:    %lu MiB used / %lu MiB usable (%lu MiB free)\n", usable - free, usable, free);
    kprintf("Heap:   %lu KiB free / %d KiB\n", (uint64_t)(heap_free_bytes() / 1024), HEAP_KIB);
    kprintf("Disk:   ");
    if (ata_sector_count()) kprintf("%s (%lu MiB)\n", ata_model(), (uint64_t)ata_sector_count() / 2048);
    else kprintf("not detected\n");
    kprintf("Tasks:  unavailable (process scheduler not implemented)\n");
}

static void cmd_reboot(int argc, char **argv) {
    (void)argc; (void)argv;
    kprintf("Rebooting...\n");
    ata_flush();
    outb(0x64, 0xFE);                                    /* keyboard-controller reset line */
    struct { uint16_t l; uint64_t b; } __attribute__((packed)) z = {0, 0};
    __asm__ volatile("lidt %0; int3" : : "m"(z));        /* fallback: force a triple fault */
    for (;;) __asm__ volatile("hlt");
}
static void cmd_shutdown(int argc, char **argv) {
    (void)argc; (void)argv;
    kprintf("Powering off...\n");
    ata_flush();
    outw(0x604, 0x2000);                                 /* QEMU (ACPI PM) */
    outw(0xB004, 0x2000);                                /* older QEMU/Bochs */
    outw(0x4004, 0x3400);                                /* VirtualBox */
    __asm__ volatile("cli");
    console_set_fg(COL_WARN);
    kprintf("Hardware power-off is not implemented yet (needs ACPI). It is safe to power off now.\n");
    for (;;) __asm__ volatile("hlt");
}
static void cmd_panic(int argc, char **argv) {
    const char *kind = argc > 1 ? argv[1] : "gp";
    kprintf("Triggering '%s' exception...\n", kind);
    if (!strcmp(kind, "ud")) __asm__ volatile("ud2");
    else if (!strcmp(kind, "pf")) { volatile int *p = (volatile int *)0; *p = 1; }
    else if (!strcmp(kind, "div")) __asm__ volatile("xorl %%edx, %%edx; movl $1, %%eax; xorl %%ecx, %%ecx; divl %%ecx" ::: "eax", "ecx", "edx");
    else __asm__ volatile("mov $0x1234, %%ax; mov %%ax, %%ds" ::: "ax");
}

static void (*kprintf_sink)(char) = 0;
void shell_set_sink(void (*fn)(char)) { kprintf_sink = fn; }

static int parse_args(char *buf, char **argv) {
    size_t read = 0, write = 0;
    int argc = 0;
    while (buf[read]) {
        while (buf[read] == ' ' || buf[read] == '\t') read++;
        if (!buf[read]) break;
        if (argc == MAXARGS) return -2;

        argv[argc++] = buf + write;
        char quote = 0;
        while (buf[read]) {
            char c = buf[read];
            if (c == '\\' && quote != '\'' && buf[read + 1]) {
                read++;
                buf[write++] = buf[read++];
            } else if (quote) {
                if (c == quote) read++;
                else buf[write++] = buf[read++];
                if (c == quote) quote = 0;
            } else if (c == '\'' || c == '"') {
                quote = c;
                read++;
            } else if (c == ' ' || c == '\t') {
                break;
            } else {
                buf[write++] = buf[read++];
            }
        }
        if (quote) return -1;
        if (buf[read]) read++;
        buf[write++] = 0;
    }
    if (!argc) return 0;
    return argc;
}

static int dispatch_argv(int argc, char **argv) {
    for (size_t i = 0; i < NCMDS; i++)
        if (!strcmp(argv[0], cmds[i].name)) { cmds[i].fn(argc, argv); return 0; }
    kprintf("unknown command: %s (try 'help')\n", argv[0]);
    return -1;
}

static void report_parse_error(int rc) {
    if (rc == -1) kprintf("syntax error: unmatched quote\n");
    else if (rc == -2) kprintf("too many arguments (maximum %d)\n", MAXARGS - 1);
}

int shell_dispatch(const char *cmdline) {
    char buf[LINE_MAX];
    char *argv[MAXARGS];
    size_t n = 0;
    while (cmdline[n] && n < LINE_MAX - 1) { buf[n] = cmdline[n]; n++; }
    buf[n] = 0;
    int argc = parse_args(buf, argv);
    if (argc < 0) { report_parse_error(argc); return -1; }
    if (!argc) return 0;
    return dispatch_argv(argc, argv);
}

static void execute(void) {
    char buf[LINE_MAX];
    char *argv[MAXARGS];
    memcpy(buf, line, (size_t)len + 1);
    int argc = parse_args(buf, argv);
    if (argc < 0) { report_parse_error(argc); return; }
    if (!argc) return;
    dispatch_argv(argc, argv);
}

static void prompt(void) {
    uint32_t old = console_get_fg();
    console_set_fg(COL_ACCENT); kprintf("caspian");
    console_set_fg(old);        kprintf("> ");
}

static void hist_add(void) {
    if (!len) return;
    if (hist_n && !strcmp(hist[hist_n - 1], line)) return;
    if (hist_n == HIST_MAX) { memmove(hist[0], hist[1], (HIST_MAX - 1) * LINE_MAX); hist_n--; }
    memcpy(hist[hist_n++], line, (size_t)len + 1);
}

/* ---------- line editing + tab completion ---------- */

static void cmd_nano(int argc, char **argv) {
    if (argc > 2) { kprintf("usage: nano [file]\n"); return; }
    if (!need_fs()) return;
    int rc = nano_edit(argc == 2 ? argv[1] : NULL);
    if (rc) fail(rc);
}
static int cursor, pc, pr, slen;
#define PLEN 9

static void cur_draw(void) {
    /* inverted block at cursor cell, do NOT move real cx */
    int c = pc + PLEN + cursor;
    uint32_t f = console_get_fg(), g = console_get_bg();
    if (cursor < len)
        console_cell(c, pr, line[cursor], g, f);
    else
        console_cell(c, pr, ' ', f, g);
}

static void sync_cx(void) {
    /* put console's real cursor at end-of-line position for typing */
    console_set_pos(pc + PLEN + len, pr);
}

static void anc(void) {
    int c, r; console_get_pos(&c, &r);
    pc = c - PLEN; pr = r; slen = 0; cur_draw();
    sync_cx();
}

static void rd(void) {
    console_putc('\r'); prompt();
    int c, r; console_get_pos(&c, &r);
    pc = c - PLEN; pr = r;
    for (int i = 0; i < len; i++) console_putc(line[i]);
    for (int i = len; i < slen; i++) console_putc(' ');
    slen = len;
    cur_draw();
    /* keep real cx at END of line so typing always appends correctly */
    console_set_pos(pc + PLEN + len, pr);
}

static void ins(char ch) {
    if (len >= LINE_MAX - 1) return;
    if (cursor == len) {
        line[len++] = ch; line[len] = 0; cursor = len;
        console_putc(ch); slen = len; cur_draw();
        console_set_pos(pc + PLEN + len, pr);
        return;
    }
    for (int i = len; i > cursor; i--) line[i] = line[i - 1];
    line[cursor++] = ch; len++; line[len] = 0;
    rd();
}

static void db(void) {
    if (!cursor) return;
    for (int i = cursor - 1; i < len - 1; i++) line[i] = line[i + 1];
    cursor--; len--; line[len] = 0; rd();
}

static void df(void) {
    if (cursor >= len) return;
    for (int i = cursor; i < len - 1; i++) line[i] = line[i + 1];
    len--; line[len] = 0; rd();
}

static void hl(const char *x) {
    len = 0; cursor = 0;
    while (*x && len < LINE_MAX - 1) line[len++] = *x++;
    line[len] = 0; cursor = len; rd();
}

void shell_run(void) {
    console_cursor(0);
    prompt(); anc();
    for (;;) {
        int k = kb_getkey();
        if (k < 0) { __asm__ volatile("hlt"); continue; }
        if (k == '\n') {
            for (int i = cursor; i < len; i++) console_putc(line[i]);
            console_putc('\n'); line[len] = 0; hist_add(); execute();
            len = 0; cursor = 0; hist_browse = 0; slen = 0;
            prompt(); anc();
        } else if (k == '\b' || k == 127) { db();
        } else if (k == KEY_DEL) { df();
        } else if (k == KEY_LEFT) { if (cursor) { cursor--; rd(); }
        } else if (k == KEY_RIGHT) { if (cursor < len) { cursor++; rd(); }
        } else if (k == KEY_HOME) { if (cursor) { cursor = 0; rd(); }
        } else if (k == KEY_END) { if (cursor < len) { cursor = len; rd(); }
        } else if (k == KEY_UP) { if (hist_browse < hist_n) { hist_browse++; hl(hist[hist_n - hist_browse]); }
        } else if (k == KEY_DOWN) { if (hist_browse) { hist_browse--; hl(hist_browse ? hist[hist_n - hist_browse] : ""); }
        } else if (k == '\t') {
            int ts = len; while (ts > 0 && line[ts - 1] != ' ') ts--;
            int tl = len - ts; const char *m[64]; int n = 0;
            if (ts == 0) {
                for (size_t i = 0; i < NCMDS && n < 64; i++) {
                    if ((int)strlen(cmds[i].name) < tl) continue;
                    int ok = 1;
                    for (int j = 0; j < tl; j++)
                        if (cmds[i].name[j] != line[ts + j]) { ok = 0; break; }
                    if (ok) m[n++] = cmds[i].name;
                }
            } else if (need_fs()) {
                const char *fn; uint32_t fz;
                for (int i = 0; fs_nth(i, &fn, &fz) == 0 && n < 64; i++) {
                    if ((int)strlen(fn) < tl) continue;
                    int ok = 1;
                    for (int j = 0; j < tl; j++)
                        if (fn[j] != line[ts + j]) { ok = 0; break; }
                    if (ok) m[n++] = fn;
                }
            }
            if (n == 1) {
                int nl = (int)strlen(m[0]);
                if (ts + nl <= LINE_MAX - 1) {
                    len = ts;
                    for (int i = 0; i < nl; i++) line[len++] = m[0][i];
                    line[len] = 0; cursor = len; rd();
                }
            } else if (n > 1) {
                for (int i = cursor; i < len; i++) console_putc(line[i]);
                console_putc('\n');
                for (int i = 0; i < n; i++) {
                    kprintf("  %s", m[i]);
                    for (size_t q = strlen(m[i]); q < 14; q++) kprintf(" ");
                    if ((i + 1) % 4 == 0) kprintf("\n");
                }
                if (n % 4) kprintf("\n");
                prompt();
                for (int i = 0; i < len; i++) console_putc(line[i]);
                anc();
            }
        } else if (k >= 32 && k < 127) { ins((char)k); }
    }
}


static void cmd_whoami(int argc, char **argv) { (void)argc; (void)argv; kprintf("%s\n", user_name()); }
static void cmd_id(int argc, char **argv) { (void)argc; (void)argv; kprintf("uid=%u(%s) gid=%u\n", user_uid(), user_name(), user_uid()); }
static void cmd_login(int argc, char **argv) {
    (void)argc; (void)argv;
    char n[16], pw[32];
    user_read_line("login: ", n, 16, 0);
    if (!n[0]) { n[0]='r'; n[1]='o'; n[2]='o'; n[3]='t'; n[4]=0; }
    if (strcmp(n, "root") && strcmp(n, "user")) { kprintf("login incorrect\n"); return; }
    user_set_current(n);
    user_read_line("password: ", pw, 32, 1);
    if (!user_check_pw(pw)) { kprintf("login incorrect\n"); user_set_current("root"); }
}
static void cmd_su(int argc, char **argv) {
    const char *t = argc > 1 ? argv[1] : "root";
    if (strcmp(t, "root") && strcmp(t, "user")) { kprintf("su: unknown user %s\n", t); return; }
    char pw[32];
    user_read_line("Password: ", pw, 32, 1);
    const char *old = user_name();
    char oldbuf[16]; int i=0; while (old[i] && i<15) { oldbuf[i]=old[i]; i++; } oldbuf[i]=0;
    user_set_current(t);
    if (!user_check_pw(pw)) { kprintf("su: incorrect password\n"); user_set_current(oldbuf); return; }
    kprintf("now %s\n", user_name());
}
static void cmd_sudo(int argc, char **argv) {
    if (argc < 2) { kprintf("usage: sudo <command> [args]\n"); return; }
    if (!user_is_root()) {
        char pw[32];
        kprintf("[sudo] password for %s: ", user_name());
        user_read_line("", pw, 32, 1);
        if (!user_check_pw(pw)) { kprintf("sudo: incorrect password\n"); return; }
    }
    dispatch_argv(argc - 1, argv + 1);
}
static void cmd_passwd(int argc, char **argv) {
    (void)argc; (void)argv;
    char a[32], b[32], c[32];
    user_read_line("current password: ", a, 32, 1);
    if (!user_check_pw(a)) { kprintf("passwd: incorrect password\n"); return; }
    user_read_line("new password: ", b, 32, 1);
    user_read_line("confirm: ", c, 32, 1);
    if (strcmp(b, c)) { kprintf("passwd: mismatch\n"); return; }
    extern void users_set_pw_cur(const char *pw);
    users_set_pw_cur(b);
    kprintf("password updated\n");
}
static void cmd_cpkget(int argc, char **argv) {
    if (argc == 1 || (argc == 2 && !strcmp(argv[1], "list"))) {
        cpk_list_installed();
    } else if (argc == 3 && !strcmp(argv[1], "list") &&
               !strcmp(argv[2], "available")) {
        cpk_search("");
    } else if (argc == 3 && !strcmp(argv[1], "list") &&
               !strcmp(argv[2], "installed")) {
        cpk_list_installed();
    } else if (!strcmp(argv[1], "search") && argc <= 3) {
        cpk_search(argc == 3 ? argv[2] : "");
    } else if (!strcmp(argv[1], "install") && argc == 3) {
        cpk_install(argv[2]);
    } else if (!strcmp(argv[1], "remove") && argc == 3) {
        cpk_remove(argv[2]);
    } else if (!strcmp(argv[1], "update") && argc == 2) {
        cpk_update();
    } else if (!strcmp(argv[1], "update") && argc == 3 &&
               !strcmp(argv[2], "all")) {
        cpk_update();
    } else if (!strcmp(argv[1], "update") && argc == 3) {
        cpk_update_one(argv[2]);
    } else {
        kprintf("usage: cpk-get list [installed|available] | search [term] | "
                "install NAME | remove NAME | update [NAME|all]\n");
    }
}
static void cmd_install(int argc, char **argv) { (void)argc; (void)argv; installer_run(); }
static void cmd_man(int argc, char **argv) {
    if (argc != 2) { kprintf("usage: man <command>\n"); return; }
    for (size_t i = 0; i < NCMDS; i++)
        if (!strcmp(argv[1], cmds[i].name)) { kprintf("%s - %s\n", cmds[i].name, cmds[i].help); return; }
    kprintf("man: no entry for %s\n", argv[1]);
}
static void cmd_disk(int argc, char **argv) {
    if (argc < 2) { kprintf("usage: disk list|format|install\n"); return; }
    if (!strcmp(argv[1], "list")) {
        if (!ata_sector_count()) kprintf("no disk\n");
        else kprintf("disk0: %s, %lu MiB\n", ata_model(), (uint64_t)ata_sector_count() / 2048);
    } else if (!strcmp(argv[1], "format")) {
        int rc = fs_format();
        if (!rc) rc = seed_default_fs();
        if (rc) fail(rc); else kprintf("formatted\n");
    } else if (!strcmp(argv[1], "install")) installer_run();
    else kprintf("usage: disk list|format|install\n");
}

static void cmd_date(int argc, char **argv) {
    (void)argc; (void)argv;
    char d[12], t[9];
    console_read_date(d); console_read_clock(t);
    kprintf("%s %s\n", d, t);
}
static int two_digit(const char *s) {
    if (!s || s[0] < '0' || s[0] > '9' || s[1] < '0' || s[1] > '9') return -1;
    return (s[0] - '0') * 10 + (s[1] - '0');
}
static void cmd_setclock(int argc, char **argv) {
    if (argc != 2) { kprintf("usage: setclock HH:MM[:SS]\n"); return; }
    const char *s = argv[1];
    int h = two_digit(s); if (h < 0 || s[2] != ':') { kprintf("usage: setclock HH:MM[:SS]\n"); return; }
    int m = two_digit(s + 3); if (m < 0) { kprintf("usage: setclock HH:MM[:SS]\n"); return; }
    int sec = 0;
    if (s[5] == ':') { sec = two_digit(s + 6); if (sec < 0) { kprintf("bad seconds\n"); return; } }
    if (h > 23 || m > 59 || sec > 59) { kprintf("out of range\n"); return; }
    console_set_clock(h, m, sec);
    char t[9]; console_read_clock(t);
    kprintf("clock set to %s\n", t);
}

static void cmd_sync(int argc, char **argv) {
    (void)argc; (void)argv;
    extern int ata_flush(void);
    if (ata_flush() == 0) kprintf("synced\n");
    else kprintf("sync failed\n");
}
