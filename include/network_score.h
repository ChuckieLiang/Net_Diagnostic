#ifndef NETWORK_SCORE_H
#define NETWORK_SCORE_H

#include "icmp_ping.h"
#include "wifi_monitor.h"
#include "tcp_monitor.h"
#include "nic_manager.h"

/**
 * @brief 网络评分器类
 * 
 * 综合多个网络指标计算整体网络质量评分。
 * 评分范围为0-100，分数越高表示网络质量越好。
 */
class NetworkScore {
public:
    /**
     * @brief 构造函数
     * 
     * 初始化网络评分器，保存各功能模块的指针
     * 
     * @param ping ICMP ping工具指针
     * @param wifi WiFi监控器指针
     * @param tcp TCP监控器指针
     * @param nic_manager 网卡管理器指针
     */
    NetworkScore(ICMPPing* ping, WiFiMonitor* wifi, TCPMonitor* tcp, NICManager* nic_manager);
    
    /**
     * @brief 析构函数
     * 
     * 使用默认析构函数
     */
    ~NetworkScore() = default;
    
    /**
     * @brief 计算网络质量评分
     * 
     * 综合考虑以下指标计算网络质量评分：
     * 1. Ping往返时延 (40分)
     * 2. WiFi信号强度 (30分)
     * 3. TCP丢包率 (30分)
     * 
     * @return 网络质量评分（0-100）
     */
    int calculateScore();
    
private:
    ICMPPing* ping_;          // ICMP ping工具指针
    WiFiMonitor* wifi_;       // WiFi监控器指针
    TCPMonitor* tcp_;         // TCP监控器指针
    NICManager* nic_manager_; // 网卡管理器指针
};

#endif // NETWORK_SCORE_H