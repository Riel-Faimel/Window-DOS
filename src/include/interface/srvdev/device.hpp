#ifndef __include_interface_srvdev_device_hpp
#define __include_interface_srvdev_device_hpp

#include <String>

/**
 * 设备的通用控制面：参数化命令 + 状态。
 * control 取代原来的 Cluster::cmd，签名保持不变。
 */
class DeviceControl {
public:
    virtual ~DeviceControl() = default;

    virtual unsigned control(unsigned cmd, String param, void *argv, unsigned argc) = 0;
    virtual void status() = 0;
};

#endif
