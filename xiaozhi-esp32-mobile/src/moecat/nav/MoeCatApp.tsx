/**
 * MoeCatApp：应用唯一根容器（design.md §1.4 控制流主干）。
 * 装配链：MoeCatStoreProvider → LaunchGate（守卫链）→ MoeCatCommProvider → NavigationContainer
 * → BottomTabs（4 主入口，每入口一条独立 native-stack，AC-3/CHK-2）+ 自绘 MoeCatTabBar（DEC-1）。
 * 机制层不注册任何守卫（AC-24/AC-29）；旧小智界面不再挂载（AC-24/AC-26，文件与单测保留 AC-25）。
 */
import React, { useEffect, useRef } from 'react';
import { NavigationContainer, StackActions, type NavigationContainerRef } from '@react-navigation/native';
import { createBottomTabNavigator, type BottomTabBarProps } from '@react-navigation/bottom-tabs';
import { createNativeStackNavigator, type NativeStackNavigationOptions } from '@react-navigation/native-stack';
import { MoeCatStoreProvider } from '../store/MoeCatStoreProvider';
import { LaunchGate } from '../launch/LaunchGate';
import { MoeCatCommProvider } from '../comm/MoeCatCommProvider';
import { MOECAT_SCREENS, MAIN_TABS, findScreen } from './registry';
import type { MoeCatScreenDef, MoeCatTab } from './registry';
import { MoeCatTabBar } from './MoeCatTabBar';
import { PlaceholderScreen } from './PlaceholderScreen';
import { withScreenShell } from './ScreenShell';
import { __setNavRef, registerAndroidBackHandler, type NavRefLike } from './index';

const BottomTabs = createBottomTabNavigator();

/** 占位骨架包装：屏名/返回一律由统一外壳承接（MC-1：占位屏不再自绘返回控件），骨架只呈 owner 与设备摘要 */
function makePlaceholderWrapper(def: MoeCatScreenDef): React.ComponentType {
  const Wrapper = () => <PlaceholderScreen owner={def.owner} />;
  Wrapper.displayName = `Placeholder(${def.id})`;
  return Wrapper;
}

/** 每屏的挂载组件：占位兜底 + 按 header 声明决定是否套统一外壳（AC-50/53；判定只看显式声明 DEC-20） */
function makeScreenComponent(def: MoeCatScreenDef): React.ComponentType<any> {
  const inner = def.component ?? makePlaceholderWrapper(def);
  return def.header !== 'none' ? withScreenShell(def, inner) : inner;
}

/** 每主入口一条独立栈（CHK-2 定稿：主入口各自独立栈，切入口不互相进栈，AC-3） */
function makeTabStack(tab: MoeCatTab): React.ComponentType {
  const Stack = createNativeStackNavigator();
  const stackOptions: NativeStackNavigationOptions = { headerShown: false };
  // 屏清单在渲染期从注册表现取（仍是 26 项单源；注册行改动后新装配即生效，AC-53）
  const TabStack = () => (
    <Stack.Navigator initialRouteName={MOECAT_SCREENS.filter((s) => s.tab === tab)[0]?.id} screenOptions={stackOptions}>
      {MOECAT_SCREENS.filter((s) => s.tab === tab).map((s) => (
        <Stack.Screen key={s.id} name={s.id} component={makeScreenComponent(s)} />
      ))}
    </Stack.Navigator>
  );
  TabStack.displayName = `TabStack(${tab})`;
  return TabStack;
}

const TabHome = makeTabStack('home');
const TabAI = makeTabStack('ai');
const TabSleep = makeTabStack('sleep');
const TabMe = makeTabStack('me');

/** 自绘 TabBar 渲染器（模块级，避免渲染期定义组件） */
const renderTabBar = (props: BottomTabBarProps): React.ReactElement | null => <MoeCatTabBar {...props} />;

export function MoeCatApp(): React.ReactElement {
  const navContainerRef = useRef<NavigationContainerRef<Record<string, object | undefined>>>(null);

  // 导航单例装配：navigateTo/goBack 与 Android 返回键口径（AC-33）都经由该引用
  useEffect(() => {
    const adapter: NavRefLike = {
      navigate: (name, params) => navContainerRef.current?.navigate(name, params),
      replace: (name, params) => {
        // 同栈主页面状态交换（StackActions.replace，保持栈根 index=0，导航呈现不变 AC-4）
        navContainerRef.current?.dispatch(StackActions.replace(name as string, params as Record<string, object> | undefined));
      },
      goBack: () => navContainerRef.current?.goBack(),
      canGoBack: () => navContainerRef.current?.canGoBack() ?? false,
      getCurrentRoute: () => {
        const route = navContainerRef.current?.getCurrentRoute();
        return route ? { name: route.name } : undefined;
      },
      getState: () => navContainerRef.current?.getState() as NavRefLike['getState'] extends () => infer S ? S : never,
    };
    __setNavRef(adapter);
    const unregisterBack = registerAndroidBackHandler();
    return () => {
      unregisterBack();
      __setNavRef(null);
    };
  }, []);

  return (
    <MoeCatStoreProvider>
      <LaunchGate>
        <MoeCatCommProvider>
          <NavigationContainer ref={navContainerRef}>
            <BottomTabs.Navigator
              initialRouteName="home"
              tabBar={renderTabBar}
              screenOptions={{
                headerShown: false,
              }}
            >
              {MAIN_TABS.map((entry) => {
                const Stack = entry.tab === 'home' ? TabHome : entry.tab === 'ai' ? TabAI : entry.tab === 'sleep' ? TabSleep : TabMe;
                return <BottomTabs.Screen key={entry.tab} name={entry.tab} component={Stack} />;
              })}
            </BottomTabs.Navigator>
          </NavigationContainer>
        </MoeCatCommProvider>
      </LaunchGate>
    </MoeCatStoreProvider>
  );
}

export { MOECAT_SCREENS, findScreen };
