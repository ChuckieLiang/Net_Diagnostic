# 网络接口监控与 Ping 测试程序

以下是按核心函数拆分的序列图，每个图聚焦于单一函数的关键流程和系统调用：

### 1. `main()` 函数序列图



```mermaid
sequenceDiagram
    participant MainThread as 主线程
    participant Kernel as 内核
    participant SignalHandler as 信号处理器
    participant ThreadPool as 线程池

    Note over MainThread,Kernel: 程序初始化与启动流程
    MainThread->>SignalHandler: 注册信号处理函数(signal(SIGINT/SIGTERM))
    MainThread->>Kernel: 调用get_network_interfaces()
    Kernel-->>MainThread: 返回网卡列表(eth0/wlan0等)
    
    alt 未找到网卡
        MainThread->>MainThread: 输出错误日志并退出
    else 找到网卡
        MainThread->>MainThread: 初始化DNS服务器列表(8.8.8.8/1.1.1.1)
        MainThread->>ThreadPool: 为每个网卡+DNS创建线程
        ThreadPool->>ThreadPool: 启动ping_dns_servers线程函数
        
        loop 等待退出信号
            SignalHandler-->>MainThread: 收到退出信号(Ctrl+C)
            MainThread->>MainThread: 设置g_stop_flag=true
        end
        
        MainThread->>ThreadPool: 等待所有线程结束(join())
        MainThread->>MainThread: 输出退出日志
    end
```

**核心系统调用**：



*   `signal()`：注册信号处理器，捕获程序退出信号

*   线程管理：`std::thread`创建线程、`join()`等待线程结束

### 2. `get_network_interfaces()` 函数序列图



```mermaid
sequenceDiagram
    participant MainThread as 调用线程
    participant Kernel as 内核
    participant Ifaddrs as 网络接口结构体

    Note over MainThread,Kernel: 获取系统所有网络接口
    MainThread->>Kernel: getifaddrs(&ifap)
    Kernel-->>MainThread: 返回网络接口链表
    
    loop 遍历接口链表
        MainThread->>Ifaddrs: 检查ifa_addr->sa_family
        alt 是AF_PACKET类型(链路层接口)
            MainThread->>MainThread: 保存网卡名称(ifa_name)
        end
        MainThread->>Ifaddrs: 移动到下一个接口(ifa_next)
    end
    
    MainThread->>Kernel: freeifaddrs(ifap)
    MainThread-->>MainThread: 返回网卡名称列表
```

**核心系统调用**：



*   `getifaddrs()`：获取系统所有网络接口信息

*   `freeifaddrs()`：释放接口信息占用的内存

*   通过`sa_family == AF_PACKET`筛选物理网卡接口

### 3. `resolve_dns_async()` 函数序列图



```mermaid
sequenceDiagram
    participant WorkerThread as 工作线程
    participant Kernel as 内核
    participant Addrinfo as 地址信息结构体

    Note over WorkerThread,Kernel: 异步解析DNS主机名到IP
    WorkerThread->>Kernel: getaddrinfo(hostname, nullptr, &hints, &res)
    Note over WorkerThread: hints.ai_family=AF_UNSPEC(支持IPv4/IPv6)
    
    alt 解析失败
        WorkerThread->>WorkerThread: 输出错误日志(gai_strerror)
        WorkerThread-->>WorkerThread: 返回空字符串
    else 解析成功
        WorkerThread->>Addrinfo: 判断地址类型(IPv4/IPv6)
        alt IPv4地址
            WorkerThread->>Kernel: inet_ntop(AF_INET, &sin_addr, ipstr)
        else IPv6地址
            WorkerThread->>Kernel: inet_ntop(AF_INET6, &sin6_addr, ipstr)
        end
        
        WorkerThread->>Kernel: freeaddrinfo(res)
        WorkerThread-->>WorkerThread: 返回IP地址字符串
    end
```

**核心系统调用**：



*   `getaddrinfo()`：DNS 解析主机名到 IP 地址

*   `inet_ntop()`：将二进制 IP 地址转换为字符串格式

*   `freeaddrinfo()`：释放解析结果占用的内存

### 4. `ping()` 函数序列图



```mermaid
sequenceDiagram
    participant WorkerThread as 工作线程
    participant Kernel as 内核
    participant Icmp as ICMP数据包

    Note over WorkerThread,Kernel: 发送ICMP Echo请求并计算RTT
    WorkerThread->>Kernel: socket(AF_INET, SOCK_RAW, IPPROTO_ICMP)
    Kernel-->>WorkerThread: 返回原始套接字句柄(sockfd)
    
    alt 指定了网卡
        WorkerThread->>Kernel: setsockopt(sockfd, SO_BINDTODEVICE, 网卡名)
    end
    
    WorkerThread->>Icmp: 构造ICMP包(类型=ECHO, ID=进程ID)
    WorkerThread->>WorkerThread: calculate_checksum()计算校验和
    WorkerThread->>Kernel: sendto(sockfd, &icmphdr, 目标地址)
    
    WorkerThread->>Kernel: select(sockfd+1, 超时设置)
    alt 超时
        WorkerThread->>WorkerThread: 输出超时日志
        WorkerThread->>Kernel: close(sockfd)
        WorkerThread-->>WorkerThread: 返回-1
    else 收到响应
        WorkerThread->>Kernel: recvfrom(sockfd, buffer, ...)
        WorkerThread->>WorkerThread: 计算RTT(当前时间-发送时间)
        WorkerThread->>Kernel: close(sockfd)
        WorkerThread-->>WorkerThread: 返回RTT值(毫秒)
    end
```

**核心系统调用**：



*   `socket()`：创建原始套接字 (IPPROTO\_ICMP)

*   `setsockopt()`：绑定到指定网卡 (SO\_BINDTODEVICE)

*   `sendto()`/`recvfrom()`：发送 ICMP 请求和接收响应

*   `select()`：实现超时机制，避免无限等待

### 5. `ping_dns_servers()` 函数序列图



```mermaid
sequenceDiagram
    participant WorkerThread as 工作线程
    participant Log as 日志输出
    participant Mutex as 日志互斥锁

    Note over WorkerThread,Log: 定时Ping指定DNS服务器
    WorkerThread->>WorkerThread: 进入循环(检查g_stop_flag)
    
    loop 直到收到停止信号
        WorkerThread->>WorkerThread: 调用resolve_dns_async(DNS)
        alt DNS解析失败
            WorkerThread->>WorkerThread: 休眠10秒
        else 解析成功
            WorkerThread->>WorkerThread: 调用ping(网卡, IP)
            
            alt Ping成功
                Mutex->>Log: 加锁(lock_guard)
                Log->>Log: 输出INFO日志(网卡/DNS/IP/RTT)
                Mutex->>Log: 解锁
            else Ping失败
                Mutex->>Log: 加锁(lock_guard)
                Log->>Log: 输出ERROR日志(网卡/DNS)
                Mutex->>Log: 解锁
            end
            
            WorkerThread->>WorkerThread: 休眠10秒
        end
    end
```

**核心逻辑**：



*   循环执行 Ping 操作，直到`g_stop_flag`为 true

*   使用`std::mutex`保证多线程日志输出的线程安全

*   固定 10 秒间隔，避免 Ping 操作过于频繁

### 总结

程序通过多线程并发监控不同网卡对指定 DNS 服务器的连接状态，核心流程包括：



*   `main()`：初始化系统资源，创建工作线程并等待退出

*   `get_network_interfaces()`：获取系统所有物理网卡

*   `resolve_dns_async()`：异步解析 DNS 主机名到 IP 地址

*   `ping()`：发送 ICMP 请求并计算往返时间 (RTT)

*   `ping_dns_servers()`：定时执行 Ping 操作并记录日志

系统调用是与内核交互的核心（如网络接口获取、DNS 解析、套接字操作），而线程同步机制（互斥锁、原子变量）确保了多线程环境下的数据一致性。

> （注：文档部分内容可能由 AI 生成）