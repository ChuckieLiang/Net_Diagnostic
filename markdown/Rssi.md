# WiFi 信号强度监控程序

以下是按核心函数拆分的序列图，聚焦各函数的关键流程和系统调用：

### 1. `main()` 函数序列图



```mermaid
sequenceDiagram
    participant MainThread as 主线程
    participant Kernel as 内核
    participant Program as 程序逻辑

    Note over MainThread,Kernel: 程序入口与初始化流程
    MainThread->>Program: 检查命令行参数(argc == 2)
    
    alt 参数错误
        Program->>Program: 输出用法说明(如 ./wifi_rssi wlan0)
        Program->>Program: 提示用ip link查网卡名
        Program->>MainThread: 返回1(退出)
    else 参数正确
        Program->>Program: 获取网卡名ifname = argv[1]
        Program->>Kernel: 调用is_wifi_interface(ifname)
        Kernel-->>Program: 返回是否为WiFi网卡(true/false)
        
        alt 不是WiFi网卡
            Program->>Program: 输出错误提示
            Program->>MainThread: 返回1(退出)
        else 是WiFi网卡
            Program->>Kernel: 调用get_wifi_rssi(ifname)
            Kernel-->>Program: 返回RSSI值或空
            
            alt 获取失败
                Program->>Program: 输出失败提示
                Program->>MainThread: 返回1(退出)
            else 获取成功
                Program->>Program: 打印初始RSSI值
                Program->>Program: 调用monitor_rssi_periodically(ifname)
                Program->>MainThread: 进入无限循环(按Ctrl+C退出)
            end
        end
    end
```

**核心逻辑**：



*   严格校验命令行参数，确保输入正确的网卡名

*   先通过`is_wifi_interface`验证网卡类型，避免无效操作

*   初始化成功后进入周期性监控流程

### 2. `is_wifi_interface()` 函数序列图



```mermaid
sequenceDiagram
    participant Caller as 调用者
    participant Kernel as 内核
    participant Filesystem as 文件系统

    Note over Caller,Filesystem: 判断网卡是否为WiFi类型
    Caller->>Filesystem: 构造路径/sys/class/net/<ifname>/wireless
    Caller->>Kernel: access(路径, F_OK)
    Note over Caller: F_OK表示仅检查路径是否存在
    
    alt 路径存在(是WiFi网卡)
        Kernel-->>Caller: 返回0
        Caller-->>Caller: 返回true
    else 路径不存在(非WiFi网卡)
        Kernel-->>Caller: 返回-1
        Caller-->>Caller: 返回false
    end
```

**核心系统调用**：



*   `access()`：检查`/sys/class/net/<ifname>/wireless`目录是否存在（WiFi 网卡特有）

*   利用 Linux 文件系统的设备分类特性，无需直接操作硬件驱动

### 3. `get_wifi_rssi()` 函数序列图



```mermaid
sequenceDiagram
    participant Caller as 调用者
    participant WpaCtrl as wpa_supplicant控制接口
    participant Kernel as 内核

    Note over Caller,WpaCtrl: 获取WiFi信号强度(RSSI)
    Caller->>WpaCtrl: 构造控制接口路径(/run/...或/var/run/...)
    Caller->>Kernel: wpa_ctrl_open(新路径)
    
    alt 新路径打开失败
        Caller->>Kernel: wpa_ctrl_open(旧路径)
        alt 旧路径仍失败
            Caller->>Caller: 输出"无法打开控制接口"
            Caller-->>Caller: 返回空(std::nullopt)
        end
    end
    
    Caller->>Kernel: wpa_ctrl_request(ctrl, "SIGNAL_POLL")
    Note over Caller: 发送信号查询命令到wpa_supplicant
    
    alt 命令发送失败
        Caller->>Kernel: wpa_ctrl_close(ctrl)
        Caller->>Caller: 输出"发送命令失败"
        Caller-->>Caller: 返回空
    else 命令发送成功
        Kernel-->>Caller: 返回响应数据(resp_buf)
        Caller->>Kernel: wpa_ctrl_close(ctrl)
        
        Caller->>Caller: 解析响应查找"RSSI="字段
        alt 未找到RSSI字段
            Caller->>Caller: 输出"响应中未找到RSSI"
            Caller-->>Caller: 返回空
        else 找到RSSI字段
            Caller->>Caller: 提取数值(如从"RSSI=-65"取-65)
            Caller->>Caller: 转换为整数(std::stoi)
            Caller-->>Caller: 返回RSSI值
        end
    end
```

**核心系统调用**：



*   `wpa_ctrl_open()`：打开与 wpa\_supplicant 的控制接口（Unix 域套接字）

*   `wpa_ctrl_request()`：发送`SIGNAL_POLL`命令查询信号信息

*   `wpa_ctrl_close()`：释放控制接口资源，避免内存泄漏

### 4. `monitor_rssi_periodically()` 函数序列图



```mermaid
sequenceDiagram
    participant Caller as 调用者
    participant RssiGetter as get_wifi_rssi()
    participant Kernel as 内核

    Note over Caller,Kernel: 周期性监控WiFi信号强度
    Caller->>Caller: 输出监控开始提示(每5秒更新)
    Caller->>Caller: 进入无限循环(while(true))
    
    loop 持续监控
        Caller->>RssiGetter: 调用get_wifi_rssi(ifname)
        RssiGetter-->>Caller: 返回RSSI值或空
        
        alt 获取成功
            Caller->>Caller: 打印当前RSSI值(如-61 dBm)
            Caller->>Caller: 根据RSSI判断信号质量
            Note over Caller: 分级标准：≥-50(极强)、≥-70(良好)、≥-80(一般)、≥-90(较弱)、<=-91(极弱)
        else 获取失败
            Caller->>Caller: 输出"获取RSSI失败"
        end
        
        Caller->>Kernel: sleep(5)
        Note over Caller: 等待5秒后再次监控
    end
```

**核心逻辑**：



*   通过`while(true)`实现无限循环，依赖外部信号（如 Ctrl+C）终止

*   调用`get_wifi_rssi`获取实时信号强度，并按行业标准分级描述

*   使用`sleep(5)`控制监控周期，平衡实时性与资源消耗

### 总结

程序通过三层核心逻辑实现 WiFi 信号监控：



1.  **入口校验**：`main`函数确保输入有效，过滤非 WiFi 网卡

2.  **类型判断**：`is_wifi_interface`利用 Linux 文件系统特性识别 WiFi 网卡

3.  **信号获取**：`get_wifi_rssi`通过 wpa\_supplicant 接口获取 RSSI

4.  **周期监控**：`monitor_rssi_periodically`实现定时采样与结果展示

核心依赖`wpa_supplicant`控制接口，这是 Linux 系统中管理 WiFi 连接的标准组件，确保了程序的通用性和兼容性。
