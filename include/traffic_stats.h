#ifndef TRAFFIC_STATS_H
#define TRAFFIC_STATS_H

#include <string>
#include <vector>
#include <map>
#include <thread>
#include <atomic>
#include <mutex>

/**
 * @brief 连接流量统计信息结构体
 * 
 * 存储基于五元组（源IP、目的IP、源端口、目的端口、协议）的连接流量统计信息
 */
struct ConnectionStats {
    std::string src_ip;        // 源IP地址
    std::string dst_ip;        // 目的IP地址
    int src_port;              // 源端口
    int dst_port;              // 目的端口
    int protocol;              // 协议类型 (TCP/UDP等)
    uint64_t bytes;            // 字节数
    uint64_t packets;          // 数据包数
    int process_id;            // 进程ID
    std::string process_name;  // 进程名称
};

/**
 * @brief 流量统计类
 * 
 * 使用eBPF技术按连接（五元组）统计网络流量，计算流量速率和包速率。
 * 每10秒读取一次数据，计算Bps（字节/秒）和PPS（包/秒）。
 */
class TrafficStats {
public:
    /**
     * @brief 构造函数
     * 
     * 初始化流量统计器
     */
    TrafficStats();
    
    /**
     * @brief 析构函数
     * 
     * 清理资源，停止监控线程
     */
    ~TrafficStats();
    
    /**
     * @brief 启动流量监控
     * 
     * 启动eBPF程序和独立线程，开始收集流量统计数据
     * 
     * @param interval_ms 监控间隔（毫秒），默认10秒
     * @return true 启动成功, false 启动失败
     */
    bool startMonitor(int interval_ms = 10000);
    
    /**
     * @brief 停止流量监控
     * 
     * 安全地停止监控线程和eBPF程序
     */
    void stopMonitor();
    
    /**
     * @brief 获取所有连接的流量统计信息
     * 
     * 返回当前所有连接的流量统计信息，包括速率计算结果
     * 
     * @return 连接流量统计信息列表
     */
    std::vector<ConnectionStats> getConnectionStats();
    
    /**
     * @brief 根据进程ID获取连接统计信息
     * 
     * 返回指定进程的所有连接统计信息
     * 
     * @param pid 进程ID
     * @return 连接流量统计信息列表
     */
    std::vector<ConnectionStats> getProcessStats(int pid);
    
private:
    /**
     * @brief 监控循环函数
     * 
     * 在独立线程中运行，定期收集和处理流量统计数据
     * 
     * @param interval_ms 监控间隔（毫秒）
     */
    void monitorLoop(int interval_ms);
    
    /**
     * @brief 收集流量统计数据
     * 
     * 从eBPF映射中读取流量统计数据
     */
    void collectStats();
    
    /**
     * @brief 计算流量速率
     * 
     * 根据两次采样数据计算Bps和PPS
     */
    void calculateRates();
    
    std::map<std::string, ConnectionStats> current_stats_;  // 当前统计信息
    std::map<std::string, ConnectionStats> previous_stats_; // 上一次统计信息
    std::map<std::string, ConnectionStats> stats_with_rates_; // 包含速率的统计信息
    
    std::mutex stats_mutex_;        // 互斥锁，保护统计数据的并发访问
    std::atomic<bool> running_;     // 运行标志，控制监控线程生命周期
    std::thread monitor_thread_;    // 监控线程
    int monitor_interval_;          // 监控间隔（毫秒）
    
    // eBPF相关成员变量
    int bpf_fd_;                    // eBPF程序文件描述符
    // 其他eBPF相关字段将根据具体实现添加
};

#endif // TRAFFIC_STATS_H