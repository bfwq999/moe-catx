// 配网服务实现（wifi-provisioning REQ-11；由应用侧上提为框架能力，REQ-47）。
//
// 职责边界：
//   - 状态机只管状态与迁移（不新增状态、不改迁移表）；
//   - 本服务消费状态变化事件，在进入 / 离开配网态时执行动作（entry / exit action）；
//   - 开热点由**网络设备**提供能力（本服务只调用接口，不直接碰无线栈）；
//   - 配置页与凭据保存属本服务；出口事件投**框架级服务事件域** kProvisionEventBase。

#include "provision_service.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "app.h"              // framework::App（GetBoard）
#include "device/board.h"     // framework::Board（GetNetwork / GetDisplay）
#include "device/network.h"   // framework::NetworkDevice（配网入口能力）
#include "event_bus.h"        // framework::EventBus（总线单例取用点）
#include "main_state.h"       // framework::MainState
#include "provision.h"        // framework::Provision::SaveWifiCredential
#include "provision_event.h"  // framework::kProvisionEventBase / ProvisionEventId（出口事件域，REQ-47）
#include "state_change.h"     // framework::MainStateChange

#include "esp_log.h"

#include "freertos/FreeRTOS.h"
#include "freertos/timers.h"  // FreeRTOS 软件定时器（退出自愈超时兜底，REQ-22）

namespace framework {

namespace {

constexpr size_t kSsidMaxLen = 32;   // SSID 最长 32 字节
constexpr size_t kPassMaxLen = 64;   // 密码最长 64 字节
constexpr size_t kBodyMaxLen = 1024; // 表单体上限（超出即判失败，不静默截断）
constexpr int kStaMaxRetry = 5;      // STA 断线有限重连上限（上移自 board，REQ-20）
constexpr int kExitingTimeoutMs = 5000;  // 退出配网自愈超时兜底：切模式后若迟迟无 post-heal kNetworkUp，仍切 Running（REQ-22）

// 配置页：WiFi 名称（扫描列表可选 + 可手动输入）+ 密码 → POST /save。
// 「可选列表」经 GET /scan 取设备扫描结果：填入 <datalist> 原生下拉建议并渲染可点按钮，
// 点选即把名称写入输入框；输入框始终可手动编辑 / 直接输入（REQ-13②）。
// 扫描不可用 / 为空 / 失败时退化为纯手动输入（REQ-13③），不影响表单提交（POST /save 契约不变）。
constexpr char kConfigPageHtml[] = R"HTML(<!DOCTYPE html><html lang="zh-CN"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Xiaozhi 配网</title></head><body>
<div id="statusbar"></div>
<h2>Xiaozhi 配网</h2>
<form id="wifi-form" action="/save" method="post">
<p>WiFi 名称：<input name="ssid" id="ssid" maxlength="32" list="aplist" autocomplete="off"></p>
<datalist id="aplist"></datalist>
<p><button type="button" onclick="scan()">刷新 WiFi 列表</button></p>
<div id="aplistbox">正在扫描 WiFi…</div>
<p>WiFi 密码：<input id="password" name="password" type="password" maxlength="64"></p>
<p><input type="submit" value="保存并连接"></p>
</form>
<script>
// AJAX 封装：用 XMLHttpRequest 而非 fetch —— 部分移动端浏览器内核不支持 fetch/Promise，
// scan() 首个 fetch 即抛异常会中断整个 <script> 块（提交监听器也不再绑定），页面卡在「正在扫描」。
// 全 ES5 语法 + 回调风格，兼容所有移动端浏览器。
function ajax(method,url,body,cb){
  var xhr=new XMLHttpRequest();
  xhr.open(method,url,true);
  if(body!=null&&method==='post'){xhr.setRequestHeader('Content-Type','application/x-www-form-urlencoded');}
  xhr.onreadystatechange=function(){
    if(xhr.readyState!==4)return;
    var ok=xhr.status>=200&&xhr.status<300;
    try{cb(ok,xhr.responseText);}catch(e){cb(false,'');}
  };
  try{xhr.send(body==null?null:body);}catch(e){cb(false,'');}
}

function scan(){
  var box=document.getElementById('aplistbox');
  var dl=document.getElementById('aplist');
  box.textContent='正在扫描 WiFi…';
  ajax('GET','/scan?t='+Date.now(),null,function(ok,txt){
    if(!ok){box.innerHTML='扫描失败，请手动输入名称';return;}
    var j=null;try{j=JSON.parse(txt);}catch(e){}
    var aps=(j&&j.aps)||[];
    dl.innerHTML='';
    if(!aps.length){box.innerHTML='未扫描到 WiFi，请手动输入名称';return;}
    aps.forEach(function(ap){
      var o=document.createElement('option');
      o.value=ap.ssid;          // 仍保留 datalist（部分浏览器可原生下拉点选）
      dl.appendChild(o);
    });
    // 部分浏览器 datalist 不弹出下拉，故额外提供可点击列表：点击即把 SSID 自动填入名称框
    box.innerHTML='已扫描到 '+aps.length+' 个 WiFi，点击下方任一名称即可自动填入：';
    aps.forEach(function(ap){
      var b=document.createElement('button');
      b.type='button';
      b.style.cssText='margin:4px;padding:4px 8px';
      b.textContent=ap.ssid;     // 文本走 textContent，自动转义，无 XSS 风险
      b.onclick=function(){document.getElementById('ssid').value=ap.ssid;};
      box.appendChild(b);
    });
  });
}

// 仅局部轮询连接状态，不整页刷新（避免清空用户正在填写的 SSID / 密码）。
var phase='idle';            // idle | connecting | success | reprovisioned | error
var pollTimer=null;
var submitBtn=null;           // 提交按钮引用：提交期间禁用防重复点击，连接失败后恢复可点

function setStatus(html){var sb=document.getElementById('statusbar');if(sb){sb.innerHTML=html;}}
function stopPoll(){if(pollTimer){clearInterval(pollTimer);pollTimer=null;}}

function poll(){
  ajax('GET','/status?t='+Date.now(),null,function(ok,txt){
    if(!ok){
      // 配置页不可达：连接成功退出配网态后 AP 已关闭、网络不通，后端无法再推送消息。
      // 此时大概率已连网成功，提示用户确认；但不停止监听，若设备重进配网态可再次提示。
      if(phase==='connecting' || phase==='success' || phase==='reprovisioned'){
        setStatus('<p style="color:#fff;background:#27ae60;padding:10px;border-radius:6px">WiFi 配置成功，请确认设备是否已经连网。如设备已联网可关闭本页。</p>');
        phase='success';
        // 继续轮询（不调用 stopPoll），监听设备是否重新进入配网模式。
      }
      return;
    }
    var j=null;try{j=JSON.parse(txt);}catch(e){}
    if(!j)return;
    if(j.error && j.error.length){
      // 连接失败：后端保持配网态并给出具体原因，提示用户重新输入。
      setStatus('<p style="color:#fff;background:#c0392b;padding:10px;border-radius:6px">WiFi 连接失败：'+j.error+'，请重新输入。</p>');
      phase='error';
      stopPoll();    // 停止轮询，等用户重新提交
      if(submitBtn) submitBtn.disabled=false;   // 恢复按钮可点，允许重填密码后再次提交
      return;
    }
    if(phase==='success'){
      // 此前推断成功、现在接口又可达 ⇒ 设备已重新进入配网模式（上次连接可能失败）。
      setStatus('<p style="color:#fff;background:#e67e22;padding:10px;border-radius:6px">设备已重新进入配网模式，上次 WiFi 连接可能失败，请重新配置。</p>');
      phase='reprovisioned';
      stopPoll();
      if(submitBtn) submitBtn.disabled=false;   // 恢复按钮可点，允许重新配置
      return;
    }
    if(phase==='connecting'){
      setStatus('<p style="color:#fff;background:#2980b9;padding:10px;border-radius:6px">正在连接 WiFi…，请稍候。</p>');
    }
  });
}

function startPoll(){stopPoll();poll();pollTimer=setInterval(poll,3000);}

// 改为 AJAX 提交：阻止默认整页跳转，避免清空已填内容。
document.getElementById('wifi-form').addEventListener('submit',function(e){
  e.preventDefault();
  var ssidEl=document.getElementById('ssid');
  var pwdEl=document.getElementById('password');
  var btn=submitBtn=document.querySelector('#wifi-form input[type="submit"]');   // 提交期间禁用按钮，防重复点击
  var ssid=ssidEl.value;
  if(!ssid){setStatus('<p style="color:#fff;background:#c0392b;padding:10px;border-radius:6px">请输入 WiFi 名称。</p>');return;}
  var body='ssid='+encodeURIComponent(ssid)+'&password='+encodeURIComponent(pwdEl.value);
  phase='connecting';
  setStatus('<p style="color:#fff;background:#2980b9;padding:10px;border-radius:6px">正在连接 WiFi…，请稍候。</p>');
  btn.disabled=true;
  ajax('POST','/save',body,function(ok){
    if(!ok){  // 保存失败（HTTP 400 或请求未送达）：明确提示并可重填，不再卡在「正在连接」
      setStatus('<p style="color:#fff;background:#c0392b;padding:10px;border-radius:6px">保存失败，请重试。</p>');
      phase='error';
      stopPoll();
      btn.disabled=false;   // 释放按钮，允许重填后再次提交
      return;
    }
    startPoll();
  });
});
// 首次自动扫描放在监听器绑定之后调用：即便 scan 内部异常也不影响提交链路绑定。
try{scan();}catch(e){}
</script>
</body></html>)HTML";

// 保存失败的结果页：自带 <meta charset="utf-8">，避免浏览器按默认编码解码中文出现乱码。
constexpr char kSaveFailHtml[] =
    "<html><head><meta charset=\"utf-8\"></head><body>配网失败，请重试</body></html>";

// x-www-form-urlencoded 解码：+ → 空格、%XX → 字节（简化实现，不做多层解码）。
std::string UrlDecode(const std::string& in) {
    std::string out;
    out.reserve(in.size());
    for (size_t i = 0; i < in.size(); ++i) {
        const char c = in[i];
        if (c == '+') {
            out.push_back(' ');
        } else if (c == '%' && i + 2 < in.size()) {
            const char hex[3] = {in[i + 1], in[i + 2], '\0'};
            out.push_back(static_cast<char>(std::strtol(hex, nullptr, 16)));
            i += 2;
        } else {
            out.push_back(c);
        }
    }
    return out;
}

// 从查询串中取指定字段（key=value 以 & 分隔）。找不到返回 false。
bool FormValue(const std::string& body, const char* key, std::string* out) {
    const std::string prefix = std::string(key) + "=";
    size_t pos = 0;
    while (pos < body.size()) {
        const size_t amp = body.find('&', pos);
        const size_t end = (amp == std::string::npos) ? body.size() : amp;
        const std::string pair = body.substr(pos, end - pos);
        if (pair.size() >= prefix.size() && pair.compare(0, prefix.size(), prefix) == 0) {
            *out = pair.substr(prefix.size());
            return true;
        }
        if (amp == std::string::npos) break;
        pos = amp + 1;
    }
    return false;
}

// JSON 字符串转义：转义引号 / 反斜杠 / 常用控制字符，其余 < 0x20 转 \uXXXX。
// SSID 由外部环境决定、可含特殊字符，不转义会破坏 /scan 的 JSON 结构（REQ-13②）。
std::string JsonEscape(const std::string& in) {
    std::string out;
    out.reserve(in.size() + 8);
    for (const unsigned char c : in) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                } else {
                    out.push_back(static_cast<char>(c));
                }
                break;
        }
    }
    return out;
}

// 去掉 URL 的协议前缀（http://、https://），仅保留 host:port，适配小屏行宽。
std::string StripScheme(const std::string& url) {
    constexpr char kHttp[] = "http://";
    constexpr char kHttps[] = "https://";
    if (url.size() >= 8 && url.compare(0, 8, kHttps) == 0) return url.substr(8);
    if (url.size() >= 7 && url.compare(0, 7, kHttp) == 0) return url.substr(7);
    return url;
}

}  // namespace

ProvisionService::~ProvisionService() {
    // 退出自愈定时器需先销毁，避免回调访问已析构成员。
    if (exiting_timer_ != nullptr) {
        xTimerStop(exiting_timer_, 0);
        xTimerDelete(exiting_timer_, 0);
        exiting_timer_ = nullptr;
    }
    // 宿主销毁时若仍停在配网态 ⇒ 回收（幂等；成功 / 跳过 / 失败之外的兜底出口）。
    if (active_) {
        Exit();
        active_ = false;
    }
}

esp_err_t ProvisionService::Start(App* app) {
    app_ = app;
    // 订阅状态变化域：只关心 kStateEventBase，与设备域 / 应用域并列消费。
    esp_err_t err = EventBus::Instance().Subscribe(kStateEventBase, kAnyEventId, this);
    if (err != ESP_OK) return err;
    // 订阅网络事实域：配网态内据此判断连接成败（kNetworkUp=成功退出、kNetworkConnectFailed=失败重配），
    // 与主轴状态机 / 云端会话轴并列消费同一网络 base（REQ-14/REQ-15/REQ-16）。
    err = EventBus::Instance().Subscribe(kNetworkEventBase, kAnyEventId, this);
    if (err != ESP_OK) return err;
    // 退出配网自愈超时兜底定时器（REQ-22）：切模式后若迟迟无 post-heal kNetworkUp，仍切 Running，避免卡死。
    exiting_timer_ = xTimerCreate("prov_exit", pdMS_TO_TICKS(kExitingTimeoutMs),
                                  pdFALSE, this, ExitingTimerCb);
    return ESP_OK;
}

void ProvisionService::OnEvent(esp_event_base_t base, int32_t id, const void* payload) {
    if (base == kStateEventBase) {
        if (id != kMainStateChanged) return;
        const auto* change = PayloadAs<MainStateChange>(payload);
        if (change == nullptr) return;

        // 进入配网态 ⇒ 开启配网入口（幂等：已在配网态则不再重复进入）。
        if (change->to == MainState::kProvisioning && !active_) {
            active_ = true;
            last_connect_error_.clear();  // 进入配网态清空上次失败原因（REQ-15）
            connecting_ = false;         // 进入配网态清除「连接中」标记
            exiting_ = false;            // 复位退出门控（新一轮配网，REQ-22）
            if (exiting_timer_ != nullptr) xTimerStop(exiting_timer_, 0);
            Enter();
            return;
        }
        // 离开配网态 ⇒ 回收（成功 / 跳过 / 失败三条路径共用本出口，不依赖调用方各自记得）。
        if (change->from == MainState::kProvisioning &&
            change->to != MainState::kProvisioning && active_) {
            Exit();
            active_ = false;
        }
        return;
    }

    // 网络事实域（active_ 期间）：连接成败闭环（REQ-14/REQ-15/REQ-16）。
    // 连接成功 ⇒ 投出口事件让状态机退出配网态（不再以「凭据写入」为成功判据）；
    // 连接失败 ⇒ 取失败原因、保持配网态、重呈现配置页（不退出、不投出口）。
    if (base == kNetworkEventBase && active_) {
        if (id == static_cast<int32_t>(NetworkDevice::kNetworkUp)) {
            connecting_ = false;  // 连接成功：清除「连接中」标记（配置页「正在连接」提示消失）
            if (exiting_) {
                // post-heal kNetworkUp：切模式后的 STA 已自愈重连 ⇒ 投出口切 Running，
                // 使切模式产生的虚假 kNetworkDown 与本次 kNetworkUp 都落在 Running 之前。
                printf("[provision] 退出配网自愈完成，进入运行态\n");
                exiting_ = false;
                if (exiting_timer_ != nullptr) xTimerStop(exiting_timer_, 0);
                EventBus::Instance().Post(
                    kProvisionEventBase, static_cast<int32_t>(ProvisionEventId::kProvisionOk),
                    nullptr, 0);
            } else {
                // 配网成功（首次 kNetworkUp）：先关配置热点（切模式关 AP，REQ-6）并置 exiting_，
                // **暂不**投 kProvisionOk；切模式会异步断 STA，须待自愈后的 post-heal kNetworkUp
                // 才切 Running，避免自伤 down 落在 Running 内误杀 WS（REQ-22）。
                printf("[provision] WiFi 连接成功，关闭配置热点并进入自愈等待\n");
                Board* board = (app_ != nullptr) ? app_->GetBoard() : nullptr;
                NetworkDevice* net = (board != nullptr) ? board->GetNetwork() : nullptr;
                if (net != nullptr) net->StopConfigAp();
                exiting_ = true;
                if (exiting_timer_ != nullptr) xTimerStart(exiting_timer_, 0);
            }
        } else if (id == static_cast<int32_t>(NetworkDevice::kNetworkConnectFailed)) {
            NetworkDevice* net = (app_ != nullptr && app_->GetBoard() != nullptr)
                                     ? app_->GetBoard()->GetNetwork() : nullptr;
            std::string reason = (net != nullptr) ? net->GetLastConnectError() : std::string();
            if (reason.empty()) reason = "未知原因";
            last_connect_error_ = reason;
            connecting_ = false;  // 连接失败：清除「连接中」标记，配置页下次刷新显红色错误提示
            printf("[provision] WiFi 连接失败：%s，保持配网态等待重配\n", reason.c_str());
            Present();  // 重新呈现（日志 + 上屏），配置页 HTTP 服务仍在线
        } else if (id == static_cast<int32_t>(NetworkDevice::kNetworkDown)) {
            if (exiting_) {
                // 自伤断线（StopConfigAp 切模式所致）：直接自愈重连，**不走**通用失败 / 重连计数，
                // 避免被 MapToFailureKind 误判为确定性失败而投 kNetworkConnectFailed（REQ-22）。
                Board* board = (app_ != nullptr) ? app_->GetBoard() : nullptr;
                NetworkDevice* net = (board != nullptr) ? board->GetNetwork() : nullptr;
                printf("[provision] 退出配网自伤断线，自愈重连 STA\n");
                if (net != nullptr) net->ConnectWifi();
                return;
            }
            // 链路断开（board 仅广播，REQ-20）：据结构化 reason 决策重连 / 失败（REQ-21）。
            NetworkDevice* net = (app_ != nullptr && app_->GetBoard() != nullptr)
                                     ? app_->GetBoard()->GetNetwork() : nullptr;
            const NetworkDownInfo* info =
                (payload != nullptr) ? PayloadAs<NetworkDownInfo>(payload) : nullptr;
            const NetworkFailureKind kind =
                (info != nullptr) ? info->kind : NetworkFailureKind::kUnknown;
            // 确定性失败（密码错 / 认证 / 找不到 AP / 超时）→ 直接判失败，不重连（避免无效等待）。
            const bool deterministic = (kind == NetworkFailureKind::kPassword ||
                                       kind == NetworkFailureKind::kAuth ||
                                       kind == NetworkFailureKind::kNoAp ||
                                       kind == NetworkFailureKind::kTimeout);
            if (deterministic || sta_retry_count_ >= kStaMaxRetry) {
                EventBus::Instance().Post(
                    kNetworkEventBase,
                    static_cast<int32_t>(NetworkDevice::kNetworkConnectFailed));
            } else {
                // 临时断线：有限次重连（计数上移自 board，REQ-20）。
                ++sta_retry_count_;
                printf("[provision] sta disconnected, reconnect %d/%d (kind=%d)\n",
                       sta_retry_count_, kStaMaxRetry, static_cast<int>(kind));
                if (net != nullptr) net->ConnectWifi();
            }
        }
        return;
    }
}

void ProvisionService::ExitingTimerCb(TimerHandle_t timer) {
    auto* self = static_cast<ProvisionService*>(pvTimerGetTimerID(timer));
    if (self != nullptr) self->OnExitingTimeout();
}

void ProvisionService::OnExitingTimeout() {
    // 退出配网自愈超时兜底（REQ-22）：切模式后迟迟无 post-heal kNetworkUp，仍尽力重连并切 Running，
    // 避免卡在 Provisioning；进入 Running 后若 STA 仍未恢复，OtaService::Enter 读到 WifiDown 不启 WS，
    // 待真实 kNetworkUp 再来即可。
    if (!exiting_) return;  // 已被 post-heal kNetworkUp 抢先处理
    Board* board = (app_ != nullptr) ? app_->GetBoard() : nullptr;
    NetworkDevice* net = (board != nullptr) ? board->GetNetwork() : nullptr;
    // 链路事实已 up（REQ-23，C26③）：STA 实际健康（如 StopConfigAp 保留连接、无新 got-IP
    // 导致 post-heal kNetworkUp 永不出现的场景），跳过重连——对已连接 STA 重复 ConnectWifi
    // 会武装连接总超时看门狗并误报 kNetworkDown 把健康链路打成 WifiDown；直接切 Running。
    if (net != nullptr && net->IsUp()) {
        printf("[provision] 退出配网自愈超时，但链路已就绪，直接切运行态\n");
        exiting_ = false;
        EventBus::Instance().Post(
            kProvisionEventBase, static_cast<int32_t>(ProvisionEventId::kProvisionOk),
            nullptr, 0);
        return;
    }
    printf("[provision] 退出配网自愈超时，尽力重连并切运行态\n");
    if (net != nullptr) net->ConnectWifi();  // 尽力自愈（ap_up_==false ⇒ 纯 STA，不重开 AP）
    exiting_ = false;
    EventBus::Instance().Post(
        kProvisionEventBase, static_cast<int32_t>(ProvisionEventId::kProvisionOk),
        nullptr, 0);
}

void ProvisionService::Enter() {
    Board* board = (app_ != nullptr) ? app_->GetBoard() : nullptr;
    NetworkDevice* net = (board != nullptr) ? board->GetNetwork() : nullptr;

    // 设备为空或不具备配网能力（以太网 / 4G 等直连设备）⇒ 不做无效动作（REQ-7）。
    if (net == nullptr || !net->SupportsProvisioning()) {
        printf("[provision] 设备不支持配网，跳过配网入口\n");
        return;
    }

    const esp_err_t err = net->StartConfigAp();
    if (err != ESP_OK) {
        printf("[provision] 开启配置热点失败：%s\n", esp_err_to_name(err));
        return;
    }

    // 起配置页服务（端口 80）。
    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    cfg.server_port = 80;
    cfg.uri_match_fn = httpd_uri_match_wildcard;
    // GET /scan 内为阻塞扫描（约 1–4s），放宽收发等待避免误判超时（与参考工程同款）。
    cfg.recv_wait_timeout = 15;
    cfg.send_wait_timeout = 15;
    if (httpd_start(&httpd_, &cfg) != ESP_OK) {
        printf("[provision] 启动配置服务失败\n");
        httpd_ = nullptr;
        net->StopConfigAp();
        return;
    }

    httpd_uri_t index_uri{};
    index_uri.uri = "/";
    index_uri.method = HTTP_GET;
    index_uri.handler = IndexHandler;
    index_uri.user_ctx = this;
    httpd_register_uri_handler(httpd_, &index_uri);

    httpd_uri_t scan_uri{};
    scan_uri.uri = "/scan";
    scan_uri.method = HTTP_GET;
    scan_uri.handler = ScanHandler;
    scan_uri.user_ctx = this;
    httpd_register_uri_handler(httpd_, &scan_uri);

    httpd_uri_t save_uri{};
    save_uri.uri = "/save";
    save_uri.method = HTTP_POST;
    save_uri.handler = SaveHandler;
    save_uri.user_ctx = this;
    httpd_register_uri_handler(httpd_, &save_uri);

    // 连接状态轮询端点：供配置页以 AJAX 局部刷新状态条，避免整页 reload 清空用户输入。
    httpd_uri_t status_uri{};
    status_uri.uri = "/status";
    status_uri.method = HTTP_GET;
    status_uri.handler = StatusHandler;
    status_uri.user_ctx = this;
    httpd_register_uri_handler(httpd_, &status_uri);

    // 并列启动 BLE 配网（BluFi）：与 SoftAP 配置页并行开启，用户任选其一（REQ-BT-2 /
    // 20261103_moe-bluetooth）。仅当板具备 BLE 配网能力；失败仅告警，不阻断 SoftAP 主链路。
    if (net->SupportsBleProvisioning()) {
        const esp_err_t ble_err = net->StartBleProvisioning();
        if (ble_err != ESP_OK) {
            printf("[provision] 开启 BLE 配网失败（不阻断 SoftAP 配网）：%s\n",
                   esp_err_to_name(ble_err));
        }
    }

    Present();
}

void ProvisionService::Exit() {
    // 停配置页（先于关热点：热点关掉后页面已不可达）。
    if (httpd_ != nullptr) {
        httpd_stop(httpd_);
        httpd_ = nullptr;
    }
    Board* board = (app_ != nullptr) ? app_->GetBoard() : nullptr;
    NetworkDevice* net = (board != nullptr) ? board->GetNetwork() : nullptr;
    if (net != nullptr) {
        net->StopConfigAp();
        // 并列回收 BLE 配网（若板具备该能力，REQ-BT-2）。
        if (net->SupportsBleProvisioning()) {
            net->StopBleProvisioning();
        }
    }
    printf("[provision] 退出配网模式\n");
}

void ProvisionService::Present() {
    Board* board = (app_ != nullptr) ? app_->GetBoard() : nullptr;
    if (board == nullptr) return;
    NetworkDevice* net = board->GetNetwork();
    if (net == nullptr) return;

    const std::string ssid = net->GetApSsid();
    const std::string url = net->GetApWebUrl();
    printf("[provision] 配网模式：热点 \"%s\"，浏览器访问 %s\n", ssid.c_str(), url.c_str());

    // 无屏设备只留日志；有屏设备把入口信息上屏（REQ-3）。
    // 屏幕点阵仅支持 ASCII、且尺寸小（466×466、字高 32px、约 19 字/行），用精简英文步骤呈现：
    //   第 1 行 标题；第 2 行 热点名（AP: <ssid>）；第 3 行「浏览器打开 + 地址」（去 http:// 前缀适配行宽）。
    DisplayDevice* display = board->GetDisplay();
    if (display == nullptr) return;
    constexpr uint32_t kInk = 0xFFFFFFFF;  // 白
    constexpr int kLineH = 64;             // 行间距（字高 32px + 留白）
    constexpr int kX = 0;                  // 左对齐（满宽，避免长地址行溢出 466px）
    display->Clear();
    int y = 120;                           // 三行整体垂直居中偏上（3×64≈192）
    display->DrawText(kX, y, "WiFi Setup", kInk);
    y += kLineH;
    std::string ap_line = "AP: " + ssid;
    display->DrawText(kX, y, ap_line.c_str(), kInk);
    y += kLineH;
    std::string open_line = "Open " + StripScheme(url);
    display->DrawText(kX, y, open_line.c_str(), kInk);
    display->Refresh();
}

esp_err_t ProvisionService::IndexHandler(httpd_req_t* req) {
    auto* self = static_cast<ProvisionService*>(req->user_ctx);
    const std::string page = (self != nullptr) ? self->BuildConfigPage(self->last_connect_error_)
                                                : std::string(kConfigPageHtml);
    return httpd_resp_sendstr(req, page.c_str());
}

// 构建配置页 HTML：error 非空→红色失败提示行；error 空且 connecting_→蓝色「正在连接」提示（REQ-15/REQ-16）。
std::string ProvisionService::BuildConfigPage(const std::string& error) {
    std::string page = kConfigPageHtml;  // 含完整 <html><body> 表单 + 3s 轮询脚本
    constexpr char kStatusMarker[] = "<div id=\"statusbar\">";
    if (!error.empty()) {
        // 红色失败提示行（REQ-15/REQ-16）：失败重配闭环在配置页顶部给出具体原因。
        const std::string tip = "<p style=\"color:#fff;background:#c0392b;padding:10px;"
                                "border-radius:6px\">WiFi 连接失败：" + error + "，请重新输入。</p>";
        const size_t pos = page.find(kStatusMarker);
        if (pos != std::string::npos) {
            page.insert(pos + sizeof(kStatusMarker) - 1, tip);
        }
    } else if (connecting_) {
        // 蓝色「正在连接」提示：连接中态由 ConnectWifi 后置 true，配置页每 3s 轮询刷新，
        // 随状态流转为失败红条（kNetworkConnectFailed）或退出不可达（kNetworkUp）。
        const std::string tip = "<p style=\"color:#fff;background:#2980b9;padding:10px;"
                                "border-radius:6px\">正在连接 WiFi…，请稍候（页面会自动刷新）。</p>";
        const size_t pos = page.find(kStatusMarker);
        if (pos != std::string::npos) {
            page.insert(pos + sizeof(kStatusMarker) - 1, tip);
        }
    }
    return page;
}

// GET /scan：返回设备扫描到的 WiFi 列表（配置页据此渲染可选列表，REQ-13②）。
// 能力由网络设备提供（板级无关）：设备缺失 / 不支持 / 扫描失败 / 无结果 ⇒ 返回空列表，
// 页面侧退化为纯手动输入，不阻塞配网主链路（REQ-13③）。
esp_err_t ProvisionService::ScanHandler(httpd_req_t* req) {
    auto* self = static_cast<ProvisionService*>(req->user_ctx);

    std::string json = "{\"aps\":[";
    Board* board = (self != nullptr && self->app_ != nullptr) ? self->app_->GetBoard() : nullptr;
    NetworkDevice* net = (board != nullptr) ? board->GetNetwork() : nullptr;
    if (net != nullptr) {
        std::vector<WifiApInfo> aps;
        if (net->ScanWifiAps(&aps) == ESP_OK) {
            for (size_t i = 0; i < aps.size(); ++i) {
                if (i != 0) json += ',';
                json += "{\"ssid\":\"";
                json += JsonEscape(aps[i].ssid);      // 转义：SSID 可含引号 / 控制字符
                json += "\",\"rssi\":";
                json += std::to_string(aps[i].rssi);
                json += ",\"authmode\":";
                json += std::to_string(aps[i].authmode);
                json += '}';
            }
        }
    }
    json += "]}";

    httpd_resp_set_type(req, "application/json; charset=utf-8");
    return httpd_resp_send(req, json.c_str(), HTTPD_RESP_USE_STRLEN);
}

// 连接状态轮询端点（AJAX）：返回当前是否正在连接 + 最近一次失败原因，供配置页仅刷新状态条。
esp_err_t ProvisionService::StatusHandler(httpd_req_t* req) {
    auto* self = static_cast<ProvisionService*>(req->user_ctx);
    std::string json = "{\"connecting\":";
    json += (self != nullptr && self->connecting_) ? "true" : "false";
    json += ",\"error\":\"";
    if (self != nullptr) {
        json += JsonEscape(self->last_connect_error_);  // 转义特殊字符，避免破坏 JSON
    }
    json += "\"}";
    httpd_resp_set_type(req, "application/json; charset=utf-8");
    return httpd_resp_send(req, json.c_str(), HTTPD_RESP_USE_STRLEN);
}

esp_err_t ProvisionService::SaveHandler(httpd_req_t* req) {
    auto* self = static_cast<ProvisionService*>(req->user_ctx);
    const size_t total = req->content_len;
    bool ok = false;

    if (total > 0 && total <= kBodyMaxLen) {
        std::string raw(total, '\0');
        size_t received = 0;
        while (received < total) {
            const int r = httpd_req_recv(req, &raw[received], total - received);
            if (r <= 0) break;
            received += static_cast<size_t>(r);
        }
        if (received == total) {
            // 切分与解码的次序是契约（20261025_moe-net-fix）：必须**先**按原始字节按 `&` 切出
            // key=value，**再**对每个 value 做 UrlDecode。浏览器端以 encodeURIComponent 编码，
            // 若先整包解码，value 中还原出的 `&` / `=` 会提前终结该字段 —— 密码含特殊字符时
            // 被截断/破坏后照常存 NVS，连接必然 4 次握手失败（reason=15，moe 真机实测复现）。
            std::string ssid;
            std::string password;
            std::string ssid_raw;
            std::string pass_raw;
            if (FormValue(raw, "ssid", &ssid_raw) && FormValue(raw, "password", &pass_raw)) {
                ssid = UrlDecode(ssid_raw);
                password = UrlDecode(pass_raw);
            }
            ok = !ssid.empty() && ssid.size() <= kSsidMaxLen && password.size() <= kPassMaxLen &&
                 Provision::SaveWifiCredential(ssid.c_str(), password.c_str());
        }
    }

    // 先结束本次 HTTP 请求再投递出口事件：避免配置页服务在 handler 未返回时被停止。
    // 中文响应必须显式声明 charset（HTTP 头 + 页面 meta 双保险），否则浏览器按默认编码
    // 解码 UTF-8 中文会乱码。
    if (ok) {
        // 凭据已保存 ⇒ 真正尝试连接 WiFi（REQ-14）：连接成功由网络事件 kNetworkUp 驱动退出
        // 配网态，此处不直接判定「配网成功」、也不再投 kProvisionOk。
        printf("[provision] 凭据已保存，正在尝试连接 WiFi\n");
        if (self != nullptr) {
            self->last_connect_error_.clear();
            self->sta_retry_count_ = 0;   // 重置重连计数（REQ-20：新一轮连接尝试）
            self->connecting_ = true;   // 标记连接中：配置页渲染「正在连接」提示
            Board* board = (self->app_ != nullptr) ? self->app_->GetBoard() : nullptr;
            NetworkDevice* net = (board != nullptr) ? board->GetNetwork() : nullptr;
            if (net != nullptr) {
                // 触发真实连接（REQ-14）：QEMU 补投 kNetworkUp 模拟成功；WiFi 板起 STA 连接。
                const esp_err_t rc = net->ConnectWifi();
                if (rc == ESP_ERR_NOT_SUPPORTED) {
                    // 无 WiFi 连接的直连设备（理论不进入配网）：沿用 Init 补投 kNetworkUp。
                    net->Init();
                }
            }
        }

        const std::string page = self->BuildConfigPage("");
        httpd_resp_set_type(req, "text/html; charset=utf-8");
        return httpd_resp_send(req, page.c_str(), HTTPD_RESP_USE_STRLEN);
    }

    // 失败：不用 httpd_resp_send_err（其内部用 text/plain 且不含 charset，中文必乱码），
    // 自行设置状态、UTF-8 类型后发送结果页。
    httpd_resp_set_status(req, "400 Bad Request");
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_send(req, kSaveFailHtml, HTTPD_RESP_USE_STRLEN);
    if (self != nullptr) {
        EventBus::Instance().Post(
            kProvisionEventBase, static_cast<int32_t>(ProvisionEventId::kProvisionFail),
            nullptr, 0);
    }
    return ESP_OK;
}

}  // namespace framework
