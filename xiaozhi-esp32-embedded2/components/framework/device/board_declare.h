#ifndef FRAMEWORK_DEVICE_BOARD_DECLARE_H_
#define FRAMEWORK_DEVICE_BOARD_DECLARE_H_

#include "device/board.h"

// 板级声明宏（REQ-9 / REQ-12）：框架的**板级公共 API**（REQ-12 上收，各板不再自带拷贝）。
//
// 在板级 .cc 末尾调用本宏，导出唯一的板级工厂定义：
//   FRAMEWORK_DECLARE_BOARD(framework::QemuBoard);
// 展开为：
//   namespace framework { Board* CreateBoard() { return new QemuBoard(); } }
//
// 设计要点（镜像 embedded 的 DECLARE_BOARD）：
//   - 每个板级组件（components/board_<board>/）提供一个**强定义**；项目级 choice BOARD_TYPE
//     只选中一个板型，未被选中的板级组件注册为空组件（不编译板级源），
//     因此链接期恰好只有一份 CreateBoard() 生效实现；
//   - 被选中的板级组件以 WHOLE_ARCHIVE 注册，使强定义无条件进入链接、
//     确定性覆盖 `device/board.cc` 的弱符号兜底（避免弱定义先被解析而遮蔽板级工厂）；
//   - `device/board.cc` 的弱兜底用于「未选中任何板型」，此时返回 nullptr。
#define FRAMEWORK_DECLARE_BOARD(BOARD_CLASS_NAME)                  \
    namespace framework {                                          \
    Board* CreateBoard() { return new BOARD_CLASS_NAME(); }         \
    }

#endif  // FRAMEWORK_DEVICE_BOARD_DECLARE_H_
