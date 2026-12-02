# 数据模型：moecat-protocol（协议屏）

> 本组件无状态中心分区、无持久化键、无服务端端点；仅登记两屏的注册表项与本地文本资源。

## 1. 屏幕注册表（本协议屏）

| # | 屏标识 | 名称 | kind | 归属栈 | 归属需求 | 入边 |
|---|---|---|---|---|---|---|
| 1 | `ServiceAgreement` | 用户服务协议 | sub | `null` | `20261106_moecat-protocol` | 登录界面（moecat-auth）协议名链接 `navigateTo('ServiceAgreement')` |
| 2 | `PrivacyPolicy` | 隐私政策 | sub | `null` | `20261106_moecat-protocol` | 登录界面（moecat-auth）协议名链接 `navigateTo('PrivacyPolicy')` |

- 两屏均 `tab=null`：不入底部导航栈、不呈现导航（INV-6），由导航容器压入/弹出。
- 注册点：moecat-app 的 `MOECAT_SCREENS`（外壳导航拓扑单一注册点），owner 指向本需求 ID。

## 2. 本地文本资源（随包内置，零网络）

| 资源 id | 文件 | 语种 | 说明 |
|---|---|---|---|
| `agreement.service` | `src/moecat/screens/agreement/assets/service.md` | `zh`（本期） | 用户服务协议正文长文 |
| `agreement.privacy` | `src/moecat/screens/agreement/assets/privacy.md` | `zh`（本期） | 隐私政策正文长文 |

- 缺文件 → 缺省占位文案（不白屏）；多语言文本推迟到真实多语言需求（i18n 键域 `agreement.*` 仅登记标题等 UI 文案）。
