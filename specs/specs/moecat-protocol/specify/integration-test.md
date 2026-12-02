# 集成测试设计：moecat-protocol（协议屏）

> 集成点矩阵：跨单元（登录界面 ↔ 导航容器 ↔ 协议屏 ↔ 本地文本）。

## 1. 集成点矩阵

| IP | 跨单元链路 | 承接 AC | 测试类 |
|---|---|---|---|
| IP-1 | 登录界面 `navigateTo` → 导航压入 `tab=null` 协议屏 → 返回登录界面 | AC-2, AC-6 | `MoeCatAgreementIT` |

## 2. 集成测试

- **IT-1 `MoeCatAgreementIT`**：渲染登录界面 → 点「用户服务协议」→ 断言当前屏 id=`ServiceAgreement`、底部导航不呈现、`tab=null` 不入栈 → 断言长文非空（本地文本已加载、零网络）→ 点返回 → 断言恢复登录界面；同法验证「隐私政策」→ `PrivacyPolicy`。（缺口：无——链路由 moecat-app 导航机制承载，本协议只补跨组件目标闭环断言）

## 3. 单元测试（按 AC 派生）

- AC-1 → 断言注册表含两屏且 `tab=null`/owner 正确；AC-3 → 桩缺失文件断言缺省占位 + 网络桩 0 调用；AC-4 → 静态扫描色值/文案字面量各 0；AC-5 → 静态断言 fetch/WebSocket/分区写入/守卫注册命中 0。

**缺口数：0**
