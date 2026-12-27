#pragma once
int cpk_is_installed(const char *name);
int cpk_install(const char *name);
void cpk_list_installed(void);
void cpk_search(const char *term);
int cpk_remove(const char *name);
int cpk_update_one(const char *name);
int cpk_update(void);
int  cpk_repo_count(void);
int  cpk_repo_info(int idx, char *name, int nsz, char *ver, int vsz, char *desc, int dsz);
