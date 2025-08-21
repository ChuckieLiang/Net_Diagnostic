# NIC 动态监控

以下是按核心函数拆分的序列图，每个图聚焦于单一函数的关键流程和系统调用：

### 1. `startMonitor()` 函数序列图



```mermaid
sequenceDiagram
    participant MainThread as 主线程
    participant Manager as NICDynamicManager
    participant Kernel as 内核
    participant MonitorThread as 监控线程

    Note over MainThread,MonitorThread: 启动监控流程
    MainThread->>Manager: startMonitor(回调函数)
    
    rect rgb(204,229,255)
    Note over Manager: 初始化Netlink通信
    Manager->>Kernel: socket(AF_NETLINK, SOCK_RAW, NETLINK_ROUTE)
    Kernel-->>Manager: 返回nl_sock_(套接字句柄)
    
    Manager->>Kernel: bind(nl_sock_, sa)
    Note over Manager: sa包含事件组(RTMGRP_LINK+IPV4_IFADDR)
    Kernel-->>Manager: 绑定成功
    
    Manager->>Kernel: sendmsg(RTM_GETLINK请求)
    Note over Manager: 初始查询所有网卡
    Kernel-->>Manager: 返回当前网卡列表
    end
    
    Manager->>MonitorThread: 启动线程(monitorLoop)
    MonitorThread->>MonitorThread: 进入循环(running_=true)
    MonitorThread-->>MainThread: 监控启动完成
```

**核心系统调用**：



*   `socket()`：创建 Netlink 套接字（用户态与内核通信通道）

*   `bind()`：订阅网卡链路和 IP 地址事件组

*   `sendmsg()`：主动请求内核返回当前网卡列表

### 2. `monitorLoop()` 函数序列图



```mermaid
sequenceDiagram
    participant Kernel as 内核
    participant MonitorThread as 监控线程
    participant Manager as NICDynamicManager

    Note over MonitorThread,Kernel: 持续监听内核事件
    MonitorThread->>MonitorThread: 进入while(running_)循环
    
    loop 事件接收循环
        MonitorThread->>Kernel: recv(nl_sock_, buf, sizeof(buf), 0)
        Note over MonitorThread: 阻塞等待内核事件
        Kernel-->>MonitorThread: 返回Netlink消息(buf)
        
        alt 接收失败且非中断
            MonitorThread->>MonitorThread: 输出错误(cerr)
            MonitorThread->>MonitorThread: continue(跳过本次循环)
        else 接收成功
            MonitorThread->>MonitorThread: 解析消息类型(nlmsg_type)
            
            alt 链路事件(RTM_NEWLINK/DELLINK)
                MonitorThread->>Manager: 调用handleLinkMsg(nlh)
            else 地址事件(RTM_NEWADDR/DELADDR)
                MonitorThread->>Manager: 调用handleAddrMsg(nlh)
            else 消息结束(NLMSG_DONE)
                MonitorThread->>MonitorThread: break(退出消息遍历)
            end
        end
    end
```

**核心系统调用**：



*   `recv()`：阻塞接收内核推送的事件消息（链路状态 / IP 变更）

*   消息解析依赖内核宏：`NLMSG_OK()`（校验消息有效性）、`NLMSG_NEXT()`（遍历消息链表）

### 3.1 `handleLinkMsg()` 函数序列图



```mermaid
sequenceDiagram
    participant MonitorThread as 监控线程
    participant Kernel as 内核
    participant NicMap as nic_map_(共享数据)
    participant Log as 日志/回调

    Note over MonitorThread,NicMap: 处理网卡链路状态变更
    MonitorThread->>MonitorThread: 提取ifinfomsg结构体
    MonitorThread->>MonitorThread: 解析索引(ifi_index)和状态(ifi_flags)
    
    rect rgb(220,255,204)
    Note over MonitorThread: 提取网卡名称
    MonitorThread->>MonitorThread: 遍历rtattr属性
    MonitorThread->>MonitorThread: 匹配IFLA_IFNAME属性
    MonitorThread->>MonitorThread: 提取网卡名(如"eth0")
    end
    
    alt 网卡名无效(空)
        MonitorThread->>MonitorThread: return(跳过处理)
    else 网卡名有效
        MonitorThread->>NicMap: 加锁(lock_guard<mutex>)
        MonitorThread->>NicMap: 查找索引判断是否为新网卡
        
        alt 新网卡
            MonitorThread->>Kernel: sendmsg(RTM_GETADDR请求, 带索引)
            Note over MonitorThread: 调用sendAddrRequest()
            Kernel-->>MonitorThread: 返回该网卡IP信息
        end
        
        MonitorThread->>NicMap: 更新/插入网卡信息(NicInfo)
        MonitorThread->>NicMap: 解锁(自动释放)
        
        MonitorThread->>Log: 触发status_callback_(nic)
        MonitorThread->>Log: 写入日志(logStatusChange)
    end
```

**核心逻辑**：



*   解析内核结构体 `ifinfomsg` 获取网卡索引和状态（`IFF_UP`+`IFF_RUNNING`）

*   通过 `rtattr` 属性提取网卡名称（`IFLA_IFNAME`）

*   新网卡触发 `sendAddrRequest()` 主动查询 IP

### 3.2 `sendAddrRequest()` 函数序列图



```mermaid
sequenceDiagram
    participant MonitorThread as 监控线程
    participant Kernel as 内核
    participant Manager as NICDynamicManager

    Note over MonitorThread,Kernel: 主动查询指定网卡IP
    MonitorThread->>Manager: sendAddrRequest(ifindex)
    
    Manager->>Manager: 分配消息缓冲区(malloc)
    alt 分配失败
        Manager->>Manager: 输出错误并返回
    else 成功
        Manager->>Manager: 初始化消息结构(memset)
        Manager->>Manager: 设置消息属性(RTM_GETADDR等)
        Manager->>Manager: 绑定目标网卡(ifa_index=ifindex)
        Manager->>Kernel: 发送请求(sendmsg)
        Kernel-->>Manager: 返回结果
        Manager->>Manager: 释放缓冲区(free)
    end
```

**核心系统调用**：



*   `sendmsg()`：向内核发送 IP 查询请求

*   `free()`：释放动态分配的消息缓冲区

### 4. `handleAddrMsg()` 函数序列图



```mermaid
sequenceDiagram
    participant MonitorThread as 监控线程
    participant Kernel as 内核
    participant NicMap as nic_map_(共享数据)
    participant Log as 日志/回调

    Note over MonitorThread,NicMap: 处理IP地址变更
    MonitorThread->>MonitorThread: 提取ifaddrmsg结构体
    MonitorThread->>MonitorThread: 检查地址族(AF_INET，仅处理IPv4)
    
    alt 非IPv4地址
        MonitorThread->>MonitorThread: return(跳过处理)
    else IPv4地址
        rect rgb(220,255,204)
        Note over MonitorThread: 提取IP地址
        MonitorThread->>MonitorThread: 遍历rtattr属性
        MonitorThread->>MonitorThread: 匹配IFA_LOCAL属性
        MonitorThread->>MonitorThread: inet_ntoa()转换为点分十进制
        end
        
        MonitorThread->>NicMap: 加锁(lock_guard<mutex>)
        MonitorThread->>NicMap: 通过索引(ifa_index)查找网卡
        
        alt 未找到对应网卡
            MonitorThread->>NicMap: 解锁
        else 找到网卡
            MonitorThread->>NicMap: 更新ip_addr字段
            MonitorThread->>NicMap: 解锁
            
            MonitorThread->>Log: 触发status_callback_(nic)
            MonitorThread->>Log: 写入日志(logStatusChange)
        end
    end
```

**核心系统调用 / 函数**：



*   `inet_ntoa()`：将内核二进制 IP（`in_addr`）转换为可读字符串（如 "192.168.1.1"）

*   通过 `ifaddrmsg->ifa_index` 关联到对应网卡，确保 IP 与网卡正确绑定

### 5. `stopMonitor()` 函数序列图



```mermaid
sequenceDiagram
    participant MainThread as 主线程
    participant Manager as NICDynamicManager
    participant MonitorThread as 监控线程
    participant Kernel as 内核

    Note over MainThread,Kernel: 停止监控并释放资源
    MainThread->>Manager: stopMonitor()
    
    Manager->>Manager: 设置running_=false(终止监控循环)
    Manager->>MonitorThread: join()(等待线程结束)
    
    MonitorThread-->>Manager: 线程已退出
    Manager->>Kernel: close(nl_sock_)(关闭套接字)
    Kernel-->>Manager: 套接字资源释放
    
    Manager-->>MainThread: 监控已停止
```

**核心系统调用**：



*   `close()`：关闭 Netlink 套接字，强制`monitorLoop`中`recv()`退出阻塞

*   线程 `join()`：确保监控线程资源安全释放

### 总结

每个函数通过特定系统调用与内核交互，形成完整的监控链路：



*   `startMonitor()` 初始化通信通道

*   `monitorLoop()` 持续监听事件

*   `handleLinkMsg()`/`handleAddrMsg()` 解析并更新状态

*   `stopMonitor()` 安全释放资源

系统调用是用户态程序与内核交互的桥梁，而线程同步（锁）和消息解析（内核宏）则确保了数据一致性和正确性。

> （注：文档部分内容可能由 AI 生成）