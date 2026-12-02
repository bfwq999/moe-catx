#ifndef FRAMEWORK_DEVICE_CAMERA_H_
#define FRAMEWORK_DEVICE_CAMERA_H_

#include "device/device_base.h"

namespace framework {

// D9 摄像头（device-state-machine.md §13）。
// 影像采集外设：输出帧供 AI 对话「看」能力消费，**不产主线 A 状态事件**。
class CameraDevice : public Device {
public:
    virtual bool Capture() { return false; }
};

}  // namespace framework

#endif  // FRAMEWORK_DEVICE_CAMERA_H_
