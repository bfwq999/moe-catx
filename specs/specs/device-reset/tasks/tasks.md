# 任务清单：device-reset（在途）

## 20261202_device-info-align 第二轮（恢复出厂，batchId -03）
本需求目标：订阅 `factory_reset`，回报先行→清 NVS/littlefs→重启进配网。
本需求独立验证：host 单测 + QEMU（帧序/清空重启/失败不重启/端到端）全绿。
- [x] T1 单测先红：AC-1~3 派生落 `test/test_reset/`，先跑失败；验收点↔AC-1~3；文件范围仅该目录；验证命令 host 定向。
- [x] T2 IT-1/IT-2 先红：`test/test_reset/test_reset_it.cc`（accepted 先行/清空重启进配网/失败不重启/重新绑定），先跑失败；验收点↔IP-1/2、IT-1/2；验证命令 QEMU 定向。
- [x] T3 实现：`main/reset/`（ResetService 订阅+编排+esp_restart）+ `components/framework/storage/` 新增 littlefs `Format()` 封装；不清系统分区；验收点↔AC-1/2；依赖 T1/T2；验证命令 host+QEMU。
- [x] T4 上报策略+回填：`reset_report_policy` 纯函数 + 回填 IT-1/IT-2 测试类；验收点↔AC-1/3；依赖 T3；验证命令全绿+回填。
