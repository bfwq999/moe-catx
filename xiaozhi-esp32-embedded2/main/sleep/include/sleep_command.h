// 睡眠命令解析（sleep 组件，spec F-3）：JSON 对象形式与文本短形式归一化为同一命令结构。
//
// 命令集仅四条（volume / brightness / timer / screen），不得自行增删（F-3 不变量）。
// 本模块为纯逻辑、零板级依赖，host 可直接编译单测（可测性基线）。

#ifndef SLEEP_COMMAND_H_
#define SLEEP_COMMAND_H_

#include <string>

namespace app {

// 命令集（与 spec F-3 命令表一致）
enum class SleepCommandId {
  kVolume,      // 播放音量 0..100
  kBrightness,  // 屏幕亮度 0..100
  kTimer,       // 睡眠定时 0..1440 分钟（0 = 取消 / 不限时）
  kScreen,      // 熄屏 / 亮屏（熄屏停动画）
  kUnknown,
};

struct SleepCommand {
  SleepCommandId id = SleepCommandId::kUnknown;
  int value = 0;           // volume / brightness / timer 的数值
  bool on = false;         // screen：true=亮屏，false=熄屏
  bool has_value = false;  // 数值型命令是否带值；screen 为 false 时表示「切换」
};

// 解析一行命令（JSON 对象 {"cmd":...,"value":...} 或短形式 "volume 40"）。
// 行长上限由调用方（串口/REPL 通道）截断后传入，本函数不假设行尾换行。
// 成功返回 true；失败返回 false 且 err 置错误码：
//   bad_json（JSON 解析失败）/ bad_cmd（空行或未知命令）/ bad_value（缺参、类型错、越界）
bool ParseSleepCommand(const std::string& line, SleepCommand* out, std::string* err);

// 构造应答 JSON（spec F-3）：成功 {"ok":true}；
// 失败 {"ok":false,"error":"<code>","detail":"..."}（detail 为空时省略该字段）。
std::string MakeSleepResponse(bool ok, const char* error = nullptr,
                              const char* detail = nullptr);

}  // namespace app

#endif  // SLEEP_COMMAND_H_
