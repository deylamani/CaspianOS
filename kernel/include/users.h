#pragma once
#include <stdint.h>
void users_init(void);
int  user_is_root(void);
const char *user_name(void);
uint32_t user_uid(void);
const char *user_home(void);
int  user_check_pw(const char *pw);
void user_set_current(const char *name);
void users_save(void);
int  user_read_line(const char *prompt, char *out, int max, int hidden);
void boot_login(void);
void first_boot_setup(void);

int user_valid_name(const char *n);
const char *user_default_name(void);
int user_has_password(void);
int user_count(void);
const char *user_name_at(int i);
void user_add(const char *name, const char *pw);
void users_set_pw_cur(const char *pw);
int user_add_checked(const char *name, const char *pw);
int users_set_pw_cur_checked(const char *pw);
