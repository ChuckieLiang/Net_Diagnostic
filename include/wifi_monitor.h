#ifndef WIFI_MONITOR_H
#define WIFI_MONITOR_H

#include <string>
#include <sys/un.h>

/**
 * @brief WiFi监控器类
 * 
 * 负责检测WiFi网卡信号强度。通过与wpa_supplicant服务通信获取RSSI值。
 * RSSI（Received Signal Strength Indicator）表示接收信号强度，值越大表示信号越好。
 */
class WiFiMonitor {
public:
    /**
     * @brief 构造函数
     * 
     * 初始化WiFi监控器，设置默认的wpa_supplicant路径
     */
    WiFiMonitor();
    
    /**
     * @brief 析构函数
     * 
     * 清理资源
     */
    ~WiFiMonitor();
    
    /**
     * @brief 检查是否为WiFi网卡
     * 
     * 通过网卡名称和系统文件检测判断是否为WiFi网卡
     * 
     * @param nic 网卡名称
     * @return true 是WiFi网卡, false 不是WiFi网卡
     */
    bool isWiFiNic(const std::string& nic);
    
    /**
     * @brief 获取WiFi信号强度(RSSI)
     * 
     * 通过与wpa_supplicant通信获取指定WiFi网卡的信号强度
     * 
     * @param nic WiFi网卡名称
     * @return RSSI值（dBm），负值表示信号强度，-1000表示获取失败
     */
    int getRSSI(const std::string& nic);
    
    /**
     * @brief 设置wpa_supplicant套接字路径
     * 
     * 设置wpa_supplicant控制接口的套接字路径
     * 
     * @param path wpa_supplicant套接字路径
     */
    void setWpaSupplicantPath(const std::string& path) { wpa_supplicant_path_ = path; }
    
private:
    /**
     * @brief 与wpa_supplicant建立连接
     * 
     * 创建UNIX域套接字并连接到指定网卡的wpa_supplicant控制接口
     * 
     * @param nic 网卡名称
     * @return 套接字描述符，负值表示失败
     */
    int connectToWpaSupplicant(const std::string& nic);
    
    /**
     * @brief 发送命令到wpa_supplicant
     * 
     * 通过套接字向wpa_supplicant发送命令并获取响应
     * 
     * @param sock_fd 套接字描述符
     * @param cmd 命令字符串
     * @return 响应字符串
     */
    std::string sendCommand(int sock_fd, const std::string& cmd);
    
    std::string wpa_supplicant_path_;  // wpa_supplicant套接字路径，通常是/var/run/wpa_supplicant
};

#endif // WIFI_MONITOR_H