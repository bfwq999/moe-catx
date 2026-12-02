// 睡眠主题场景定义（scene.json）解析与动态场景构造（sleep 组件 T-5；spec F-1 AC-13）。
//
// 场景定义随主题包容器（SLTP v1）下发：服务端新增主题时，场景效果参数随包到达，
// 设备**无需改代码或重新烧录**即可渲染新场景（data-model §5.3）。
//
// 回落链（调用方负责）：包内无 scene.json / 解析非法 → 引擎内置同名场景 → 静态底图。
//
// 本模块只做「JSON → 引擎可消费的场景」；场景描述结构见 sleep_fx.h 的 sfx_scene_t。

#ifndef SLEEP_SCENE_DEF_H_
#define SLEEP_SCENE_DEF_H_

#include <cstdint>
#include <string>
#include <vector>

extern "C" {
#include "sleep_fx.h"  // sfx_scene_t / sfx_effect_t / sfx_star_t / sfx_key_t
}

namespace app {

// 动态场景：持有解析得到的场景描述（内存随对象生命周期释放）
class SleepSceneDef {
 public:
  SleepSceneDef() = default;
  ~SleepSceneDef();
  SleepSceneDef(const SleepSceneDef&) = delete;
  SleepSceneDef& operator=(const SleepSceneDef&) = delete;

  // 解析场景定义 JSON 并构造场景；失败返回 false（此时不持有任何场景）
  // JSON 结构（data-model §5.3）：{"schema":1,"id":"rain","effects":[...]}
  //   effects[] 每项：{"type":int,"rect":[x0,y0,x1,y1],"p":[...16],
  //                   "stars":[[x,y,period,phase,peak]],"keys":[[t,eye,mouth]]}
  bool LoadFromJson(const std::string& json, std::string* err);

  // 释放已加载场景（幂等）
  void Reset();

  // 引擎可消费的场景（未加载时返回 nullptr）
  const sfx_scene_t* scene() const { return scene_; }

  bool valid() const { return scene_ != nullptr; }

 private:
  std::vector<uint8_t> block_;  // 场景描述内存块（场景 + 附属数组 + id 字符串）
  sfx_scene_t* scene_ = nullptr;
};

}  // namespace app

#endif  // SLEEP_SCENE_DEF_H_
