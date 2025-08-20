#ifndef NET_DIAGNOSTIC_H
#define NET_DIAGNOSTIC_H

#include <dbus-c++/glib-integration.h>
#include "nic_manager.h"
#include "icmp_ping.h"
#include "wifi_monitor.h"
#include "tcp_monitor.h"
#include "network_score.h"
#include "config_manager.h"
#include "dbus_interface.h"
#include "traffic_stats.h"
#include "ai_analyzer.h"

/**
 * @brief 主诊断服务类
 * 
 * 这是网络诊断系统的核心类，负责协调所有子模块的工作。
 * 它整合了网络接口监控、ICMP ping、WiFi信号检测、TCP连接监控等功能。
 */
class NetDiagnostic {
public:
    /**
     * @brief 构造函数
     * 初始化网络诊断服务
     */
    NetDiagnostic();
    
    /**
     * @brief 析构函数
     * 清理资源，确保所有线程安全退出
     */
    ~NetDiagnostic();
    
    /**
     * @brief 初始化服务
     * 
     * 加载配置文件，初始化各功能模块，建立DBus连接
     * 
     * @param config_path 配置文件路径，如果为空则使用默认配置
     * @return true 初始化成功, false 初始化失败
     */
    bool init(const std::string& config_path = "");
    
    /**
     * @brief 运行服务主循环
     * 
     * 启动DBus事件循环，开始处理外部请求和内部监控任务
     */
    void run();
    
    /**
     * @brief 停止服务
     * 
     * 安全地停止所有监控线程和网络活动
     */
    void stop();
    
private:
    DBus::Glib::BusDispatcher dispatcher_;  // DBus调度器，用于处理DBus事件
    DBus::Connection connection_;           // DBus连接对象
    NICManager nic_manager_;                // 网卡管理器，监控网卡状态变化
    ICMPPing icmp_ping_;                    // ICMP Ping工具，用于网络连通性检测
    WiFiMonitor wifi_monitor_;              // WiFi监控器，获取WiFi信号强度
    TCPMonitor tcp_monitor_;                // TCP监控器，监控TCP连接状态
    TrafficStats traffic_stats_;            // 流量统计器，监控网络流量
    AIAnalyzer ai_analyzer_;                // AI分析器，智能分析网络状况
    ConfigManager config_manager_;          // 配置管理器，处理配置文件
    NetworkScore* network_score_;           // 网络质量评分器，计算整体网络质量
    NetworkDiagnosticAdaptor* dbus_adaptor_;// DBus适配器，处理外部DBus请求
    std::atomic<bool> running_;             // 运行标志，控制服务生命周期
};

#endif // NET_DIAGNOSTIC_H