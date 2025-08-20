#include "network_score.h"
#include <numeric>
#include <iostream>

NetworkScore::NetworkScore(ICMPPing* ping, WiFiMonitor* wifi, TCPMonitor* tcp, NICManager* nic_manager)
    : ping_(ping), wifi_(wifi), tcp_(tcp), nic_manager_(nic_manager) {}

int NetworkScore::calculateScore() {
    if (!ping_ || !wifi_ || !tcp_ || !nic_manager_) {
        return 0;
    }
    
    int score = 0;
    auto active_nics = nic_manager_->getActiveNics();
    
    if (active_nics.empty()) {
        return 0;  // 没有活跃网卡
    }
    
    // 1. 计算Ping RTT评分 (40分)
    std::vector<int> rtt_values;
    std::vector<std::string> test_hosts = {"8.8.8.8", "114.114.114.114"};
    
    for (const std::string& host : test_hosts) {
        for (const std::string& nic : active_nics) {
            int rtt = ping_->ping(nic, host, 1000);
            if (rtt > 0) {
                rtt_values.push_back(rtt);
            }
        }
    }
    
    if (!rtt_values.empty()) {
        int avg_rtt = std::accumulate(rtt_values.begin(), rtt_values.end(), 0) / rtt_values.size();
        
        // RTT评分：<50ms=40分, 50-100ms=30分, 100-200ms=20分, 200-500ms=10分, >500ms=0分
        if (avg_rtt < 50) {
            score += 40;
        } else if (avg_rtt < 100) {
            score += 30;
        } else if (avg_rtt < 200) {
            score += 20;
        } else if (avg_rtt < 500) {
            score += 10;
        }
    }
    
    // 2. 计算WiFi信号强度评分 (30分)
    std::vector<int> rssi_values;
    for (const std::string& nic : active_nics) {
        if (wifi_->isWiFiNic(nic)) {
            int rssi = wifi_->getRSSI(nic);
            if (rssi != -1000) {  // 有效信号值
                rssi_values.push_back(rssi);
            }
        }
    }
    
    if (!rssi_values.empty()) {
        int avg_rssi = std::accumulate(rssi_values.begin(), rssi_values.end(), 0) / rssi_values.size();
        
        // RSSI评分：>-50dBm=30分, -50~-65=20分, -65~-75=10分, <=-75=0分
        if (avg_rssi > -50) {
            score += 30;
        } else if (avg_rssi > -65) {
            score += 20;
        } else if (avg_rssi > -75) {
            score += 10;
        }
    } else {
        // 如果没有WiFi网卡，给予满分
        score += 30;
    }
    
    // 3. 计算TCP丢包率评分 (30分)
    auto connections = tcp_->getConnections();
    std::vector<float> loss_rates;
    
    for (const auto& conn : connections) {
        float loss_rate = (float)conn.retrans_packets / conn.total_packets * 100;
        if (conn.total_packets > 0 && loss_rate >= 0) {
            loss_rates.push_back(loss_rate);
        }
    }
    
    if (!loss_rates.empty()) {
        float avg_loss = std::accumulate(loss_rates.begin(), loss_rates.end(), 0.0f) / loss_rates.size();
        
        // 丢包率评分：<1%=30分, 1-3%=20分, 3-5%=10分, >5%=0分
        if (avg_loss < 1.0f) {
            score += 30;
        } else if (avg_loss < 3.0f) {
            score += 20;
        } else if (avg_loss < 5.0f) {
            score += 10;
        }
    } else {
        // 如果没有活跃TCP连接，给予满分
        score += 30;
    }
    
    return score;
}
