#ifndef FRAMEWORK_DEVICE_DEVICES_H_
#define FRAMEWORK_DEVICE_DEVICES_H_

// D1–D10 抽象设备基类聚合头（device-state-machine.md §13 设备清单）。
// 每个设备一个独立头文件、基类内聚其专属接口、事件 id 与载荷类型。
//
// 产**硬件事实**事件的设备：Board(D0 主板) / Pmu(D3) / Network(D6) / Rtc(D7) / Imu(D2)；
// 其中 Imu 的 kShake 是否参与状态迁移由订阅方决定，设备不预设语义。
// 其余为渲染 / 致动消费者：Touch(D1) / Display(D4) / Codec(D5) / Led(D8) / Camera(D9) / Lamp(D10)。
//
// 事件 base 由框架统一发牌（event_bases.h）；应用语义事件由主工程产生（REQ-15④）。
#include "device/camera.h"
#include "device/codec.h"
#include "device/display.h"
#include "device/imu.h"
#include "device/lamp.h"
#include "device/led.h"
#include "device/network.h"
#include "device/pmu.h"
#include "device/rtc.h"
#include "device/touch.h"

#endif  // FRAMEWORK_DEVICE_DEVICES_H_
