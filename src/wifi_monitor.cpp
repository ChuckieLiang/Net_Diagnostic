#include "wifi_monitor.h"
#include <unistd.h>
#include <cstring>
#include <iostream>
#include <fstream>

WiFiMonitor::WiFiMonitor() : wpa_supplicant_path_("/var/run/wpa_supplicant") {}

WiFiMonitor::~WiFiMonitor() {}

bool WiFiMonitor::isWiFiNic(const std::string& nic) {
    // 检查网卡是否为无线网卡（通常名称包含"wlan"或"wifi"）
    if (nic.find("wlan") != std::string::npos || 
        nic.find("wifi") != std::string::npos) {
        return true;
    }
    
    // 检查/sys/class/net/nic/type文件，无线网卡类型为802.11
    std::string type_path = "/sys/class/net/" + nic + "/type";
    std::ifstream file(type_path);
    if (file.is_open()) {
        std::string type;
        file >> type;
        if (type == "772") {  // 802.11无线网卡类型值为772
            return true;
        }
    }
    
    return false;
}

int WiFiMonitor::connectToWpaSupplicant(const std::string& nic) {
    // 创建UNIX域套接字
    int sock_fd = socket(AF_UNIX, SOCK_DGRAM, 0);
    if (sock_fd < 0) {
        std::cerr << "Failed to create socket: " << strerror(errno) << std::endl;
        return -1;
    }
    
    // 设置本地地址
    struct sockaddr_un local_addr;
    memset(&local_addr, 0, sizeof(local_addr));
    local_addr.sun_family = AF_UNIX;
    std::string local_path = "/tmp/wpa_ctrl_" + std::to_string(getpid()) + "_" + nic;
    strncpy(local_addr.sun_path, local_path.c_str(), sizeof(local_addr.sun_path) - 1);
    
    // 绑定本地地址
    unlink(local_path.c_str());  // 确保路径不存在
    if (bind(sock_fd, (struct sockaddr*)&local_addr, sizeof(local_addr)) < 0) {
        std::cerr << "Failed to bind socket: " << strerror(errno) << std::endl;
        close(sock_fd);
        return -1;
    }
    
    // 设置服务器地址
    struct sockaddr_un server_addr;
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sun_family = AF_UNIX;
    std::string server_path = wpa_supplicant_path_ + "/" + nic;
    strncpy(server_addr.sun_path, server_path.c_str(), sizeof(server_addr.sun_path) - 1);
    
    // 连接到wpa_supplicant
    if (connect(sock_fd, (struct sockaddr*)&server_addr, sizeof(server_addr)) < 0) {
        std::cerr << "Failed to connect to wpa_supplicant: " << strerror(errno) << std::endl;
        close(sock_fd);
        unlink(local_path.c_str());
        return -1;
    }
    
    return sock_fd;
}

std::string WiFiMonitor::sendCommand(int sock_fd, const std::string& cmd) {
    if (sock_fd < 0) {
        return "";
    }
    
    // 发送命令
    if (send(sock_fd, cmd.c_str(), cmd.length(), 0) < 0) {
        std::cerr << "Failed to send command: " << strerror(errno) << std::endl;
        return "";
    }
    
    // 接收响应
    char buffer[4096];
    ssize_t len = recv(sock_fd, buffer, sizeof(buffer) - 1, 0);
    if (len < 0) {
        std::cerr << "Failed to receive response: " << strerror(errno) << std::endl;
        return "";
    }
    
    buffer[len] = '\0';
    return std::string(buffer);
}

int WiFiMonitor::getRSSI(const std::string& nic) {
    if (!isWiFiNic(nic)) {
        std::cerr << nic << " is not a WiFi interface" << std::endl;
        return -1000;  // 表示错误
    }
    
    // 尝试通过wpa_supplicant获取RSSI
    int sock_fd = connectToWpaSupplicant(nic);
    if (sock_fd < 0) {
        // 尝试备选方法：读取/sys/class/net/nic/wireless/rssi
        std::string rssi_path = "/sys/class/net/" + nic + "/wireless/rssi";
        std::ifstream file(rssi_path);
        if (file.is_open()) {
            int rssi;
            file >> rssi;
            return rssi;
        }
        return -1000;
    }
    
    // 发送SIGNAL_POLL命令获取信号信息
    std::string response = sendCommand(sock_fd, "SIGNAL_POLL");
    close(sock_fd);
    
    // 解析响应中的RSSI值
    size_t pos = response.find("RSSI=");
    if (pos != std::string::npos) {
        int rssi;
        if (sscanf(response.c_str() + pos, "RSSI=%d", &rssi) == 1) {
            return rssi;
        }
    }
    
    return -1000;
}
