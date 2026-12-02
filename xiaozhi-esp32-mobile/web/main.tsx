/**
 * Web 入口：用 AppRegistry 把 App 挂载到页面 #root。
 * 与 iOS / Android 共用同一个 App.tsx，实现一套代码三端运行。
 */
import { AppRegistry } from 'react-native';
import '../src/assets/fonts/fonts.css'; // DEC-3：Fredoka @font-face（仅 Web；原生注册见 react-native.config.js）
import App from '../App';

const APP_NAME = 'XiaozhiMobile';

AppRegistry.registerComponent(APP_NAME, () => App);

AppRegistry.runApplication(APP_NAME, {
  rootTag: (globalThis as any).document.getElementById('root'),
});
