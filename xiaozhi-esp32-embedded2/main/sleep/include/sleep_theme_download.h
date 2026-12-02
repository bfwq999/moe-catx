// 睡眠主题包运行期下载器（sleep 组件，T-22 / T-4 / spec F-1 AC-9~AC-13 / embedded2-api §1.14）。
//
// 职责：把服务端托管的**主题包容器**（单文件 `sleep_<scene>.sltp`，格式 SLTP v1）下载到
// 设备 assets 分区的备用槽（双槽热替换），整包校验 + 解包（底图 / 动画资源 / 场景定义）
// 通过后翻 NVS 活动槽并回调告知调用方（热替换生效）。
//
// 纪律（对齐数字人 theme_updater / 时钟 clock_updater 既有范式）：
//   · HTTP 全程不持文件锁，4KB 分块流式写盘；每个触碰 lfs 的 stdio 调用单独加锁；
//   · 运行期禁止 mkdir（littlefs VFS 下会触发 assert），槽目录由出厂镜像预置；
//   · 失败一律保持原活动槽不动（不翻槽），旧主题继续可用；
//   · 下载在共享 worker（app::SharedDownloadService）执行，栈锁片内——PSRAM 栈任务
//     访问 flash 写 littlefs 会 assert。
//
// 下载地址来源（20261105 纠正）：一律由睡眠下发 URL 权威给出（self.sleep.start 随调
// 下发的 theme_pack_url 容器绝对直链 / 服务端主动推送的完整直链），设备零拼装、不依赖
// CONFIG_OTA_URL 固定基址；无下发地址时纯时钟兜底、不发起任何下载。清单仅用于动态枚举
// （由 self.sleep.start 随调下发的 list_url 拉取），不用于拼装下载地址。

#ifndef SLEEP_THEME_DOWNLOAD_H_
#define SLEEP_THEME_DOWNLOAD_H_

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include <network_interface.h>  // ::NetworkInterface（板级网络接口，esp-ml307）

namespace app {

class SleepThemeDownloader {
 public:
  static SleepThemeDownloader& GetInstance();

  // 注入板级网络接口（由应用装配侧现取：board->GetNetwork()->GetNetworkInterface()）
  void SetNetworkInterface(::NetworkInterface* net_if) { net_if_ = net_if; }


  // 活动槽（NVS sleep_theme_slot；缺失取 0）
  int ActiveSlot();
  void SetActiveSlot(int slot);

  // 槽内是否已有该场景底图（/assets/sleep/<slot>/sleep_<scene>.jpg）
  bool HasSceneAsset(int slot, const std::string& scene);


  // 确保指定**完整地址**的主题包容器就位（服务端主动推送入口）：
  //   url 指向容器本体（如 .../xiaozhi/sleep/download/rain/sleep_rain.sltp），
  //   scene 为该容器对应的主题 id（用于落盘文件名与翻槽后的枚举）。
  //   受理后后台下载（不阻塞调用方），完成后回调(true/false)。
  void EnsureSceneFromUrl(const std::string& url, const std::string& scene,
                          std::function<void(bool)> done);

  // OTA 下发的真实用户登录态（AC-12）：清单 / 下载两处 HTTP 请求据此加 Bearer 头；
  // 与设备 WS 的 HMAC token 双凭据并存、互不通用。空串表示未绑定 / 旧服务端未下发。
  void SetUserToken(const std::string& token) { user_token_ = token; }

  // 拉取服务端睡眠清单并解析入全局缓存（T-9，20261105 纠正）：GET <list_url>
  //   （list_url 由 self.sleep.start 随调下发的绝对地址）；清单接口已收口到统一鉴权
  //   中间件（用户 CHK-5：不加白名单），必须携带真实登录态。仅用于动态枚举
  //   （Next/Discover），不再拼装下载地址。失败返回 false。
  bool FetchThemeList(const std::string& list_url, std::string* err);

 private:
  SleepThemeDownloader() = default;

  static void JobThunk(void* arg);  // 共享 worker 作业入口：转调 RunOnce
  void RunOnce();

  // 下载到临时文件（<path>.tmp）；仅传输成功返回 true，内容校验由调用方做
  bool DownloadToTmp(const std::string& url, const std::string& path, size_t max_bytes);

  // 容器解包落地：条目写入备用槽（bg.jpg / fx.fxz / scene.json），底图就位才翻槽
  bool UnpackToSlot(const class SleepThemePack& pack, const uint8_t* data, size_t size,
                    const std::string& scene, int standby, const std::string& dir);

  // 读整文件（上限 max_bytes）
  static bool ReadWholeFile(const std::string& path, std::vector<uint8_t>* out, size_t max_bytes);
  // 原子写：先写 <path>.tmp 再 rename 落正式名（禁 mkdir）
  static bool WriteFileAtomic(const std::string& path, const uint8_t* data, size_t len);
  // 删除文件（失败忽略）
  static void RemoveFile(const std::string& path);

  ::NetworkInterface* net_if_ = nullptr;
  std::string pending_url_;  // 下发指定的容器完整地址（推送直链 / self.sleep.start theme_pack_url）；空 = 纯时钟兜底、不下载
  std::string scene_;
  std::string user_token_;   // OTA websocket.user_token，运行期内存持有、不硬编码
  std::function<void(bool)> done_;
  bool busy_ = false;
};

}  // namespace app

#endif  // SLEEP_THEME_DOWNLOAD_H_
