#include "device/board.h"

namespace framework {

// 板级工厂兜底（REQ-9 / REQ-12）：板级实现位于各**独立板级组件** components/board_<board>/，
// 由 FRAMEWORK_DECLARE_BOARD(CLASS)（框架公共头 device/board_declare.h）导出**强定义** CreateBoard()。
// 本处提供**弱符号兜底**，用于「未选中任何板型」：
//   - 选中板型时，被选中的板级组件以 WHOLE_ARCHIVE 注册、其强定义无条件进入链接，
//     确定性覆盖本弱定义 → 同一时刻仅一个生效实现；
//   - 未选中时返回 nullptr，表示「无具体板级」，业务层应容忍。
#if defined(__GNUC__)
__attribute__((weak))
#endif
Board* CreateBoard() {
    return nullptr;
}

}  // namespace framework
