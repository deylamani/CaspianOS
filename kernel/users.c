#include <stdint.h>
#include <stddef.h>
#include "users.h"
#include "console.h"
#include "keyboard.h"
#include "kstring.h"
#include "fs.h"
#include "seed.h"
#include "installer.h"

#define MAX_USERS 8
struct user_entry { char name[16]; char pw[32]; int has_pw; };
static struct user_entry users[MAX_USERS];
static int nusers;
static int cur_idx;

static int find_user(const char *name) {
    if (!name) return -1;
    for (int i = 0; i < nusers; i++)
        if (!strcmp(users[i].name, name)) return i;
    return -1;
}
static void add_user_raw(const char *name, const char *pw) {
    if (!name || !name[0]) return;
    int idx = find_user(name);
    if (idx < 0) {
        if (nusers >= MAX_USERS) return;
        idx = nusers++;
        int i=0; while (name[i] && i<15) { users[idx].name[i]=name[i]; i++; } users[idx].name[i]=0;
    }
    int i=0; while (pw && pw[i] && i<31) { users[idx].pw[i]=pw[i]; i++; } users[idx].pw[i]=0;
    users[idx].has_pw = users[idx].pw[0] != 0;
}
static void rd_file(const char *name, char *buf, int max) {
    buf[0]=0;
    uint32_t sz=0;
    if (!fs_mounted() || fs_size(name,&sz) || sz==0 || (int)sz>=max) return;
    fs_read(name,(uint8_t*)buf,sz,NULL); buf[sz]=0;
}
static void load_users(void) {
    nusers=0;
    add_user_raw("root","");
    char buf[512]; rd_file("etc/shadow", buf, sizeof buf);
    char *p = buf;
    while (*p) {
        char *nl = p; while (*nl && *nl!='\n') nl++;
        char save = *nl; *nl = 0;
        char *c = p; while (*c && *c!=':') c++;
        if (*c) { *c=0; add_user_raw(p, c+1); }
        *nl = save;
        if (!save) break;
        p = nl+1;
    }
    cur_idx = find_user("root");
    if (cur_idx < 0) cur_idx = 0;
}

int user_read_line(const char *p, char *out, int max, int hidden) {
    kprintf("%s", p); console_present_all();
    int n = 0;
    for (;;) {
        int k = kb_getkey();
        if (k<0) { __asm__ volatile("hlt"); continue; }
        if (k=='\n') { kprintf("\n"); console_present_all(); out[n]=0; return 0; }
        if (k=='\b') { if (n) { n--; if (!hidden) kprintf("\b \b"); } console_present_all(); continue; }
        if (k>=32 && k<127 && n<max-1) { out[n++]=(char)k; kprintf("%c", hidden?'*':(char)k); console_present_all(); }
    }
}

static int users_save_checked(void) {
    if (!fs_mounted()) return FS_ERR_NOFS;
    char buf[512]; int p=0;
    for (int i=0;i<nusers;i++) {
        const char *n = users[i].name; while (*n && p<500) buf[p++]=*n++;
        buf[p++]=':';
        const char *w = users[i].pw; while (*w && p<500) buf[p++]=*w++;
        buf[p++]='\n';
    }
    buf[p]=0;
    return fs_write("etc/shadow", buf, (uint32_t)p);
}
void users_save(void) { (void)users_save_checked(); }

void users_init(void) { load_users(); }
int user_is_root(void) { if (cur_idx<0||cur_idx>=nusers) return 0; return !strcmp(users[cur_idx].name,"root"); }
const char *user_name(void) { if (cur_idx<0||cur_idx>=nusers) return "root"; return users[cur_idx].name; }
uint32_t user_uid(void) { return user_is_root()?0:1000; }
const char *user_home(void) {
    if (user_is_root()) return "/root";
    static char home[32];
    home[0]='/'; home[1]='h'; home[2]='o'; home[3]='m'; home[4]='e'; home[5]='/';
    const char *n = user_name(); int i=0; while (n[i] && i<24) { home[6+i]=n[i]; i++; }
    home[6+i]=0; return home;
}
int user_check_pw(const char *pw) {
    if (cur_idx<0||cur_idx>=nusers) return 0;
    if (!users[cur_idx].has_pw) return 1;
    if (!pw) return 0;
    return !strcmp(users[cur_idx].pw, pw);
}
void user_set_current(const char *name) { int idx=find_user(name); if (idx>=0) cur_idx=idx; }
int user_valid_name(const char *n) { return find_user(n) >= 0; }
int user_count(void) { return nusers; }
const char *user_name_at(int i) { if (i<0||i>=nusers) return ""; return users[i].name; }
int user_has_password(void) { if (cur_idx<0||cur_idx>=nusers) return 0; return users[cur_idx].has_pw; }

int users_set_pw_cur_checked(const char *pw) {
    if (cur_idx<0||cur_idx>=nusers) return FS_ERR_NOTFOUND;
    struct user_entry saved = users[cur_idx];
    int i=0; while (pw && pw[i] && i<31) { users[cur_idx].pw[i]=pw[i]; i++; } users[cur_idx].pw[i]=0;
    users[cur_idx].has_pw = users[cur_idx].pw[0]!=0;
    int rc = users_save_checked();
    if (rc) users[cur_idx] = saved;
    return rc;
}
void users_set_pw_cur(const char *pw) { (void)users_set_pw_cur_checked(pw); }
int user_add_checked(const char *name, const char *pw) {
    if (!name || !name[0]) return FS_ERR_BADNAME;
    int old_count = nusers;
    int old_idx = find_user(name);
    struct user_entry saved;
    if (old_idx >= 0) saved = users[old_idx];
    add_user_raw(name, pw);
    int idx = find_user(name);
    if (idx < 0) return FS_ERR_FULL;
    int rc = users_save_checked();
    if (rc) {
        if (old_idx >= 0) users[old_idx] = saved;
        else nusers = old_count;
    } else if (old_idx < 0) {
        (void)seed_user_home(name);
    }
    return rc;
}
void user_add(const char *name, const char *pw) { (void)user_add_checked(name, pw); }
const char *user_default_name(void) { return "user"; }
void boot_login(void) { users_init(); }

void first_boot_setup(void) {
    user_set_current("root");
    char a[32], b[32], c[32], d[32];
    kprintf("\n== CaspianOS v1 first boot setup ==\n\n");
    for (;;) {
        user_read_line("root password: ", a, 32, 1);
        if (!a[0]) { kprintf("password cannot be empty\n"); continue; }
        user_read_line("confirm: ", b, 32, 1);
        if (!strcmp(a,b)) break;
        kprintf("passwords do not match, try again\n");
    }
    users_set_pw_cur(a);

    user_read_line("\ncreate user (name, empty=skip): ", c, 32, 0);
    if (c[0] && strcmp(c, "root")) {
        for (;;) {
            user_read_line("user password: ", a, 32, 1);
            if (!a[0]) { kprintf("password cannot be empty\n"); continue; }
            user_read_line("confirm: ", d, 32, 1);
            if (!strcmp(a,d)) break;
            kprintf("passwords do not match, try again\n");
        }
        user_add(c, a);
    }
    kprintf("\nsetup complete. You can log in now.\n\n");
    console_present_all();
}
