#include "tcp_monitor.h"
#include <fstream>
#include <sstream>
#include <iomanip>
#include <iostream>
#include <thread>
#include <arpa/inet.h>

TCPMonitor::TCPMonitor() : running_(false) {}

TCPMonitor::~TCPMonitor() {
    stopMonitor();
}

bool TCPMonitor::startMonitor(int interval_ms) {
    if (running_) {
        return true;
    }
    
    running_ = true;
    monitor_thread_ = std::thread(&TCPMonitor::monitorLoop, this, interval_ms);
    
    return true;
}

void TCPMonitor::stopMonitor() {
    if (running_) {
        running_ = false;
        if (monitor_thread_.joinable()) {
            monitor_thread_.join();
        }
    }
}

void TCPMonitor::monitorLoop(int interval_ms) {
    while (running_) {
        parseTcpConnections();
        std::this_thread::sleep_for(std::chrono::milliseconds(interval_ms));
    }
}

void TCPMonitor::parseTcpConnections() {
    std::ifstream file("/proc/net/tcp");
    if (!file.is_open()) {
        std::cerr << "Failed to open /proc/net/tcp: " << strerror(errno) << std::endl;
        return;
    }
    
    std::map<std::string, TCPConnection> new_connections;
    std::string line;
    
    // 跳过表头
    std::getline(file, line);
    
    // 解析每一行连接信息
    while (std::getline(file, line)) {
        std::istringstream iss(line);
        std::vector<std::string> parts;
        std::string part;
        
        // 分割字段
        while (iss >> part) {
            parts.push_back(part);
        }
        
        // 确保有足够的字段
        if (parts.size() < 12) {
            continue;
        }
        
        TCPConnection conn;
        
        // 解析本地IP和端口
        size_t colon_pos = parts[1].find(':');
        if (colon_pos == std::string::npos) {
            continue;
        }
        
        // IP地址是十六进制的，需要转换
        std::string local_ip_hex = parts[1].substr(0, colon_pos);
        uint32_t ip_int;
        std::stringstream ss;
        ss << std::hex << local_ip_hex;
        ss >> ip_int;
        struct in_addr ip_addr;
        ip_addr.s_addr = ip_int;
        conn.local_ip = inet_ntoa(ip_addr);
        
        // 端口也是十六进制的
        std::string local_port_hex = parts[1].substr(colon_pos + 1);
        ss.clear();
        ss << std::hex << local_port_hex;
        ss >> conn.local_port;
        
        // 解析远程IP和端口
        colon_pos = parts[2].find(':');
        if (colon_pos == std::string::npos) {
            continue;
        }
        
        std::string remote_ip_hex = parts[2].substr(0, colon_pos);
        ss.clear();
        ss << std::hex << remote_ip_hex;
        ss >> ip_int;
        ip_addr.s_addr = ip_int;
        conn.remote_ip = inet_ntoa(ip_addr);
        
        std::string remote_port_hex = parts[2].substr(colon_pos + 1);
        ss.clear();
        ss << std::hex << remote_port_hex;
        int remote_port;
        ss >> remote_port;
        conn.remote_port = remote_port;
        
        // 解析总发包数和重传数
        ss.clear();
        ss << std::hex << parts[10];  // 总发包数
        ss >> conn.total_packets;
        
        ss.clear();
        ss << std::hex << parts[9];   // 重传数
        ss >> conn.retrans_packets;
        
        // 保存到映射中，使用"local_ip:local_port"作为键
        std::string key = conn.local_ip + ":" + std::to_string(conn.local_port);
        new_connections[key] = conn;
    }
    
    // 更新连接映射
    std::lock_guard<std::mutex> lock(conn_mutex_);
    connections_.swap(new_connections);
}

float TCPMonitor::getLossRate(const std::string& local_ip, int local_port) {
    std::string key = local_ip + ":" + std::to_string(local_port);
    std::lock_guard<std::mutex> lock(conn_mutex_);
    
    auto it = connections_.find(key);
    if (it == connections_.end() || it->second.total_packets == 0) {
        return -1.0f;  // 表示没有找到连接或没有数据包
    }
    
    // 计算丢包率（重传数/总发包数）
    return (float)it->second.retrans_packets / it->second.total_packets * 100;
}

std::vector<TCPConnection> TCPMonitor::getConnections() {
    std::lock_guard<std::mutex> lock(conn_mutex_);
    std::vector<TCPConnection> conns;
    
    for (const auto& pair : connections_) {
        conns.push_back(pair.second);
    }
    
    return conns;
}
