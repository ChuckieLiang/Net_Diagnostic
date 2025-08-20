#include "nic_manager.h"
#include <cstring>
#include <unistd.h>
#include <netlink/route/link.h>
#include <net/if.h>
#include <iostream>

NICManager::NICManager() : nl_sock_(-1), running_(false), status_callback_(nullptr), callback_user_data_(nullptr) {}

NICManager::~NICManager() {
    stopMonitor();
}

bool NICManager::startMonitor(NICStatusCallback callback, void* user_data) {
    if (running_) {
        return true;
    }
    
    // 保存回调函数
    status_callback_ = callback;
    callback_user_data_ = user_data;
    
    // 创建netlink套接字
    nl_sock_ = socket(AF_NETLINK, SOCK_RAW, NETLINK_ROUTE);
    if (nl_sock_ < 0) {
        std::cerr << "Failed to create netlink socket: " << strerror(errno) << std::endl;
        return false;
    }
    
    // 绑定到路由多播组，监听链路事件
    struct sockaddr_nl sa;
    memset(&sa, 0, sizeof(sa));
    sa.nl_family = AF_NETLINK;
    sa.nl_groups = RTMGRP_LINK;
    
    if (bind(nl_sock_, (struct sockaddr*)&sa, sizeof(sa)) < 0) {
        std::cerr << "Failed to bind netlink socket: " << strerror(errno) << std::endl;
        close(nl_sock_);
        nl_sock_ = -1;
        return false;
    }
    
    running_ = true;
    monitor_thread_ = std::thread(&NICManager::monitorLoop, this);
    
    return true;
}

void NICManager::stopMonitor() {
    if (!running_) {
        return;
    }
    
    running_ = false;
    if (monitor_thread_.joinable()) {
        monitor_thread_.join();
    }
    
    if (nl_sock_ != -1) {
        close(nl_sock_);
        nl_sock_ = -1;
    }
}

void NICManager::monitorLoop() {
    char buf[4096];
    struct nlmsghdr* nlh;
    
    while (running_) {
        ssize_t len = recv(nl_sock_, buf, sizeof(buf), 0);
        if (len < 0) {
            if (errno != EINTR) {
                std::cerr << "Failed to receive netlink message: " << strerror(errno) << std::endl;
            }
            continue;
        }
        
        // 解析所有消息
        for (nlh = (struct nlmsghdr*)buf; NLMSG_OK(nlh, len); nlh = NLMSG_NEXT(nlh, len)) {
            if (nlh->nlmsg_type == NLMSG_DONE) {
                break;
            }
            
            handleNetlinkMsg(nlh);
        }
    }
}

void NICManager::handleNetlinkMsg(struct nlmsghdr* nlh) {
    if (nlh->nlmsg_type != RTM_NEWLINK && nlh->nlmsg_type != RTM_DELLINK) {
        return;
    }
    
    struct ifinfomsg* ifi = (struct ifinfomsg*)NLMSG_DATA(nlh);
    struct rtattr* rta = IFLA_RTA(ifi);
    int rta_len = NLMSG_PAYLOAD(nlh, sizeof(*ifi));
    std::string nic_name;
    
    // 提取网卡名称
    while (RTA_OK(rta, rta_len)) {
        if (rta->rta_type == IFLA_IFNAME) {
            nic_name = (char*)RTA_DATA(rta);
            break;
        }
        rta = RTA_NEXT(rta, rta_len);
    }
    
    if (nic_name.empty()) {
        return;
    }
    
    // 检查网卡是否处于up状态
    bool is_up = (ifi->ifi_flags & IFF_UP) && (ifi->ifi_flags & IFF_RUNNING);
    updateNicStatus(nic_name, is_up);
}

void NICManager::updateNicStatus(const std::string& nic, bool is_up) {
    std::lock_guard<std::mutex> lock(nic_mutex_);
    nic_status_[nic] = is_up;
    
    std::string status = is_up ? "up" : "down";
    std::cout << "NIC " << nic << " status changed to " << status << std::endl;
    
    // 触发回调
    if (status_callback_) {
        status_callback_(nic, status, callback_user_data_);
    }
}

std::vector<std::string> NICManager::getActiveNics() {
    std::lock_guard<std::mutex> lock(nic_mutex_);
    std::vector<std::string> active_nics;
    
    for (const auto& pair : nic_status_) {
        if (pair.second) {
            active_nics.push_back(pair.first);
        }
    }
    
    return active_nics;
}

bool NICManager::isNicActive(const std::string& nic) {
    std::lock_guard<std::mutex> lock(nic_mutex_);
    auto it = nic_status_.find(nic);
    return (it != nic_status_.end() && it->second);
}
