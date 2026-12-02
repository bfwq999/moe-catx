#pragma once
/* dh_load_gate.h — 接管水位门禁纯判定（specs/digital-human F-12 / AC-86，
 * 20261108_dh-gate-rightsize）。
 *
 * 从 digital_human.cc 的 DigitalHuman::EnsureLoaded 抽出门禁判定（与
 * dh_display_gate.h / digital_human_gate.h 同范式）：判定逻辑零依赖
 * （不引任何 IDF / RTOS / 框架头），host 可直接编译进 Unity 单元测试。
 *
 * 口径（design §10）：20261026 改流式逐素材装载（AC-70）、20261102 改懒展开
 * （AC-83）后，装载**单次分配峰值**已降到「单素材展开 518400B」
 * （RGBA8888 360×360），真实失效模式是 design §8 预言的「总量不足」而非
 * 「连续块不足」。旧门禁 kLoadFloor=2200KB 要求「最大连续块 ≥ 整工作集
 * （画布 0.52MB + 包 1.16MB + 余量）」是整包一次性驻留时代的过期不变量，
 * 与流式装载口径错配——真机第二次接管（空闲 5.39MB / 最大块 2.13MB）仅差
 * ~24KB 即被拒，数字人第二次唤醒不出画。
 *
 * 改为两道独立底线、同时满足才放行：
 *   ① 总量底线 kLoadTotalFloor：空闲 PSRAM ≥ 工作集（承载「总量不足」失效）；
 *   ② 连续块底线 kLoadContigFloor：最大连续块 ≥ 最大单次分配（AC-70 单素材
 *      展开峰值 518400B + 余量；亦覆盖画布单块 259200B），承载「连续块不足」失效。
 */

namespace app {

// 工作集底线（画布×2 ≈0.52MB + 压缩常驻 ≈1.16MB + 运行余量），作用于空闲总量。
constexpr size_t kLoadTotalFloor = 2200u * 1024u;

// 最大单次分配底线：AC-70 单素材展开峰值 518400B + ~250KB 余量（亦覆盖画布 259200B）。
// 不再要求连续块容纳整工作集（旧门禁过期不变量）。
constexpr size_t kLoadContigFloor = 768u * 1024u;

// 口径自洽静态断言（AC-86）：连续块底线须 ≥ 单素材展开峰值，且连续块底线 < 总量底线
// （双底线口径不退化成单一连续块门禁）。编译期即锁死，防常量被改坏后口径漂移。
static_assert(kLoadContigFloor >= 518400u,
              "kLoadContigFloor 必须 ≥ AC-70 单素材展开峰值 518400B");
static_assert(kLoadContigFloor < kLoadTotalFloor,
              "kLoadContigFloor 必须小于 kLoadTotalFloor（双底线口径）");

/* 接管水位门禁：空闲 / 最大连续块两道底线同时满足才放行。
 * 入参 free_psram   = heap_caps_get_free_size(MALLOC_CAP_SPIRAM)；
 *       largest_block = heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM)。
 * 纯函数、零依赖，供 EnsureLoaded（运行期查真实水位）与 host UT（注入边界值）
 * 同源引用，保证两者不会各写一套判定（AC-86 防漂移）。 */
inline bool dh_load_water_ok(size_t free_psram, size_t largest_block) {
    return free_psram >= kLoadTotalFloor && largest_block >= kLoadContigFloor;
}

}  // namespace app
