#include <iostream>
#include <vector>
#include <string>
#include <thread>
#include <mutex>
#include <chrono>
#include <future>
#include <cstring>
#include <unistd.h>
#include <ifaddrs.h>          // 用于获取网络接口信息
#include <netinet/in.h>       // 提供网络地址结构定义
#include <netinet/ip.h>       // IP协议相关定义
#include <netinet/ip_icmp.h>  // ICMP协议相关定义
#include <sys/socket.h>       // 套接字操作函数
#include <sys/ioctl.h>        // I/O控制操作
#include <arpa/inet.h>        // 提供IP地址转换函数
#include <signal.h>           // 信号处理

// 日志宏定义：自动添加时间戳，区分信息和错误类型
#define LOG_INFO(msg) std::cout << "[INFO][" << get_current_time() << "] " << msg << std::endl
#define LOG_ERROR(msg) std::cerr << "[ERROR][" << get_current_time() << "] " << msg << std::endl

/**
 * @brief 获取当前时间戳，格式为YYYY-MM-DD HH:MM:SS
 * @return 格式化的时间字符串
 */
std::string get_current_time() {
    // 获取当前系统时间
    auto now = std::chrono::system_clock::now();
    // 转换为time_t类型（秒级时间戳）
    auto in_time_t = std::chrono::system_clock::to_time_t(now);
    // 格式化时间字符串
    char buffer[20];
    strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M:%S", localtime(&in_time_t));
    return buffer;
}

/**
 * @brief 动态获取系统中所有网络接口（网卡）的名称
 * @return 网卡名称列表（如eth0、wlan0等）
 */
std::vector<std::string> get_network_interfaces() {
    struct ifaddrs *ifap, *ifa;  // 用于遍历网络接口的结构体
    std::vector<std::string> interfaces;  // 存储网卡名称的容器
    
    // 获取系统中所有网络接口的信息
    getifaddrs(&ifap);
    
    // 遍历所有网络接口
    for (ifa = ifap; ifa != nullptr; ifa = ifa->ifa_next) {
        // 筛选出AF_PACKET类型（链路层接口）的网卡
        if (ifa->ifa_addr && ifa->ifa_addr->sa_family == AF_PACKET) {
            interfaces.push_back(ifa->ifa_name);
        }
    }
    
    // 释放资源
    freeifaddrs(ifap);
    return interfaces;
}

/**
 * @brief 异步解析DNS主机名到IP地址
 * @param hostname 要解析的主机名（如"8.8.8.8"或"google.com"）
 * @return 包含解析结果的future对象，结果为IP地址字符串（解析失败则为空）
 */
std::future<std::string> resolve_dns_async(const std::string& hostname) {
    // 使用std::async创建异步任务
    return std::async(std::launch::async, [&hostname]() {
        struct addrinfo hints, *res;  // 用于DNS解析的结构体
        memset(&hints, 0, sizeof(hints));  // 初始化结构体
        
        hints.ai_family = AF_UNSPEC;     // 不限制地址族（IPv4或IPv6）
        hints.ai_socktype = SOCK_STREAM; // 指定套接字类型
        
        // 执行DNS解析
        int status = getaddrinfo(hostname.c_str(), nullptr, &hints, &res);
        if (status != 0) {
            LOG_ERROR("DNS解析失败: " << hostname << " - " << gai_strerror(status));
            return std::string{};  // 解析失败返回空字符串
        }
        
        // 提取IP地址并转换为字符串
        char ipstr[INET6_ADDRSTRLEN];  // 存储IP地址字符串
        void* addr;
        
        // 判断是IPv4还是IPv6地址
        if (res->ai_family == AF_INET) {
            // IPv4地址处理
            addr = &((struct sockaddr_in*)res->ai_addr)->sin_addr;
        } else {
            // IPv6地址处理
            addr = &((struct sockaddr_in6*)res->ai_addr)->sin6_addr;
        }
        
        // 将二进制IP地址转换为点分十进制字符串
        inet_ntop(res->ai_family, addr, ipstr, sizeof(ipstr));
        std::string ip(ipstr);
        
        // 释放资源
        freeaddrinfo(res);
        return ip;
    });
}

/**
 * @brief 计算ICMP数据包的校验和（用于验证数据包完整性）
 * @param buf 数据包缓冲区指针
 * @param len 数据包长度
 * @return 计算得到的校验和
 */
unsigned short calculate_checksum(void* buf, int len) {
    unsigned short* ptr = (unsigned short*)buf;
    unsigned long sum = 0;
    
    // 累加所有16位数据
    while (len > 1) {
        sum += *ptr++;
        len -= sizeof(unsigned short);
    }
    
    // 处理剩余的8位数据（如果有）
    if (len) {
        sum += *(unsigned char*)ptr;
    }
    
    // 将高16位与低16位相加，直到结果为16位
    while (sum >> 16) {
        sum = (sum & 0xFFFF) + (sum >> 16);
    }
    
    // 返回取反后的校验和
    return (unsigned short)(~sum);
}

/**
 * @brief 发送ICMP Echo请求（Ping）并计算往返时间（RTT）
 * @param interface_name 要使用的网卡名称（空字符串表示不指定）
 * @param ip 目标IP地址
 * @param timeout_ms 超时时间（毫秒）
 * @return 往返时间（毫秒），失败返回-1
 */
double ping(const std::string& interface_name, const std::string& ip, int timeout_ms = 1000) {
    // 创建原始套接字（使用ICMP协议）
    int sockfd;
    if ((sockfd = socket(AF_INET, SOCK_RAW, IPPROTO_ICMP)) < 0) {
        LOG_ERROR("无法创建原始套接字（需要 root 权限）");
        return -1;
    }
    
    // 绑定到指定网卡（如果指定了网卡）
    if (interface_name != "") {
        if (setsockopt(sockfd, SOL_SOCKET, SO_BINDTODEVICE, 
                      interface_name.c_str(), interface_name.size()) < 0) {
            LOG_ERROR("绑定网卡失败: " << interface_name);
            close(sockfd);
            return -1;
        }
    }
    
    // 设置目标地址信息
    struct sockaddr_in dest_addr;
    memset(&dest_addr, 0, sizeof(dest_addr));
    dest_addr.sin_family = AF_INET;
    inet_pton(AF_INET, ip.c_str(), &dest_addr.sin_addr);  // 转换IP地址
    
    // 构造ICMP Echo请求包
    icmp icmphdr;
    icmphdr.icmp_type = ICMP_ECHO;       // ICMP类型：Echo请求
    icmphdr.icmp_code = 0;               // 代码：0
    icmphdr.icmp_id = getpid();          // ID：当前进程ID（用于匹配响应）
    icmphdr.icmp_seq = 1;                // 序列号：1
    icmphdr.icmp_cksum = 0;              // 校验和：先设为0
    // 设置时间戳（用于计算RTT）
    gettimeofday((struct timeval*)&icmphdr.icmp_timestamp, NULL);
    // 计算校验和
    icmphdr.icmp_cksum = calculate_checksum(&icmphdr, sizeof(icmp));
    
    // 发送ICMP请求
    if (sendto(sockfd, &icmphdr, sizeof(icmp), 0, 
              (struct sockaddr*)&dest_addr, sizeof(dest_addr)) < 0) {
        LOG_ERROR("发送 ICMP 请求失败");
        close(sockfd);
        return -1;
    }
    
    // 等待响应（使用select实现超时机制）
    fd_set readfds;
    FD_ZERO(&readfds);
    FD_SET(sockfd, &readfds);
    
    struct timeval tv;
    tv.tv_sec = timeout_ms / 1000;       // 秒数
    tv.tv_usec = (timeout_ms % 1000) * 1000;  // 微秒数
    
    // 等待套接字可读（有响应数据）
    if (select(sockfd + 1, &readfds, nullptr, nullptr, &tv) <= 0) {
        LOG_ERROR("Ping 超时: " << ip);
        close(sockfd);
        return -1;
    }
    
    // 接收响应数据
    char buffer[1024];
    socklen_t addr_len = sizeof(dest_addr);
    ssize_t n = recvfrom(sockfd, buffer, sizeof(buffer), 0, 
                        (struct sockaddr*)&dest_addr, &addr_len);
    if (n < 0) {
        LOG_ERROR("接收 ICMP 响应失败");
        close(sockfd);
        return -1;
    }
    
    // 计算往返时间（RTT）
    struct timeval tv2;
    gettimeofday(&tv2, NULL);  // 获取接收响应时的时间
    
    // 计算毫秒级RTT
    double rtt = (tv2.tv_sec - icmphdr.icmp_timestamp.tv_sec) * 1000.0 +
                 (tv2.tv_usec - icmphdr.icmp_timestamp.tv_usec) / 1000.0;
    
    // 关闭套接字
    close(sockfd);
    return rtt;
}

/**
 * @brief 线程函数：定时Ping指定的DNS服务器
 * @param interface_name 要使用的网卡名称
 * @param dns_server DNS服务器地址或主机名
 * @param log_mutex 日志输出的互斥锁（保证线程安全）
 * @param stop_flag 停止标志（用于优雅退出线程）
 */
void ping_dns_servers(const std::string& interface_name, const std::string& dns_server, 
                     std::mutex& log_mutex, std::atomic<bool>& stop_flag) {
    // 循环执行，直到收到停止信号
    while (!stop_flag.load()) {
        // 异步解析DNS服务器的IP地址
        auto future_ip = resolve_dns_async(dns_server);
        std::string ip = future_ip.get();  // 等待解析完成
        if (ip.empty()) {
            std::this_thread::sleep_for(std::chrono::seconds(10));
            continue;
        }
        
        // 执行Ping操作
        double rtt = ping(interface_name, ip);
        
        // 输出结果（使用互斥锁保证日志输出不混乱）
        if (rtt >= 0) {
            std::lock_guard<std::mutex> lock(log_mutex);
            LOG_INFO("网卡: " << interface_name << " | DNS: " << dns_server 
                    << " | IP: " << ip << " | RTT: " << rtt << " ms");
        } else {
            std::lock_guard<std::mutex> lock(log_mutex);
            LOG_ERROR("网卡: " << interface_name << " | DNS: " << dns_server << " | Ping 失败");
        }
        
        // 等待10秒后再次执行
        std::this_thread::sleep_for(std::chrono::seconds(10));
    }
}

// 全局停止标志（原子变量，线程安全）
std::atomic<bool> g_stop_flag(false);

/**
 * @brief 信号处理函数：处理程序退出信号（如Ctrl+C）
 * @param sig 收到的信号值
 */
void signal_handler(int sig) {
    g_stop_flag.store(true);  // 设置停止标志
    LOG_INFO("收到信号 " << sig << "，准备退出程序");
}

int main() {
    // 注册信号处理函数，捕获SIGINT（Ctrl+C）和SIGTERM（终止信号）
    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);

    // 获取系统中所有网卡
    std::vector<std::string> interfaces = get_network_interfaces();
    if (interfaces.empty()) {
        LOG_ERROR("未找到可用网卡");
        return 1;
    }

    // 要监控的DNS服务器列表（示例：Google DNS和Cloudflare DNS）
    std::vector<std::string> dns_servers = {"8.8.8.8", "1.1.1.1"};

    // 线程管理：存储所有工作线程
    std::vector<std::thread> threads;
    // 日志互斥锁：确保多线程输出日志时不混乱
    std::mutex log_mutex;

    // 为每个网卡+DNS服务器组合创建一个线程
    for (const auto& interface : interfaces) {
        for (const auto& dns : dns_servers) {
            threads.emplace_back(ping_dns_servers,  // 线程函数
                               interface,           // 网卡名称
                               dns,                 // DNS服务器
                               std::ref(log_mutex), // 日志互斥锁（引用传递）
                               std::ref(g_stop_flag)); // 停止标志（引用传递）
        }
    }

    // 等待所有线程完成
    for (auto& t : threads) {
        if (t.joinable()) {
            t.join();
        }
    }

    LOG_INFO("程序已退出");
    return 0;
}
