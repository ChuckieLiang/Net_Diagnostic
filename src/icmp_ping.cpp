#include "icmp_ping.h"
#include <cstring>
#include <unistd.h>
#include <sys/time.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <net/if.h>
#include <iostream>
#include <chrono>
#include <thread>

ICMPPing::ICMPPing() : pid_(getpid()), seq_(0), batch_running_(false) {}

ICMPPing::~ICMPPing() {
    stopBatchPing();
}

uint16_t ICMPPing::checksum(uint16_t* addr, int len) {
    int sum = 0;
    uint16_t answer = 0;
    
    while (len > 1) {
        sum += *addr++;
        len -= 2;
    }
    
    if (len == 1) {
        *(uint8_t*)&answer = *(uint8_t*)addr;
        sum += answer;
    }
    
    sum = (sum >> 16) + (sum & 0xffff);
    sum += (sum >> 16);
    answer = ~sum;
    
    return answer;
}

int ICMPPing::createRawSocket(const std::string& nic) {
    // 创建原始套接字
    int sockfd = socket(AF_INET, SOCK_RAW, IPPROTO_ICMP);
    if (sockfd < 0) {
        std::cerr << "Failed to create raw socket: " << strerror(errno) 
                  << " (Run with root privileges?)" << std::endl;
        return -1;
    }
    
    // 绑定到指定网卡
    if (!nic.empty()) {
        struct ifreq ifr;
        strncpy(ifr.ifr_name, nic.c_str(), IFNAMSIZ - 1);
        ifr.ifr_name[IFNAMSIZ - 1] = '\0';
        
        if (setsockopt(sockfd, SOL_SOCKET, SO_BINDTODEVICE, &ifr, sizeof(ifr)) < 0) {
            std::cerr << "Failed to bind to interface " << nic << ": " << strerror(errno) << std::endl;
            close(sockfd);
            return -1;
        }
    }
    
    return sockfd;
}

int ICMPPing::ping(const std::string& nic, const std::string& host, int timeout_ms) {
    int sockfd = createRawSocket(nic);
    if (sockfd < 0) {
        return -1;
    }
    
    // 解析目标主机
    struct sockaddr_in dest_addr;
    memset(&dest_addr, 0, sizeof(dest_addr));
    dest_addr.sin_family = AF_INET;
    
    if (inet_pton(AF_INET, host.c_str(), &dest_addr.sin_addr) <= 0) {
        // 不是IP地址，尝试解析主机名
        struct hostent* he = gethostbyname(host.c_str());
        if (!he) {
            std::cerr << "Failed to resolve host: " << host << std::endl;
            close(sockfd);
            return -1;
        }
        memcpy(&dest_addr.sin_addr, he->h_addr, he->h_length);
    }
    
    // 构建ICMP包
    char icmp_buf[1024];
    struct icmp* icmp = (struct icmp*)icmp_buf;
    icmp->icmp_type = ICMP_ECHO;
    icmp->icmp_code = 0;
    icmp->icmp_id = pid_;
    icmp->icmp_seq = seq_++;
    memset(icmp->icmp_data, 0xAA, 56);  // 填充56字节数据
    icmp->icmp_cksum = 0;
    icmp->icmp_cksum = checksum((uint16_t*)icmp, sizeof(struct icmp) + 56);
    
    // 记录发送时间
    struct timeval send_time;
    gettimeofday(&send_time, nullptr);
    
    // 发送ICMP包
    if (sendto(sockfd, icmp_buf, sizeof(struct icmp) + 56, 0, 
               (struct sockaddr*)&dest_addr, sizeof(dest_addr)) < 0) {
        std::cerr << "Failed to send ICMP packet: " << strerror(errno) << std::endl;
        close(sockfd);
        return -1;
    }
    
    // 设置接收超时
    struct timeval timeout;
    timeout.tv_sec = timeout_ms / 1000;
    timeout.tv_usec = (timeout_ms % 1000) * 1000;
    setsockopt(sockfd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
    
    // 接收响应
    char recv_buf[1024];
    struct sockaddr_in src_addr;
    socklen_t src_len = sizeof(src_addr);
    ssize_t recv_len = recvfrom(sockfd, recv_buf, sizeof(recv_buf), 0,
                               (struct sockaddr*)&src_addr, &src_len);
    
    close(sockfd);
    
    if (recv_len < 0) {
        std::cerr << "No response from " << host << std::endl;
        return -1;
    }
    
    // 解析IP头
    struct ip* ip = (struct ip*)recv_buf;
    int ip_header_len = ip->ip_hl << 2;  // IP头长度（4字节为单位）
    
    // 解析ICMP响应
    struct icmp* reply_icmp = (struct icmp*)(recv_buf + ip_header_len);
    int icmp_len = recv_len - ip_header_len;
    
    if (icmp_len < sizeof(struct icmp) || 
        reply_icmp->icmp_type != ICMP_ECHOREPLY || 
        reply_icmp->icmp_id != pid_) {
        std::cerr << "Received invalid ICMP reply" << std::endl;
        return -1;
    }
    
    // 计算RTT
    struct timeval recv_time;
    gettimeofday(&recv_time, nullptr);
    
    long rtt = (recv_time.tv_sec - send_time.tv_sec) * 1000 +
              (recv_time.tv_usec - send_time.tv_usec) / 1000;
    
    return rtt;
}

void ICMPPing::startBatchPing(const std::vector<std::string>& nics,
                             const std::vector<std::string>& hosts,
                             int interval_ms,
                             PingResultCallback callback) {
    stopBatchPing();
    
    batch_running_ = true;
    batch_thread_ = std::thread(&ICMPPing::batchPingLoop, this, 
                               nics, hosts, interval_ms, callback);
}

void ICMPPing::stopBatchPing() {
    if (batch_running_) {
        batch_running_ = false;
        if (batch_thread_.joinable()) {
            batch_thread_.join();
        }
    }
}

void ICMPPing::batchPingLoop(const std::vector<std::string>& nics,
                            const std::vector<std::string>& hosts,
                            int interval_ms,
                            PingResultCallback callback) {
    while (batch_running_) {
        // 对每个网卡和每个主机执行ping
        for (const std::string& nic : nics) {
            for (const std::string& host : hosts) {
                int rtt = ping(nic, host, 1000);
                if (rtt >= 0 && callback) {
                    callback(host, rtt);
                }
            }
        }
        
        // 等待下一个周期
        for (int i = 0; i < interval_ms / 10 && batch_running_; ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }
}
