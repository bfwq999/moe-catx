// 睡眠主题资源运行期下载器实现（sleep 组件 T-22；spec F-1 AC-9~AC-11）。
//
// 流程：活动槽无该场景底图 → 备用槽写入 → 底图下载 + 尺寸校验 → 动画资源下载 + 头校验
//       → rename 落到正式名 → NVS 翻活动槽 → 回调调用方（热替换重绘）。
// 任一步失败：删除临时文件、**不翻槽**，活动槽与旧主题保持不变（调用方继续纯时钟兜底）。

#include "sleep_theme_download.h"

#include <cstdio>
#include <cstring>
#include <vector>

#include <http.h>  // esp-ml307 Http（分块 Read；与时钟/数字人下载同款客户端）

#include "esp_log.h"
#include "storage.h"          // framework::storage::Storage（NVS 活动槽 + littlefs 文件锁）
#include "shared_download.h"  // app::SharedDownloadService（合并后的共享下载 worker）

#include "sleep_theme_pack.h"
#include "sleep_themes.h"

namespace app {
namespace {

constexpr const char* kTag = "SleepThemeDl";

constexpr size_t kChunk = 4096;         // 分块下载
constexpr int kTimeoutMs = 60000;       // 单次请求超时
constexpr size_t kMaxPackBytes = 1u << 20;   // 主题包容器上限（与服务端打包工具一致）
constexpr size_t kMaxListBytes = 256u << 10; // 睡眠清单响应上限（防异常大响应）
constexpr size_t kMinFileBytes = 64;          // 过小判为坏响应

}  // namespace

SleepThemeDownloader& SleepThemeDownloader::GetInstance() {
  static SleepThemeDownloader instance;
  return instance;
}

int SleepThemeDownloader::ActiveSlot() {
  int32_t slot = 0;
  if (framework::storage::Storage::nvs().GetInt<int32_t>(kSleepThemeSlotKey, &slot) != ESP_OK) {
    return 0;
  }
  return (slot == 1) ? 1 : 0;
}

void SleepThemeDownloader::SetActiveSlot(int slot) {
  const int normalized = (slot == 1) ? 1 : 0;
  framework::storage::Storage::nvs().SetInt<int32_t>(kSleepThemeSlotKey, normalized);
  ESP_LOGI(kTag, "活动槽翻至 %d", normalized);
}

bool SleepThemeDownloader::HasSceneAsset(int slot, const std::string& scene) {
  const std::string path = SleepThemeRegistry::AssetPath(slot, scene, "jpg");
  FILE* f = nullptr;
  {
    framework::storage::ScopedFileLock lk;
    f = fopen(path.c_str(), "rb");
  }
  if (f == nullptr) {
    return false;
  }
  {
    framework::storage::ScopedFileLock lk;
    fclose(f);
  }
  return true;
}

void SleepThemeDownloader::EnsureSceneFromUrl(const std::string& url, const std::string& scene,
                                             std::function<void(bool)> done) {
  // 服务端主动推送：地址由服务端给定（权威），不再按 origin 拼装
  if (url.empty() || scene.empty() || net_if_ == nullptr) {
    ESP_LOGW(kTag, "推送主题包受理失败（url=%s 场景=%s 网络=%d）",
             url.empty() ? "无" : "有", scene.empty() ? "无" : scene.c_str(),
             net_if_ != nullptr ? 1 : 0);
    if (done) {
      done(false);
    }
    return;
  }
  if (busy_) {
    ESP_LOGW(kTag, "已有主题下载在跑，本次不排队（场景=%s）", scene.c_str());
    if (done) {
      done(false);  // 如实回报失败：调用方按下载未完成兜底，不再悬空等待（20261112 修复）
    }
    return;
  }
  scene_ = scene;
  pending_url_ = url;
  done_ = std::move(done);
  busy_ = true;
  // 投递到共享下载 worker（合并后的单一 20KB 片内栈，不再自建常驻任务）。
  if (SharedDownloadService::Instance().Submit(&JobThunk, this) != ESP_OK) {
    ESP_LOGE(kTag, "共享下载 worker 投递失败");
    busy_ = false;
    pending_url_.clear();
    if (done_) {
      done_(false);
    }
    done_ = nullptr;
    return;
  }
  ESP_LOGI(kTag, "受理推送主题包：%s（场景=%s）", url.c_str(), scene.c_str());
}

void SleepThemeDownloader::JobThunk(void* arg) {
  static_cast<SleepThemeDownloader*>(arg)->RunOnce();
}

void SleepThemeDownloader::RunOnce() {
  const std::string scene = scene_;
  const int standby = StandbySlot(ActiveSlot());
  const std::string dir = "/assets/sleep/" + std::to_string(standby);
  // 下载地址（20261105 纠正）：一律由下发 URL 权威给出（EnsureSceneFromUrl 注入的
  // pending_url_，即推送完整直链或 self.sleep.start 随调 theme_pack_url）；无下发地址
  // 时不发起任何下载、纯时钟兜底。
  const std::string pack_url = pending_url_;
  if (pack_url.empty()) {
    ESP_LOGW(kTag, "无下发下载地址：场景=%s（纯时钟兜底）", scene.c_str());
    busy_ = false;
    pending_url_.clear();
    auto done = std::move(done_);
    done_ = nullptr;
    if (done) {
      done(false);
    }
    return;
  }

  bool ready = false;
  // ① 下载单文件主题包容器（一次 GET 拿全主题）
  const std::string pack_tmp = dir + "/sleep_" + scene + ".sltp.tmp";
  if (!DownloadToTmp(pack_url, pack_tmp, kMaxPackBytes)) {
    ESP_LOGW(kTag, "主题包容器下载失败：场景=%s", scene.c_str());
    RemoveFile(pack_tmp);
  } else {
    // ② 整包校验（容器判据 ①~⑧⑪）
    std::vector<uint8_t> pack;
    if (!ReadWholeFile(pack_tmp, &pack, kMaxPackBytes)) {
      ESP_LOGW(kTag, "主题包容器读取失败：场景=%s", scene.c_str());
      RemoveFile(pack_tmp);
    } else {
      std::string err;
      SleepThemePack pack_info;
      if (!pack_info.Parse(pack.data(), pack.size(), &err)) {
        ESP_LOGW(kTag, "主题包容器校验失败（%s）：场景=%s", err.c_str(), scene.c_str());
        RemoveFile(pack_tmp);
      } else {
        // ③ 解包落备用槽 → 翻槽生效
        ready = UnpackToSlot(pack_info, pack.data(), pack.size(), scene, standby, dir);
        RemoveFile(pack_tmp);
      }
    }
  }

  busy_ = false;
  pending_url_.clear();
  auto done = std::move(done_);
  done_ = nullptr;
  if (done) {
    done(ready);
  }
}

bool SleepThemeDownloader::UnpackToSlot(const SleepThemePack& pack, const uint8_t* data,
                                         size_t size, const std::string& scene, int standby,
                                         const std::string& dir) {
  std::string err;

  // 底图（必需条目）：内容级校验（360×360 + 4:4:4）通过才落盘
  std::vector<uint8_t> bg;
  if (!pack.Extract(data, size, kSleepThemeEntryBg, &bg)) {
    ESP_LOGW(kTag, "容器缺少底图条目：场景=%s", scene.c_str());
    return false;
  }
  if (!ValidateBgJpeg(bg.data(), bg.size(), &err)) {
    ESP_LOGW(kTag, "底图条目非法（%s）：场景=%s", err.c_str(), scene.c_str());
    return false;
  }
  if (!WriteFileAtomic(dir + "/sleep_" + scene + ".jpg", bg.data(), bg.size())) {
    ESP_LOGW(kTag, "底图落盘失败：场景=%s", scene.c_str());
    return false;
  }

  // 动画资源（可选条目）：非法则该主题退化为静态底图，不拒绝整包
  if (pack.HasFx()) {
    std::vector<uint8_t> fx;
    if (pack.Extract(data, size, kSleepThemeEntryFx, &fx) &&
        ValidateFxRes(fx.data(), fx.size(), &err)) {
      if (!WriteFileAtomic(dir + "/sleep_" + scene + ".fxz", fx.data(), fx.size())) {
        ESP_LOGW(kTag, "动画资源落盘失败：以静态底图呈现");
      }
    } else {
      ESP_LOGW(kTag, "动画资源条目非法（%s）：以静态底图呈现", err.c_str());
    }
  }

  // 场景定义（可选条目）：落盘供渲染侧按包内定义渲染；解析失败由渲染侧回落内置场景
  if (pack.HasSceneDef()) {
    std::vector<uint8_t> scene_def;
    if (pack.Extract(data, size, kSleepThemeEntrySceneDef, &scene_def)) {
      if (!WriteFileAtomic(dir + "/sleep_" + scene + ".scene.json", scene_def.data(),
                           scene_def.size())) {
        ESP_LOGW(kTag, "场景定义落盘失败：回落内置同名场景");
      }
    }
  }

  // 翻槽：底图就位才翻（失败保持原活动槽，旧主题继续可用）
  SetActiveSlot(standby);
  ESP_LOGI(kTag, "主题包已生效：场景=%s 槽=%d", scene.c_str(), standby);
  return true;
}

bool SleepThemeDownloader::ReadWholeFile(const std::string& path, std::vector<uint8_t>* out,
                                         size_t max_bytes) {
  if (out == nullptr) {
    return false;
  }
  FILE* f = nullptr;
  {
    framework::storage::ScopedFileLock lk;
    f = fopen(path.c_str(), "rb");
  }
  if (f == nullptr) {
    return false;
  }
  bool ok = false;
  {
    framework::storage::ScopedFileLock lk;
    if (fseek(f, 0, SEEK_END) == 0) {
      const long len = ftell(f);
      if (len > 0 && static_cast<size_t>(len) <= max_bytes) {
        rewind(f);
        out->resize(static_cast<size_t>(len));
        ok = fread(out->data(), 1, out->size(), f) == out->size();
      }
    }
    fclose(f);
  }
  if (!ok) {
    out->clear();
  }
  return ok;
}

bool SleepThemeDownloader::WriteFileAtomic(const std::string& path, const uint8_t* data, size_t len) {
  if (data == nullptr || len == 0) {
    return false;
  }
  const std::string tmp = path + ".tmp";
  FILE* f = nullptr;
  {
    framework::storage::ScopedFileLock lk;
    f = fopen(tmp.c_str(), "wb");
  }
  if (f == nullptr) {
    ESP_LOGW(kTag, "临时文件无法创建：%s", tmp.c_str());
    return false;
  }
  bool ok = false;
  {
    framework::storage::ScopedFileLock lk;
    ok = fwrite(data, 1, len, f) == len;
    fclose(f);
  }
  if (!ok) {
    RemoveFile(tmp);
    return false;
  }
  {
    framework::storage::ScopedFileLock lk;
    remove(path.c_str());  // littlefs rename 覆盖既有文件可能失败，先删后改名
    ok = rename(tmp.c_str(), path.c_str()) == 0;
  }
  if (!ok) {
    RemoveFile(tmp);
  }
  return ok;
}

void SleepThemeDownloader::RemoveFile(const std::string& path) {
  framework::storage::ScopedFileLock lk;
  remove(path.c_str());
}

bool SleepThemeDownloader::FetchThemeList(const std::string& list_url, std::string* err) {
  if (net_if_ == nullptr || list_url.empty()) {
    if (err) *err = "网络或清单地址不可用";
    return false;
  }
  auto http = net_if_->CreateHttp();
  if (http == nullptr) {
    if (err) *err = "HTTP 客户端创建失败";
    return false;
  }
  http->SetTimeout(kTimeoutMs);
  // 清单接口已收口到统一鉴权中间件（CHK-5 不加白名单）：用 OTA 下发的真实用户
  // JWT 加 Bearer 头；未下发登录态时裸 GET 会被服务端真实拒绝，属预期失败语义。
  if (!user_token_.empty()) {
    http->SetHeader("Authorization", "Bearer " + user_token_);
  }
  if (!http->Open("GET", list_url)) {
    if (err) *err = "清单地址不可达";
    return false;
  }
  std::string body;
  std::vector<char> chunk(kChunk);
  for (;;) {
    auto rd = http->Read(chunk.data(), chunk.size());
    if (!rd.has_value()) {
      if (err) *err = "清单读取中断";
      return false;
    }
    const int n = static_cast<int>(*rd);
    if (n <= 0) {
      break;  // EOF
    }
    body.append(chunk.data(), static_cast<size_t>(n));
    if (body.size() > kMaxListBytes) {
      if (err) *err = "清单体积超限";
      return false;
    }
  }
  std::string parse_err;
  if (!ThemeRegistry().ParseList(body, &parse_err)) {
    if (err) *err = parse_err;
    return false;
  }
  ESP_LOGI(kTag, "睡眠清单已刷新（%zu 项）", ThemeRegistry().Entries().size());
  return true;
}

bool SleepThemeDownloader::DownloadToTmp(const std::string& url, const std::string& path, size_t max_bytes) {
  if (net_if_ == nullptr || url.empty()) {
    return false;
  }
  auto http = net_if_->CreateHttp();
  if (http == nullptr) {
    ESP_LOGW(kTag, "HTTP 客户端创建失败");
    return false;
  }
  http->SetTimeout(kTimeoutMs);
  // 资源下载路由同样受统一鉴权保护：携带 OTA 下发的真实用户 JWT。
  if (!user_token_.empty()) {
    http->SetHeader("Authorization", "Bearer " + user_token_);
  }
  if (!http->Open("GET", url)) {
    ESP_LOGW(kTag, "下载地址不可达：%s", url.c_str());
    return false;
  }

  FILE* f = nullptr;
  {
    framework::storage::ScopedFileLock lk;
    f = fopen(path.c_str(), "wb");
  }
  if (f == nullptr) {
    ESP_LOGW(kTag, "临时文件无法创建：%s", path.c_str());
    return false;
  }

  std::vector<char> chunk(kChunk);
  size_t total = 0;
  bool failed = false;
  for (;;) {
    auto rd = http->Read(chunk.data(), chunk.size());
    if (!rd.has_value()) {
      ESP_LOGW(kTag, "读取中断：%s", rd.error().ToString().c_str());
      failed = true;
      break;
    }
    const int n = static_cast<int>(*rd);
    if (n <= 0) {
      break;  // 0 = 正常 EOF
    }
    if (total + static_cast<size_t>(n) > max_bytes) {
      ESP_LOGW(kTag, "超出尺寸上限，拒收：%s", url.c_str());
      failed = true;
      break;
    }
    {
      framework::storage::ScopedFileLock lk;
      if (fwrite(chunk.data(), 1, static_cast<size_t>(n), f) != static_cast<size_t>(n)) {
        failed = true;
        break;
      }
    }
    total += static_cast<size_t>(n);
  }
  {
    framework::storage::ScopedFileLock lk;
    fclose(f);
  }
  if (failed || total < kMinFileBytes) {
    framework::storage::ScopedFileLock lk;
    remove(path.c_str());
    return false;
  }
  ESP_LOGI(kTag, "下载完成 %u B：%s", static_cast<unsigned>(total), url.c_str());
  return true;
}

}  // namespace app
