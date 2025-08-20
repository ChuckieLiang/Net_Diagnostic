#ifndef ICMP_PING_H
#define ICMP_PING_H

#include <string>
#include <thread>
#include <atomic>
#include <functional>
#include <netinet/ip_icmp.h>

/**
 * @brief Ping结果回调函数类型定义
 * 
 * 当执行ping操作获得结果时调用此回调函数
 * 
 * @param host 目标主机地址
 * @param rtt 往返时延（毫秒）
 */
using PingResultCallback = std::function<void(const std::string& host, int rtt)>;

/**
 * @brief ICMP Ping类
 * 
 * 实现ICMP Echo请求和响应处理，用于检测网络连通性和测量网络延迟。
 * 支持指定网卡进行ping操作，可以进行单次ping或批量ping。
 */
class ICMPPing {
public:
    /**
     * @brief 构造函数
     * 
     * 初始化ICMP ping工具，设置进程ID和初始序列号
     */
    ICMPPing();
    
    /**
     * @brief 析构函数
     * 
     * 清理资源，确保所有线程安全退出
     */
    ~ICMPPing();
    
    /**
     * @brief 发送单次Ping请求
     * 
     * 向指定主机发送ICMP Echo请求并等待响应，计算往返时延
     * 
     * @param nic 网卡名称，指定使用哪个网卡发送ping请求（空字符串表示不指定）
     * @param host 目标主机地址，可以是IP地址或域名
     * @param timeout_ms 超时时间（毫秒）
     * @return 往返时延（毫秒），负值表示失败
     */
    int ping(const std::string& nic, const std::string& host, int timeout_ms);
    
    /**
     * @brief 开始批量Ping
     * 
     * 启动一个独立线程，定期对指定网卡列表和主机列表执行ping操作
     * 
     * @param nics 网卡名称列表
     * @param hosts 主机地址列表
     * @param interval_ms ping间隔（毫秒）
     * @param callback 结果回调函数
     */
    void startBatchPing(const std::vector<std::string>& nics, 
                       const std::vector<std::string>& hosts,
                       int interval_ms,
                       PingResultCallback callback);
    
    /**
     * @brief 停止批量Ping
     * 
     * 安全地停止批量ping线程
     */
    void stopBatchPing();
    
private:
    /**
     * @brief 计算校验和
     * 
     * 计算ICMP包的校验和，确保数据完整性
     * 
     * @param addr 数据地址
     * @param len 数据长度
     * @return 校验和
     */
    uint16_t checksum(uint16_t* addr, int len);
    
    /**
     * @brief 创建原始套接字并绑定到指定网卡
     * 
     * 创建用于发送ICMP包的原始套接字，并将其绑定到指定网卡
     * 
     * @param nic 网卡名称
     * @return 套接字描述符，负值表示失败
     */
    int createRawSocket(const std::string& nic);
    
    /**
     * @brief 批量Ping循环
     * 
     * 在独立线程中运行，定期执行批量ping操作
     * 
     * @param nics 网卡名称列表
     * @param hosts 主机地址列表
     * @param interval_ms ping间隔（毫秒）
     * @param callback 结果回调函数
     */
    void batchPingLoop(const std::vector<std::string>& nics,
                      const std::vector<std::string>& hosts,
                      int interval_ms,
                      PingResultCallback callback);
    
    pid_t pid_;                       // 进程ID，用于标识ICMP包
    std::atomic<uint16_t> seq_;       // 序列号，每次ping递增
    std::atomic<bool> batch_running_; // 批量Ping运行标志
    std::thread batch_thread_;        // 批量Ping线程
};

#endif // ICMP_PING_H