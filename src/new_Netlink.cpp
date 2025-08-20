// 引入标准输入输出流库，用于控制台输入输出
#include <iostream>
// 引入向量容器库，用于存储动态数组
#include <vector>
// 引入字符串库，用于处理字符串类型数据
#include <string>
// 引入线程库，用于创建和管理线程
#include <thread>
// 引入互斥锁库，用于线程同步
#include <mutex>
// 引入无序映射库，用于存储键值对
#include <unordered_map>
// 引入文件流库，用于文件的读写操作
#include <fstream>
// 引入时间库，用于处理时间相关操作
#include <ctime>
// 引入套接字库，用于网络套接字编程
#include <sys/socket.h>
// 引入netlink协议库，用于与内核通信
#include <linux/netlink.h>
// 引入路由netlink协议库，用于路由相关操作
#include <linux/rtnetlink.h>
// 引入网络地址转换库，用于IP地址转换
#include <arpa/inet.h>
// 引入字符串处理库，用于操作C风格字符串
#include <cstring>
// 引入Unix标准库，提供系统调用接口
#include <unistd.h>
// 引入标准库，提供通用工具函数
#include <cstdlib>

// 定义网卡信息结构体（扩展索引和IP地址）
struct NicInfo {
    std::string name;       // 网卡名称（如eth0）
    int index;              // 内核分配的接口索引（用于匹配IP地址）
    bool is_up;             // 是否处于up状态
    std::string ip_addr;    // IPv4地址
};

// 回调函数类型：状态变更时触发
typedef void (*NICStatusCallback)(const NicInfo& nic, void* user_data);

// 网卡动态管理器类，用于实时监控网卡状态和IP地址变化
class NICDynamicManager {
private:
    int nl_sock_;                       // netlink套接字，用于与内核通信
    bool running_;                      // 监控状态标志，标识监控是否正在运行
    std::thread monitor_thread_;        // 监控线程，负责持续接收内核事件
    std::mutex nic_mutex_;              // 保护网卡列表的互斥锁，保证线程安全
    std::unordered_map<int, NicInfo> nic_map_;  // 用索引映射网卡信息（便于IP匹配）
    NICStatusCallback status_callback_; // 状态变更回调，当网卡状态变化时触发
    void* callback_user_data_;          // 回调用户数据，传递给回调函数的额外参数
    std::string log_file_;              // 状态变更日志文件，记录网卡状态变化

    // 获取当前时间字符串（用于日志）
    std::string getCurrentTime() {
        // 获取当前时间戳
        time_t now = time(nullptr);
        // 将时间戳转换为本地时间结构体
        struct tm tm = *localtime(&now);
        // 用于存储格式化后的时间字符串
        char buf[64];
        // 格式化时间为 "年-月-日 时:分:秒" 格式
        strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &tm);
        return buf;
    }

    // 将状态变更写入日志文件
    void logStatusChange(const NicInfo& nic) {
        // 以追加模式打开日志文件
        std::ofstream ofs(log_file_, std::ios::app);
        // 检查文件是否成功打开
        if (ofs.is_open()) {
            // 将网卡状态变更信息写入日志文件
            ofs << "[" << getCurrentTime() << "] "
                << "NIC " << nic.name << " (index: " << nic.index << ") "
                << "状态: " << (nic.is_up ? "up" : "down") << " "
                << "IP: " << (nic.ip_addr.empty() ? "无" : nic.ip_addr) << std::endl;
        }
    }

    // 解析IP地址消息并更新网卡信息
    void handleAddrMsg(struct nlmsghdr* nlh) {
        // 从netlink消息中获取IP地址消息结构体
        struct ifaddrmsg* ifaddr = (struct ifaddrmsg*)NLMSG_DATA(nlh);
        // 获取IP地址消息的属性列表
        struct rtattr* attr = IFA_RTA(ifaddr);
        // 获取IP地址消息的有效载荷长度
        int attr_len = NLMSG_PAYLOAD(nlh, sizeof(struct ifaddrmsg));
        // 用于存储解析出的IP地址
        std::string ip_addr;

        // 提取IPv4地址（忽略IPv6）
        if (ifaddr->ifa_family != AF_INET) {
            return;
        }

        // 解析IP地址属性
        while (RTA_OK(attr, attr_len)) {
            if (attr->rta_type == IFA_LOCAL) {  // 本地IP地址
                // 获取IP地址数据
                struct in_addr* ip = (struct in_addr*)RTA_DATA(attr);
                // 将IP地址转换为点分十进制字符串
                ip_addr = inet_ntoa(*ip);
                break;
            }
            // 移动到下一个属性
            attr = RTA_NEXT(attr, attr_len);
        }

        // 根据接口索引匹配网卡并更新IP
        // 加锁保证线程安全
        std::lock_guard<std::mutex> lock(nic_mutex_);
        // 在网卡映射表中查找对应索引的网卡
        auto it = nic_map_.find(ifaddr->ifa_index);
        if (it != nic_map_.end()) {
            // 更新网卡的IP地址
            it->second.ip_addr = ip_addr;
            // 触发回调和日志（IP变更也算状态变更）
            if (status_callback_) {
                status_callback_(it->second, callback_user_data_);
            }
            logStatusChange(it->second);
        }
    }

    // 解析链路状态消息（up/down）并更新网卡信息
    void handleLinkMsg(struct nlmsghdr* nlh) {
        // 从netlink消息中获取链路状态消息结构体
        struct ifinfomsg* iface = (struct ifinfomsg*)NLMSG_DATA(nlh);
        // 获取链路状态消息的属性列表
        struct rtattr* attr = IFLA_RTA(iface);
        // 获取链路状态消息的有效载荷长度
        int attr_len = NLMSG_PAYLOAD(nlh, sizeof(struct ifinfomsg));
        // 用于存储解析出的网卡信息
        NicInfo nic;
        // 记录接口索引（关键：用于匹配IP）
        nic.index = iface->ifi_index;
        // 判断网卡是否处于up且running状态
        nic.is_up = (iface->ifi_flags & IFF_UP) && (iface->ifi_flags & IFF_RUNNING);

        // 提取网卡名称
        while (RTA_OK(attr, attr_len)) {
            if (attr->rta_type == IFLA_IFNAME) {
                // 获取网卡名称
                nic.name = (char*)RTA_DATA(attr);
                break;
            }
            // 移动到下一个属性
            attr = RTA_NEXT(attr, attr_len);
        }

        // 如果未获取到网卡名称，则跳过处理
        if (nic.name.empty()) {
            return;
        }

        // 动态更新网卡列表（新增或修改）
        // 加锁保证线程安全
        std::lock_guard<std::mutex> lock(nic_mutex_);
        // 判断是否为新网卡
        bool is_new = (nic_map_.find(nic.index) == nic_map_.end());
        // 用索引作为key，确保唯一性，更新或插入网卡信息
        nic_map_[nic.index] = nic;

        // 如果是新网卡，主动查询一次IP（避免遗漏初始IP）
        if (is_new) {
            sendAddrRequest(nic.index);
        }

        // 触发回调和日志
        if (status_callback_) {
            status_callback_(nic, callback_user_data_);
        }
        logStatusChange(nic);
    }

    // 发送IP地址查询请求（针对指定接口索引）
    void sendAddrRequest(int ifindex) {
        // 分配netlink消息缓冲区
        struct nlmsghdr* nlh = (struct nlmsghdr*)malloc(NLMSG_SPACE(8192));
        if (!nlh) {
            std::cerr << "内存分配失败（IP请求）" << std::endl;
            return;
        }
        // 初始化消息缓冲区
        memset(nlh, 0, NLMSG_SPACE(8192));

        // 设置netlink消息长度
        nlh->nlmsg_len = NLMSG_SPACE(8192);
        // 设置消息类型为获取IP地址
        nlh->nlmsg_type = RTM_GETADDR;
        // 设置消息标志为请求
        nlh->nlmsg_flags = NLM_F_REQUEST;
        // 设置消息发送进程ID
        nlh->nlmsg_pid = getpid();
        // 设置随机序列号，避免冲突
        nlh->nlmsg_seq = rand();

        // 获取IP地址消息结构体
        struct ifaddrmsg* ifaddr = (struct ifaddrmsg*)NLMSG_DATA(nlh);
        // 只查IPv4地址
        ifaddr->ifa_family = AF_INET;
        // 设置要查询的接口索引
        ifaddr->ifa_index = ifindex;

        // 初始化iovec结构体
        struct iovec iov = {nlh, nlh->nlmsg_len};
        // 初始化目标地址结构体
        struct sockaddr_nl dest_addr;
        memset(&dest_addr, 0, sizeof(dest_addr));
        // 设置地址族为netlink
        dest_addr.nl_family = AF_NETLINK;

        // 初始化消息头结构体
        struct msghdr msg;
        memset(&msg, 0, sizeof(msg));
        // 设置目标地址
        msg.msg_name = &dest_addr;
        // 设置目标地址长度
        msg.msg_namelen = sizeof(dest_addr);
        // 设置iovec
        msg.msg_iov = &iov;
        // 设置iovec数量
        msg.msg_iovlen = 1;

        // 发送netlink消息
        sendmsg(nl_sock_, &msg, 0);
        // 释放消息缓冲区
        free(nlh);
    }

    // 监控循环：持续接收内核事件
    void monitorLoop() {
        // 用于存储接收到的netlink消息
        char buf[8192];
        // netlink消息头指针
        struct nlmsghdr* nlh;

        while (running_) {
            // 接收netlink消息
            ssize_t len = recv(nl_sock_, buf, sizeof(buf), 0);
            if (len < 0) {
                // 如果不是被信号中断的错误，则输出错误信息
                if (errno != EINTR) {
                    std::cerr << "接收netlink消息失败: " << strerror(errno) << std::endl;
                }
                continue;
            }

            // 解析所有消息
            for (nlh = (struct nlmsghdr*)buf; NLMSG_OK(nlh, len); nlh = NLMSG_NEXT(nlh, len)) {
                if (nlh->nlmsg_type == NLMSG_DONE) {
                    break;
                }
                // 处理链路状态消息（up/down）
                else if (nlh->nlmsg_type == RTM_NEWLINK || nlh->nlmsg_type == RTM_DELLINK) {
                    handleLinkMsg(nlh);
                }
                // 处理IP地址消息（新增/删除）
                else if (nlh->nlmsg_type == RTM_NEWADDR || nlh->nlmsg_type == RTM_DELADDR) {
                    handleAddrMsg(nlh);
                }
            }
        }
    }

public:
    // 构造函数（指定日志文件）
    NICDynamicManager(const std::string& log_path = "nic_status.log") 
        : nl_sock_(-1), running_(false), status_callback_(nullptr), 
          callback_user_data_(nullptr), log_file_(log_path) {}

    // 析构函数：停止监控
    ~NICDynamicManager() {
        stopMonitor();
    }

    // 启动监控
    bool startMonitor(NICStatusCallback callback = nullptr, void* user_data = nullptr) {
        // 如果监控已经在运行，直接返回成功
        if (running_) {
            return true;
        }

        // 保存回调
        status_callback_ = callback;
        callback_user_data_ = user_data;

        // 创建netlink套接字（路由协议）
        nl_sock_ = socket(AF_NETLINK, SOCK_RAW, NETLINK_ROUTE);
        if (nl_sock_ < 0) {
            std::cerr << "创建netlink套接字失败: " << strerror(errno) << std::endl;
            return false;
        }

        // 绑定到链路和地址多播组（实时接收状态变更事件）
        struct sockaddr_nl sa;
        memset(&sa, 0, sizeof(sa));
        // 设置地址族为netlink
        sa.nl_family = AF_NETLINK;
        // 监听链路和IPv4地址事件
        sa.nl_groups = RTMGRP_LINK | RTMGRP_IPV4_IFADDR;
        // 设置进程ID
        sa.nl_pid = getpid();

        if (bind(nl_sock_, (struct sockaddr*)&sa, sizeof(sa)) < 0) {
            std::cerr << "绑定netlink套接字失败: " << strerror(errno) << std::endl;
            // 关闭套接字
            close(nl_sock_);
            nl_sock_ = -1;
            return false;
        }

        // 初始获取一次所有网卡信息（避免监控启动前的状态遗漏）
        sendLinkRequest();

        // 启动监控线程
        running_ = true;
        monitor_thread_ = std::thread(&NICDynamicManager::monitorLoop, this);
        return true;
    }

    // 停止监控
    void stopMonitor() {
        // 如果监控未运行，直接返回
        if (!running_) {
            return;
        }

        // 设置监控状态为停止
        running_ = false;
        // 等待监控线程结束
        if (monitor_thread_.joinable()) {
            monitor_thread_.join();
        }

        // 关闭netlink套接字
        if (nl_sock_ != -1) {
            close(nl_sock_);
            nl_sock_ = -1;
        }
    }

    // 发送初始链路查询请求（获取当前所有网卡）
    void sendLinkRequest() {
        // 分配netlink消息缓冲区
        struct nlmsghdr* nlh = (struct nlmsghdr*)malloc(NLMSG_SPACE(8192));
        if (!nlh) {
            std::cerr << "内存分配失败（链路请求）" << std::endl;
            return;
        }
        // 初始化消息缓冲区
        memset(nlh, 0, NLMSG_SPACE(8192));

        // 设置netlink消息长度
        nlh->nlmsg_len = NLMSG_SPACE(8192);
        // 设置消息类型为获取链路信息
        nlh->nlmsg_type = RTM_GETLINK;
        // 设置消息标志为请求和获取所有网卡
        nlh->nlmsg_flags = NLM_F_REQUEST | NLM_F_DUMP;
        // 设置消息发送进程ID
        nlh->nlmsg_pid = getpid();
        // 设置随机序列号
        nlh->nlmsg_seq = rand();

        // 初始化iovec结构体
        struct iovec iov = {nlh, nlh->nlmsg_len};
        // 初始化目标地址结构体
        struct sockaddr_nl dest_addr;
        memset(&dest_addr, 0, sizeof(dest_addr));
        // 设置地址族为netlink
        dest_addr.nl_family = AF_NETLINK;

        // 初始化消息头结构体
        struct msghdr msg;
        memset(&msg, 0, sizeof(msg));
        // 设置目标地址
        msg.msg_name = &dest_addr;
        // 设置目标地址长度
        msg.msg_namelen = sizeof(dest_addr);
        // 设置iovec
        msg.msg_iov = &iov;
        // 设置iovec数量
        msg.msg_iovlen = 1;

        // 发送netlink消息
        sendmsg(nl_sock_, &msg, 0);
        // 释放消息缓冲区
        free(nlh);
    }

    // 获取当前有效上网网卡列表（up状态且有IP）
    std::vector<NicInfo> getActiveNics() {
        // 加锁保证线程安全
        std::lock_guard<std::mutex> lock(nic_mutex_);
        // 用于存储有效网卡列表
        std::vector<NicInfo> active;
        // 遍历网卡映射表
        for (const auto& pair : nic_map_) {
            const NicInfo& nic = pair.second;
            if (nic.is_up && !nic.ip_addr.empty()) {  // 有效网卡：up且有IP
                active.push_back(nic);
            }
        }
        return active;
    }
};

// 示例回调函数：打印状态变更
void statusCallback(const NicInfo& nic, void* user_data) {
    std::cout << "\n[实时变更] "
              << "网卡: " << nic.name 
              << ", 状态: " << (nic.is_up ? "up" : "down")
              << ", IP: " << (nic.ip_addr.empty() ? "无" : nic.ip_addr) << std::endl;
}

int main() {
    // 检查root权限
    if (getuid() != 0) {
        std::cerr << "错误：需要root权限运行（使用sudo）" << std::endl;
        return 1;
    }

    // 创建动态管理器（日志文件默认nic_status.log）
    NICDynamicManager manager;

    // 启动监控（注册回调函数）
    if (!manager.startMonitor(statusCallback, nullptr)) {
        std::cerr << "启动监控失败" << std::endl;
        return 1;
    }

    std::cout << "网卡动态监控已启动（按Ctrl+C退出）..." << std::endl;
    std::cout << "初始有效网卡列表：" << std::endl;
    std::vector<NicInfo> initial = manager.getActiveNics();
    for (const auto& nic : initial) {
        std::cout << "  " << nic.name << " (" << nic.ip_addr << ")" << std::endl;
    }

    // 保持程序运行（监控线程在后台工作）
    while (true) {
        sleep(1);
    }

    return 0;
}