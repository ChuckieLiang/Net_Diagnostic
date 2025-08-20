#ifndef NIC_MANAGER_H
#define NIC_MANAGER_H

#include <string>
#include <vector>
#include <map>
#include <thread>
#include <mutex>
#include <atomic>
#include <netlink/netlink.h>
#include <netlink/msg.h>

/**
 * @brief 网卡状态变化回调函数类型定义
 * 
 * 当网卡状态发生变化时（up/down）会调用此回调函数
 * 
 * @param nic 网卡名称
 * @param status 网卡状态 ("up" 或 "down")
 * @param user_data 用户数据指针
 */
using NICStatusCallback = void (*)(const std::string& nic, const std::string& status, void* user_data);

/**
 * @brief 网卡管理器类
 * 
 * 负责监控系统中网卡的状态变化，维护活跃网卡列表。
 * 使用netlink与内核通信，实时获取网卡状态变化信息。
 */
class NICManager {
public:
    /**
     * @brief 构造函数
     * 初始化网卡管理器
     */
    NICManager();
    
    /**
     * @brief 析构函数
     * 清理资源，停止监控线程
     */
    ~NICManager();
    
    /**
     * @brief 启动网卡监控
     * 
     * 创建netlink套接字，启动监控线程，开始监听网卡状态变化
     * 
     * @param callback 状态变化回调函数
     * @param user_data 用户数据指针
     * @return true 启动成功, false 启动失败
     */
    bool startMonitor(NICStatusCallback callback = nullptr, void* user_data = nullptr);
    
    /**
     * @brief 停止网卡监控
     * 
     * 安全地停止监控线程，关闭netlink套接字
     */
    void stopMonitor();
    
    /**
     * @brief 获取活跃网卡列表
     * 
     * 返回当前处于up状态且具备上网能力的网卡列表
     * 
     * @return 活跃网卡名称列表
     */
    std::vector<std::string> getActiveNics();
    
    /**
     * @brief 检查网卡是否活跃
     * 
     * 查询指定网卡是否处于活跃状态
     * 
     * @param nic 网卡名称
     * @return true 网卡活跃, false 网卡不活跃
     */
    bool isNicActive(const std::string& nic);
    
private:
    /**
     * @brief 监控循环函数
     * 
     * 在独立线程中运行，持续接收和处理netlink消息
     */
    void monitorLoop();
    
    /**
     * @brief 处理netlink消息
     * 
     * 解析netlink消息，提取网卡状态变化信息
     * 
     * @param nlh netlink消息头指针
     */
    void handleNetlinkMsg(struct nlmsghdr* nlh);
    
    /**
     * @brief 更新网卡状态
     * 
     * 更新内部网卡状态映射，并触发回调函数
     * 
     * @param nic 网卡名称
     * @param is_up 网卡是否处于up状态
     */
    void updateNicStatus(const std::string& nic, bool is_up);
    
    int nl_sock_;                     // netlink套接字，用于与内核通信
    std::atomic<bool> running_;       // 运行标志，控制监控线程生命周期
    std::thread monitor_thread_;      // 监控线程
    std::map<std::string, bool> nic_status_;  // 网卡状态映射 {网卡名: 是否活跃}
    std::mutex nic_mutex_;            // 互斥锁，保护网卡状态映射的并发访问
    NICStatusCallback status_callback_;  // 状态变化回调函数指针
    void* callback_user_data_;        // 回调函数用户数据指针
};

#endif // NIC_MANAGER_H