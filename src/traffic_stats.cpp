#include "traffic_stats.h"
#include <iostream>
#include <chrono>
#include <thread>

/**
 * @brief 构造函数
 * 
 * 初始化流量统计器
 */
TrafficStats::TrafficStats() 
    : running_(false), 
      monitor_interval_(10000),
      bpf_fd_(-1) {
    // 初始化eBPF程序（实际实现需要根据具体需求编写）
}

/**
 * @brief 析构函数
 * 
 * 清理资源，停止监控线程
 */
TrafficStats::~TrafficStats() {
    stopMonitor();
    // 清理eBPF程序资源
}

/**
 * @brief 启动流量监控
 * 
 * 启动eBPF程序和独立线程，开始收集流量统计数据
 * 
 * @param interval_ms 监控间隔（毫秒），默认10秒
 * @return true 启动成功, false 启动失败
 */
bool TrafficStats::startMonitor(int interval_ms) {
    if (running_) {
        return true;
    }
    
    monitor_interval_ = interval_ms;
    
    // 初始化eBPF程序
    // 这里需要加载和附加eBPF程序来跟踪网络流量
    // 实际实现需要使用libbpf或其他eBPF库
    
    // 示例代码，实际实现会更复杂
    /*
    if (!initEBPF()) {
        std::cerr << "Failed to initialize eBPF program" << std::endl;
        return false;
    }
    */
    
    // 启动监控线程
    running_ = true;
    monitor_thread_ = std::thread(&TrafficStats::monitorLoop, this, interval_ms);
    
    std::cout << "Traffic statistics monitor started with interval " 
              << interval_ms << "ms" << std::endl;
    
    return true;
}

/**
 * @brief 停止流量监控
 * 
 * 安全地停止监控线程和eBPF程序
 */
void TrafficStats::stopMonitor() {
    if (!running_) {
        return;
    }
    
    running_ = false;
    if (monitor_thread_.joinable()) {
        monitor_thread_.join();
    }
    
    // 清理eBPF程序
    // detachAndCleanupEBPF();
    
    std::cout << "Traffic statistics monitor stopped" << std::endl;
}

/**
 * @brief 监控循环函数
 * 
 * 在独立线程中运行，定期收集和处理流量统计数据
 * 
 * @param interval_ms 监控间隔（毫秒）
 */
void TrafficStats::monitorLoop(int interval_ms) {
    while (running_) {
        collectStats();
        calculateRates();
        
        // 等待下一个周期
        std::this_thread::sleep_for(std::chrono::milliseconds(interval_ms));
    }
}

/**
 * @brief 收集流量统计数据
 * 
 * 从eBPF映射中读取流量统计数据
 */
void TrafficStats::collectStats() {
    // 这里需要从eBPF映射中读取数据
    // 实际实现需要使用libbpf或其他eBPF库
    
    /*
    示例实现思路：
    1. 从eBPF映射中读取连接信息和统计数据
    2. 解析五元组信息（源IP、目的IP、源端口、目的端口、协议）
    3. 获取关联的进程信息
    4. 更新current_stats_映射
    */
    
    std::lock_guard<std::mutex> lock(stats_mutex_);
    previous_stats_ = current_stats_;
    current_stats_.clear();
    
    // 模拟收集数据
    // 实际实现需要从eBPF映射中读取真实数据
    /*
    ConnectionStats stats;
    stats.src_ip = "192.168.1.100";
    stats.dst_ip = "8.8.8.8";
    stats.src_port = 54321;
    stats.dst_port = 53;
    stats.protocol = 17; // UDP
    stats.bytes = 1024;
    stats.packets = 10;
    stats.process_id = 1234;
    stats.process_name = "dns_client";
    
    std::string key = stats.src_ip + ":" + std::to_string(stats.src_port) + 
                      "->" + stats.dst_ip + ":" + std::to_string(stats.dst_port) +
                      ":" + std::to_string(stats.protocol);
    
    current_stats_[key] = stats;
    */
}

/**
 * @brief 计算流量速率
 * 
 * 根据两次采样数据计算Bps和PPS
 */
void TrafficStats::calculateRates() {
    std::lock_guard<std::mutex> lock(stats_mutex_);
    stats_with_rates_.clear();
    
    // 计算每个连接的速率
    for (const auto& pair : current_stats_) {
        const std::string& key = pair.first;
        const ConnectionStats& current = pair.second;
        
        ConnectionStats with_rate = current;
        
        // 查找上一次的统计数据
        auto prev_it = previous_stats_.find(key);
        if (prev_it != previous_stats_.end()) {
            const ConnectionStats& previous = prev_it->second;
            
            // 计算时间间隔（秒）
            double time_delta = monitor_interval_ / 1000.0;
            
            // 计算速率
            if (time_delta > 0) {
                with_rate.bytes = (current.bytes - previous.bytes) / time_delta;
                with_rate.packets = (current.packets - previous.packets) / time_delta;
            }
        } else {
            // 如果是新连接，使用当前值计算平均速率
            double time_delta = monitor_interval_ / 1000.0;
            if (time_delta > 0) {
                with_rate.bytes = current.bytes / time_delta;
                with_rate.packets = current.packets / time_delta;
            }
        }
        
        stats_with_rates_[key] = with_rate;
    }
}

/**
 * @brief 获取所有连接的流量统计信息
 * 
 * 返回当前所有连接的流量统计信息，包括速率计算结果
 * 
 * @return 连接流量统计信息列表
 */
std::vector<ConnectionStats> TrafficStats::getConnectionStats() {
    std::lock_guard<std::mutex> lock(stats_mutex_);
    std::vector<ConnectionStats> result;
    
    for (const auto& pair : stats_with_rates_) {
        result.push_back(pair.second);
    }
    
    return result;
}

/**
 * @brief 根据进程ID获取连接统计信息
 * 
 * 返回指定进程的所有连接统计信息
 * 
 * @param pid 进程ID
 * @return 连接流量统计信息列表
 */
std::vector<ConnectionStats> TrafficStats::getProcessStats(int pid) {
    std::lock_guard<std::mutex> lock(stats_mutex_);
    std::vector<ConnectionStats> result;
    
    for (const auto& pair : stats_with_rates_) {
        const ConnectionStats& stats = pair.second;
        if (stats.process_id == pid) {
            result.push_back(stats);
        }
    }
    
    return result;
}