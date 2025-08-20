#ifndef CONFIG_MANAGER_H
#define CONFIG_MANAGER_H

#include <string>
#include <vector>
#include <map>

/**
 * @brief 配置管理器类
 * 
 * 负责加载和管理网络诊断服务的配置参数。
 * 支持从配置文件读取参数，提供默认值。
 */
class ConfigManager {
public:
    /**
     * @brief 构造函数
     * 
     * 初始化配置管理器，设置默认配置值
     */
    ConfigManager();
    
    /**
     * @brief 析构函数
     * 
     * 使用默认析构函数
     */
    ~ConfigManager() = default;
    
    /**
     * @brief 加载配置文件
     * 
     * 从指定路径读取配置文件，解析配置项
     * 
     * @param path 配置文件路径
     * @return true 加载成功, false 加载失败
     */
    bool load(const std::string& path);
    
    /**
     * @brief 获取Ping超时时间
     * 
     * @return Ping超时时间（毫秒）
     */
    int getPingTimeout() const { return ping_timeout_; }
    
    /**
     * @brief 获取Ping间隔时间
     * 
     * @return Ping间隔时间（毫秒）
     */
    int getPingInterval() const { return ping_interval_; }
    
    /**
     * @brief 获取默认Ping目标主机列表
     * 
     * @return 默认Ping目标主机列表
     */
    const std::vector<std::string>& getDefaultPingHosts() const { return default_ping_hosts_; }
    
    /**
     * @brief 获取TCP监控间隔时间
     * 
     * @return TCP监控间隔时间（毫秒）
     */
    int getTCPMonitorInterval() const { return tcp_monitor_interval_; }
    
    /**
     * @brief 设置Ping超时时间
     * 
     * @param timeout Ping超时时间（毫秒）
     */
    void setPingTimeout(int timeout) { ping_timeout_ = timeout; }
    
    /**
     * @brief 设置Ping间隔时间
     * 
     * @param interval Ping间隔时间（毫秒）
     */
    void setPingInterval(int interval) { ping_interval_ = interval; }
    
private:
    int ping_timeout_;          // Ping超时时间(ms)
    int ping_interval_;         // Ping间隔时间(ms)
    std::vector<std::string> default_ping_hosts_;  // 默认Ping目标主机列表
    int tcp_monitor_interval_;  // TCP监控间隔(ms)
    
    /**
     * @brief 解析配置项
     * 
     * 解析配置文件中的一行配置项
     * 
     * @param line 配置项行
     */
    void parseConfigLine(const std::string& line);
};

#endif // CONFIG_MANAGER_H