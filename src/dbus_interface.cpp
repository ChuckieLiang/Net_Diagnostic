#include "dbus_interface.h"
#include <iostream>

NetworkDiagnosticAdaptor::NetworkDiagnosticAdaptor(DBus::Connection& connection,
                                                  NICManager* nic_manager,
                                                  ICMPPing* icmp_ping,
                                                  WiFiMonitor* wifi_monitor,
                                                  TCPMonitor* tcp_monitor,
                                                  NetworkScore* network_score,
                                                  ConfigManager* config_manager)
    : DBus::InterfaceAdaptor("com.network.diagnostic"),
      nic_manager_(nic_manager),
      icmp_ping_(icmp_ping),
      wifi_monitor_(wifi_monitor),
      tcp_monitor_(tcp_monitor),
      network_score_(network_score),
      config_manager_(config_manager) {
    // 注册网卡状态变化回调
    if (nic_manager_) {
        nic_manager_->startMonitor(&NetworkDiagnosticAdaptor::nicStatusCallback, this);
    }
}

std::vector<std::string> NetworkDiagnosticAdaptor::GetActiveNics() {
    if (nic_manager_) {
        return nic_manager_->getActiveNics();
    }
    return std::vector<std::string>();
}

int NetworkDiagnosticAdaptor::Ping(const std::string& nic, const std::string& host, int count) {
    if (!icmp_ping_ || count <= 0) {
        return -1;
    }
    
    int total_rtt = 0;
    int success_count = 0;
    
    for (int i = 0; i < count; ++i) {
        int rtt = icmp_ping_->ping(nic, host, config_manager_ ? config_manager_->getPingTimeout() : 1000);
        if (rtt >= 0) {
            total_rtt += rtt;
            success_count++;
            PingResult(host, rtt);  // 发送信号
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    
    return success_count > 0 ? (total_rtt / success_count) : -1;
}

int NetworkDiagnosticAdaptor::GetWiFiSignal(const std::string& nic) {
    if (wifi_monitor_) {
        return wifi_monitor_->getRSSI(nic);
    }
    return -1000;
}

double NetworkDiagnosticAdaptor::GetTCPLossRate(const std::string& local_ip, int local_port) {
    if (tcp_monitor_) {
        return tcp_monitor_->getLossRate(local_ip, local_port);
    }
    return -1.0;
}

int NetworkDiagnosticAdaptor::GetNetworkScore() {
    if (network_score_) {
        return network_score_->calculateScore();
    }
    return 0;
}

void NetworkDiagnosticAdaptor::nicStatusCallback(const std::string& nic, const std::string& status, void* user_data) {
    NetworkDiagnosticAdaptor* adaptor = static_cast<NetworkDiagnosticAdaptor*>(user_data);
    if (adaptor) {
        adaptor->NICStatusChanged(nic, status);
    }
}
