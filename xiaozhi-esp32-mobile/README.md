# 小智移动端（XiaoZhi Mobile）

基于 **React Native 0.86** 的跨平台移动应用，用于连接并管理
[xiaozhi-esp32](https://github.com/78/xiaozhi-esp32) 设备。一套代码同时支持 **iOS** 与 **Android**。

## 技术栈

- React Native `0.86.0` / React `19.2.3`
- TypeScript
- `@react-native/screen` 等官方模板依赖
- `react-native-safe-area-context`（安全区适配）

## 目录结构

```
.
├── App.tsx                 # 应用入口（小智主题欢迎页）
├── index.js                # RN 注册入口
├── android/                # Android 原生工程（Gradle）
├── ios/                    # iOS 原生工程（Xcode / CocoaPods）
├── __tests__/              # Jest 单元测试
├── metro.config.js         # Metro 打包配置
├── babel.config.js         # Babel 配置
└── tsconfig.json           # TypeScript 配置
```

## 环境要求

| 平台 | 操作系统 | 工具链 |
| :--- | :--- | :--- |
| Android | Windows / macOS / Linux | Android SDK、JDK 17、Node ≥ 22.11 |
| iOS | macOS（必需） | Xcode、CocoaPods、Node ≥ 22.11 |

> 注意：iOS 真机/模拟器构建只能在 macOS 上进行。本仓库当前在 Linux/WSL 下开发，仅可构建 Android；iOS 需在 Mac 上执行 `pod install` 后构建。

## 常用命令

```bash
# 安装依赖（已执行）
npm install

# 启动 Metro 开发服务器
npm start

# 运行 Android（需连接设备或模拟器，且已配置 ANDROID_HOME）
npm run android

# 运行 iOS（仅 macOS，首次需先 pod install）
cd ios && pod install && cd ..
npm run ios

# 类型检查
npx tsc --noEmit

# 单元测试
npm test

# Lint
npm run lint
```

## 应用标识

| 平台 | 标识符 |
| :--- | :--- |
| Android applicationId | `com.xiaozhimobile` |
| iOS Bundle Identifier | `org.reactjs.native.example.XiaozhiMobile`（可在 `ios/XiaozhiMobile/Info.plist` 与 `project.pbxproj` 中修改） |
| 显示名称 | `小智` |

## 后续规划

- 设备配网（Wi-Fi / 蓝牙）
- 实时对话状态与表情展示
- 远程控制（MCP 协议对接 xiaozhi-esp32 的 MCP 服务）
