// 离线（host 端）生成 littlefs 镜像，几何与运行时 esp_littlefs 完全一致，
// 用于把预格式化 + 预填充好的 assets 分区烘焙进 QEMU flash 镜像 / 真机烧写，
// 消除首次启动的 "Corrupted dir pair -> formatting" 噪声。
//
// 用法：
//   mkstorageimg [--size <bytes>] [--src <dir>] <out.img>
//
//   --size <bytes> ：assets 分区字节大小（必须，从本板 partitions.csv 推导，
//                   禁止写死常量）；block_count = size / 4096（block_size）。
//   --src  <dir>   ：把该目录（含子目录，递归）**扁平保留相对路径**写入镜像
//                   （main/assets/a/b.png -> /assets/a/b.png）。对资源类型零知识。
//                   省略或目录为空时退化为仅格式化（产出合法空 littlefs 镜像）。
//
// 几何取自 sdkconfig + esp_littlefs 分区路径默认值：
//   read_size=128  prog_size=128  block_size=4096(=CONFIG_LITTLEFS_BLOCK_SIZE)
//   cache_size=512  lookahead=128  block_cycles=512
//   LFS_DISK_VERSION 与运行时一致（CONFIG_LITTLEFS_MULTIVERSION 未开时 0x20001）

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <dirent.h>
#include <sys/stat.h>

#include "lfs.h"
#include "bd/lfs_filebd.h"

#define READ_SIZE      128
#define PROG_SIZE      128
#define BLOCK_SIZE     4096
#define CACHE_SIZE     512
#define LOOKAHEAD_SIZE 128
#define BLOCK_CYCLES   512

static const char *g_src = NULL;  // 源目录（NULL = 仅格式化）

// 递归确保 lfs 中 path 的各级父目录存在（path 为文件或目录路径，不含结尾 '/'）。
static int ensure_dir(lfs_t *lfs, const char *path) {
    char buf[2048];
    snprintf(buf, sizeof(buf), "%s", path);
    char *p = buf;
    if (p[0] == '/') p++;  // 跳过前导 '/'
    char *slash = p;
    while ((slash = strchr(slash, '/')) != NULL) {
        *slash = '\0';
        int err = lfs_mkdir(lfs, buf);
        if (err && err != LFS_ERR_EXIST) return err;
        *slash = '/';
        slash++;
    }
    return 0;
}

// 拷贝单个文件：host 路径 host_path -> lfs 路径 lfs_path（lfs_path 以 '/' 开头）。
static int copy_file(lfs_t *lfs, const char *host_path, const char *lfs_path) {
    FILE *f = fopen(host_path, "rb");
    if (!f) { perror("fopen src"); return -1; }

    // 确保父目录存在
    char dirbuf[2048];
    snprintf(dirbuf, sizeof(dirbuf), "%s", lfs_path);
    char *slash = strrchr(dirbuf, '/');
    if (slash && slash != dirbuf) {
        *slash = '\0';
        int e = ensure_dir(lfs, dirbuf);
        if (e) { fclose(f); return e; }
    }

    lfs_file_t file;
    int err = lfs_file_open(lfs, &file, lfs_path,
                            LFS_O_CREAT | LFS_O_WRONLY | LFS_O_TRUNC);
    if (err) { fclose(f); return err; }

    char buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) {
        err = lfs_file_write(lfs, &file, buf, n);
        if (err < 0) {
            fprintf(stderr, "lfs_file_write '%s' failed (容量不足?): %d\n", lfs_path, err);
            fclose(f);
            lfs_file_close(lfs, &file);
            return err;
        }
    }
    fclose(f);
    return lfs_file_close(lfs, &file);
}

// 递归遍历 host 目录，写入 lfs（扁平保留相对子路径）。lfs_base 为当前层在 lfs 中的路径。
static int walk(lfs_t *lfs, const char *host_dir, const char *lfs_base) {
    DIR *d = opendir(host_dir);
    if (!d) { perror("opendir"); return -1; }
    struct dirent *de;
    char host_path[2048];
    char lfs_path[2048];
    while ((de = readdir(d)) != NULL) {
        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) continue;
        snprintf(host_path, sizeof(host_path), "%s/%s", host_dir, de->d_name);
        snprintf(lfs_path, sizeof(lfs_path), "%s/%s", lfs_base, de->d_name);
        struct stat st;
        if (stat(host_path, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            int err = lfs_mkdir(lfs, lfs_path);
            if (err && err != LFS_ERR_EXIST) { closedir(d); return err; }
            int e = walk(lfs, host_path, lfs_path);
            if (e) { closedir(d); return e; }
        } else if (S_ISREG(st.st_mode)) {
            int e = copy_file(lfs, host_path, lfs_path);
            if (e) { closedir(d); return e; }
        }
    }
    closedir(d);
    return 0;
}

int main(int argc, char **argv) {
    const char *out = NULL;
    long size = 0;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--size") == 0 && i + 1 < argc) {
            size = strtol(argv[++i], NULL, 0);  // base 0：支持十进制与 0x 十六进制（分区表返回 0x...）
        } else if (strcmp(argv[i], "--src") == 0 && i + 1 < argc) {
            g_src = argv[++i];
        } else if (argv[i][0] != '-') {
            out = argv[i];
        }
    }
    if (!out) {
        fprintf(stderr, "usage: %s [--size <bytes>] [--src <dir>] <out.img>\n", argv[0]);
        return 2;
    }
    if (size <= 0) {
        fprintf(stderr, "error: --size <bytes> 必填（须为本板 assets 分区大小）\n");
        return 2;
    }
    if (size % BLOCK_SIZE != 0) {
        fprintf(stderr, "error: size %ld 不是 block_size(%d) 整数倍\n", size, BLOCK_SIZE);
        return 2;
    }
    long block_count = size / BLOCK_SIZE;
    long storage_size = size;

    // 先把文件清空并整体填成 0xFF，模拟"刚擦除的 flash"。
    // 必须这样做：lfs_filebd 的 erase 是 no-op，若文件里残留上一次的内容，
    // 格式化会把新数据叠写在旧数据上，产出不确定且与真实硬件不一致的镜像。
    int fd = open(out, O_RDWR | O_CREAT | O_TRUNC, 0666);
    if (fd < 0) { perror("open"); return 1; }
    unsigned char *erased = malloc(storage_size);
    if (!erased) { fprintf(stderr, "malloc failed\n"); close(fd); return 1; }
    memset(erased, 0xFF, storage_size);
    if (write(fd, erased, storage_size) != (ssize_t)storage_size) {
        perror("write"); free(erased); close(fd); return 1;
    }
    fsync(fd);
    close(fd);
    free(erased);

    struct lfs_filebd bd;
    struct lfs_filebd_config bd_cfg = {
        .read_size  = READ_SIZE,
        .prog_size  = PROG_SIZE,
        .erase_size = BLOCK_SIZE,
        .erase_count = (uint32_t)block_count,
    };
    struct lfs_config cfg = {
        .context = &bd,
        .read  = lfs_filebd_read,
        .prog  = lfs_filebd_prog,
        .erase = lfs_filebd_erase,
        .sync  = lfs_filebd_sync,
        .read_size       = READ_SIZE,
        .prog_size       = PROG_SIZE,
        .block_size      = BLOCK_SIZE,
        .block_count     = (uint32_t)block_count,
        .cache_size      = CACHE_SIZE,
        .lookahead_size  = LOOKAHEAD_SIZE,
        .block_cycles    = BLOCK_CYCLES,
        // name_max/file_max/attr_max 留 0 -> 取库默认（与运行时一致）
    };

    int err = lfs_filebd_create(&cfg, out, &bd_cfg);
    if (err) { fprintf(stderr, "lfs_filebd_create: %d\n", err); return 1; }

    lfs_t lfs;
    err = lfs_format(&lfs, &cfg);
    if (err) {
        fprintf(stderr, "lfs_format: %d\n", err);
        lfs_filebd_destroy(&cfg);
        return 1;
    }

    if (g_src && strlen(g_src) > 0) {
        struct stat st;
        if (stat(g_src, &st) != 0 || !S_ISDIR(st.st_mode)) {
            // 源目录不存在或为空 -> 仅格式化（合法空镜像），不报错（REQ-6）
            fprintf(stderr, "note: --src '%s' 不存在或非目录，产出空镜像\n", g_src);
        } else {
            err = lfs_mount(&lfs, &cfg);
            if (err) {
                fprintf(stderr, "lfs_mount: %d\n", err);
                lfs_filebd_destroy(&cfg);
                return 1;
            }
            err = walk(&lfs, g_src, "");
            if (err) {
                fprintf(stderr, "populate '%s' failed: %d\n", g_src, err);
                unlink(out);  // 失败不残留误导性的空/半镜像（AC-7）
                lfs_unmount(&lfs);
                lfs_filebd_destroy(&cfg);
                return 1;
            }
            err = lfs_unmount(&lfs);
            if (err) {
                fprintf(stderr, "lfs_unmount: %d\n", err);
                lfs_filebd_destroy(&cfg);
                return 1;
            }
        }
    }

    lfs_filebd_destroy(&cfg);
    printf("mkstorageimg: wrote %ld-byte littlefs image (disk v0x%04x) to %s\n",
           storage_size, (unsigned)LFS_DISK_VERSION, out);
    return 0;
}
