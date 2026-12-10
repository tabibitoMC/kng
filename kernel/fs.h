#ifndef FS_H
#define FS_H
#include "viru.h"
#define FS_NAME 96
typedef struct FsNode {
    char name[FS_NAME];
    int dir;
    struct FsNode *parent, *child, *next;
    char *data;
    int size;
    int sys;
    int dev;
    int cap;
    int ro;
    void *shm;
    char *link;
    uint32_t mtime;
    struct FsNode *hl;
    int chg;
    unsigned short perm;
    int opens, dead;
    struct FsNode *hnext, *lastc;
    int nosave;
    uint32_t ver;
} FsNode;
extern int fs_track;
int fs_overlay(const uint8_t *in, int len);
extern uint32_t (*fs_now)(void);
extern void (*fs_shm_hook)(void *shm);
extern void (*fs_shm_size)(void *shm, int size);
int fs_write_at(FsNode *n, int off, const char *src, int len);
int fs_resize(FsNode *n, int size);
FsNode *fs_symlink(FsNode *dir, const char *name, const char *target);
FsNode *fs_resolve_nf(FsNode *cwd, const char *path);
void fs_node_ref(FsNode *n);
void fs_node_unref(FsNode *n);
void fs_adopt(FsNode *n, const char *data, int len);
void fs_init(void);
FsNode *fs_root(void);
FsNode *fs_find(FsNode *dir, const char *name);
FsNode *fs_mkdir(FsNode *dir, const char *name);
FsNode *fs_create(FsNode *dir, const char *name, const char *data, int len);
int fs_write(FsNode *n, const char *data, int len);
int fs_remove(FsNode *n);
FsNode *fs_resolve(FsNode *cwd, const char *path);
void fs_path(FsNode *n, char *out, int max);
int fs_list(FsNode *dir, FsNode **out, int max);
uint32_t fs_gen(void);
int fs_rename(FsNode *n, const char *name);
FsNode *fs_link(FsNode *src, FsNode *dir, const char *name);
int fs_nlink(FsNode *n);
FsNode *fs_link_id(FsNode *n);
FsNode *fs_copy(FsNode *src, FsNode *dir, const char *name);
int fs_move(FsNode *n, FsNode *dir, const char *name);
void fs_usage(int *files, int *dirs, int *bytes);
int fs_serialize(uint8_t *out, int max);
int fs_deserialize(const uint8_t *in, int len);
#endif
