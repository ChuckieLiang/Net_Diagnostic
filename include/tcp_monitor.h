#ifndef TCP_MONITOR_H
#define TCP_MONITOR_H

#include <string>
#include <thread>
#include <atomic>
#include <map>
#include <mutex>
#include <vector>

/**
 * @brief TCP连接信息结构体
 * 
 * 存储单个TCP连接的相关信息，包括本地和远程地址端口，以及数据包统计信息
 */
struct TCPConnection {
    std::string local_ip;      // 本地IP地址
    int local_port;            // 本地端口号
    std::string remote_ip;     // 远程IP地址
    int remote_port;           // 远程端口号
    uint64_t total_packets;    // 总发送数据包数
    uint64_t retrans_packets;  // 重传数据包数
};

/**
 * @brief TCP监控器类
 * 
 * 监控系统TCP连接状态，通过解析/proc/net/tcp文件获取连接信息和数据包统计。
 * 可以计算TCP连接的丢包率，用于评估网络质量。
 */
class TCPMonitor {
public:
    /**
     * @brief 构造函数
     * 
     * 初始化TCP监控器
     */
    TCPMonitor();
    
    /**
     * @brief 析构函数
     * 
     * 清理资源，停止监控线程
     */
    ~TCPMonitor();
    
    /**
     * @brief 启动TCP监控
     * 
     * 启动独立线程定期解析/proc/net/tcp文件，更新TCP连接信息
     * 
     * @param interval_ms 监控间隔（毫秒）
     * @return true 启动成功, false 启动失败
     */
    bool startMonitor(int interval_ms = 1000);
    
    /**
     * @brief 停止TCP监控
     * 
     * 安全地停止监控线程
     */
    void stopMonitor();
    
    /**
     * @brief 获取指定连接的丢包率
     * 
     * 根据本地IP和端口查找连接，计算并返回丢包率
     * 
     * @param local_ip 本地IP地址
     * @param local_port 本地端口号
     * @return 丢包率（百分比），负值表示找不到连接
     */
    float getLossRate(const std::string& local_ip, int local_port);
    
    /**
     * @brief 获取所有活跃连接
     * 
     * 返回当前所有TCP连接的信息
     * 
     * @return TCP连接信息列表
     */
    std::vector<TCPConnection> getConnections();
    
private:
    /**
     * @brief 监控循环函数
     * 
     * 在独立线程中运行，定期调用parseTcpConnections更新连接信息
     * 
     * @param interval_ms 监控间隔（毫秒）
     */
    void monitorLoop(int interval_ms);
    
    /**
     * @brief 解析/proc/net/tcp文件
     * 
     * 读取并解析/proc/net/tcp文件，提取TCP连接信息和数据包统计
     */
    void parseTcpConnections();
    
    std::map<std::string, TCPConnection> connections_;  // 连接映射，键为"本地IP:本地端口"
    std::mutex conn_mutex_;                             // 互斥锁，保护连接映射的并发访问
    std::atomic<bool> running_;                         // 运行标志，控制监控线程生命周期
    std::thread monitor_thread_;                        // 监控线程
};

#endif // TCP_MONITOR_H