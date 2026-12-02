// littlefs 文件访问全局互斥（C 接口，供 C 源文件与 C++ 裸 stdio 路径使用）。
//
// 背景（2026-10-25「移动端睡眠播放 → lfs_mlist_remove LoadProhibited 重启」）：
// littlefs 的 lfs_t 单实例**无内置线程安全**（joltwallet/littlefs 未开
// LFS_THREADSAFE），而本工程多个任务会并发访问 /assets：SleepDial::ReadAsset
// （事件任务，经 FileHandle）、theme_loader.c（裸 fopen 读）、theme_updater.cc
// （裸 fopen 写 + rename）。任两条路径并发即撕裂
// lfs 内部 mlist 链表 → 野指针 → LoadProhibited。
//
// 纪律：**所有** littlefs VFS 访问必须经本互斥串行化 —— FileHandle 的方法内部
// 自持；不经 FileHandle 的裸 stdio 路径（fopen..fclose / remove / rename 整段）
// 必须自行调用本对函数包住临界区。

#ifndef FRAMEWORK_STORAGE_FILE_LOCK_H_
#define FRAMEWORK_STORAGE_FILE_LOCK_H_

#ifdef __cplusplus
extern "C" {
#endif

// 进入 littlefs 文件访问临界区（阻塞直到获得）。
void framework_storage_file_lock(void);

// 退出临界区（与 lock 严格配对；不得在未持锁时调用）。
void framework_storage_file_unlock(void);

#ifdef __cplusplus
}
#endif

#endif  // FRAMEWORK_STORAGE_FILE_LOCK_H_
