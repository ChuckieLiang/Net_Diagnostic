#ifndef DBUS_INTERFACE_H
#define DBUS_INTERFACE_H

#include <dbus-c++/dbus.h>
#include "nic_manager.h"
#include "icmp_ping.h"
#include "wifi_monitor.h"
#include "tcp_monitor.h"
#include "network_score.h"
#include "config_manager.h"

/**
 * @brief 网络诊断DBus适配器类
 * 
 * 实现DBus接口，为外部应用程序提供访问网络诊断功能的接口。
 * 通过DBus方法调用和信号发射，实现与外部系统的通信。
 */
class NetworkDiagnosticAdaptor : public DBus::InterfaceAdaptor {
public:
    /**
     * @brief 构造函数
     * 
     * 初始化DBus适配器，注册所有DBus方法和信号
     * 
     * @param connection DBus连接对象
     * @param nic_manager 网卡管理器指针
     * @param icmp_ping ICMP ping工具指针
     * @param wifi_monitor WiFi监控器指针
     * @param tcp_monitor TCP监控器指针
     * @param network_score 网络评分器指针
     * @param config_manager 配置管理器指针
     */
    NetworkDiagnosticAdaptor(DBus::Connection& connection,
                            NICManager* nic_manager,
                            ICMPPing* icmp_ping,
                            WiFiMonitor* wifi_monitor,
                            TCPMonitor* tcp_monitor,
                            NetworkScore* network_score,
                            ConfigManager* config_manager);
    
    /**
     * @brief DBus方法：获取活跃网卡列表
     * 
     * 返回当前处于up状态的网卡列表
     * 
     * @return 活跃网卡名称列表
     */
    std::vector<std::string> GetActiveNics();
    
    /**
     * @brief DBus方法：执行Ping操作
     * 
     * 在指定网卡上对目标主机执行多次ping操作
     * 
     * @param nic 网卡名称
     * @param host 目标主机地址
     * @param count ping次数
     * @return 平均往返时延（毫秒）
     */
    int Ping(const std::string& nic, const std::string& host, int count);
    
    /**
     * @brief DBus方法：获取WiFi信号强度
     * 
     * 获取指定WiFi网卡的信号强度（RSSI）
     * 
     * @param nic WiFi网卡名称
     * @return RSSI值（dBm）
     */
    int GetWiFiSignal(const std::string& nic);
    
    /**
     * @brief DBus方法：获取TCP丢包率
     * 
     * 获取指定本地IP和端口的TCP连接丢包率
     * 
     * @param local_ip 本地IP地址
     * @param local_port 本地端口号
     * @return 丢包率（百分比）
     */
    double GetTCPLossRate(const std::string& local_ip, int local_port);
    
    /**
     * @brief DBus方法：获取网络质量评分
     * 
     * 综合各项指标计算网络质量评分
     * 
     * @return 网络质量评分（0-100）
     */
    int GetNetworkScore();
    
    /**
     * @brief DBus信号：网卡状态变化
     * 
     * 当网卡状态发生变化时发射此信号
     */
    DBus::Signal<void, std::string, std::string> NICStatusChanged;
    
    /**
     * @brief DBus信号：Ping结果
     * 
     * 当执行ping操作获得结果时发射此信号
     */
    DBus::Signal<void, std::string, int> PingResult;
    
private:
    NICManager* nic_manager_;          // 网卡管理器指针
    ICMPPing* icmp_ping_;              // ICMP ping工具指针
    WiFiMonitor* wifi_monitor_;        // WiFi监控器指针
    TCPMonitor* tcp_monitor_;          // TCP监控器指针
    NetworkScore* network_score_;      // 网络评分器指针
    ConfigManager* config_manager_;    // 配置管理器指针
    
    /**
     * @brief 网卡状态变化回调函数
     * 
     * 当NICManager检测到网卡状态变化时调用此函数，用于发射DBus信号
     * 
     * @param nic 网卡名称
     * @param status 网卡状态
     * @param user_data 用户数据指针（指向NetworkDiagnosticAdaptor实例）
     */
    static void nicStatusCallback(const std::string& nic, const std::string& status, void* user_data);
};

#endif // DBUS_INTERFACE_H