#include "net_diagnostic.h"
#include "ai_analyzer.h"  // 新增AI分析器头文件
#include <iostream>
#include <signal.h>

// 全局服务实例指针，用于信号处理
static NetDiagnostic* g_diagnostic = nullptr;

// 信号处理函数
static void signalHandler(int signum) {
    if (g_diagnostic) {
        std::cout << "Received signal " << signum << ", stopping service..." << std::endl;
        g_diagnostic->stop();
    }
    exit(signum);
}

NetDiagnostic::NetDiagnostic() 
    : network_score_(nullptr), 
      dbus_adaptor_(nullptr), 
      running_(false) {
    g_diagnostic = this;
}

NetDiagnostic::~NetDiagnostic() {
    stop();
    if (network_score_) {
        delete network_score_;
    }
    if (dbus_adaptor_) {
        delete dbus_adaptor_;
    }
    if (ai_analyzer_) {
        delete ai_analyzer_;  // 新增AI分析器资源释放
    }
    }
}

bool NetDiagnostic::init(const std::string& config_path) {
    // 加载配置
    if (!config_path.empty()) {
        if (!config_manager_.load(config_path)) {
            std::cerr << "Warning: Failed to load config file, using defaults" << std::endl;
        }
    }
    
    // 初始化WiFi监控器
    wifi_monitor_.setWpaSupplicantPath("/var/run/wpa_supplicant");
    
    // 初始化TCP监控器
    if (!tcp_monitor_.startMonitor(config_manager_.getTCPMonitorInterval())) {
        std::cerr << "Warning: Failed to start TCP monitor" << std::endl;
    }
    
    // 初始化流量统计器
    if (!traffic_stats_.startMonitor()) {
        std::cerr << "Warning: Failed to start traffic statistics monitor" << std::endl;
    }
    
    // 创建网络质量评分器
    network_score_ = new NetworkScore(&icmp_ping_, &wifi_monitor_, &tcp_monitor_, &nic_manager_);
    
    // 初始化DBus
    try {
        DBus::default_dispatcher = &dispatcher_;
        connection_ = DBus::Connection::SystemBus();
        
        // 请求DBus服务名
        std::string service_name = "com.network.diagnostic";
        int ret = connection_.request_name(service_name.c_str());
        if (ret != DBUS_REQUEST_NAME_REPLY_PRIMARY_OWNER) {
            std::cerr << "Failed to request DBus name: " << service_name << std::endl;
            return false;
        }
        
        // 创建AI分析器
        ai_analyzer_ = new AIAnalyzer(config_path);  // 使用配置路径初始化AI分析器

        // 创建DBus适配器
        dbus_adaptor_ = new NetworkDiagnosticAdaptor(connection_, 
                                                    &nic_manager_, 
                                                    &icmp_ping_, 
                                                    &wifi_monitor_, 
                                                    &tcp_monitor_, 
                                                    network_score_,
                                                    ai_analyzer_,  // 将AI分析器传入DBus适配器
                                                    &config_manager_);
        
        // 启动批量Ping
        auto active_nics = nic_manager_.getActiveNics();
        auto ping_hosts = config_manager_.getDefaultPingHosts();
        if (!active_nics.empty() && !ping_hosts.empty()) {
            icmp_ping_.startBatchPing(active_nics, ping_hosts, 
                                     config_manager_.getPingInterval(),
                                     [this](const std::string& host, int rtt) {
                                         if (dbus_adaptor_) {
                                             dbus_adaptor_->PingResult(host, rtt);
                                         }
                                     });
        }
        
        std::cout << "Network diagnostic service initialized successfully" << std::endl;
        return true;
    } catch (const DBus::Error& error) {
        std::cerr << "DBus initialization error: " << error.what() << std::endl;
        return false;
    }
}

void NetDiagnostic::run() {
    if (running_) {
        return;
    }
    
    running_ = true;
    std::cout << "Starting network diagnostic service..." << std::endl;
    
    // 设置信号处理
    signal(SIGINT, signalHandler);
    signal(SIGTERM, signalHandler);
    
    // 进入DBus事件循环
    dispatcher_.enter();
}

void NetDiagnostic::stop() {
    if (!running_) {
        return;
    }
    
    running_ = false;
    std::cout << "Stopping network diagnostic service..." << std::endl;
    
    // 停止批量Ping
    icmp_ping_.stopBatchPing();
    
    // 停止TCP监控
    tcp_monitor_.stopMonitor();
    
    // 停止流量统计监控
    traffic_stats_.stopMonitor();
    
    // 停止网卡监控
    nic_manager_.stopMonitor();
    
    // 停止AI分析器
    if (ai_analyzer_) {
        ai_analyzer_->stop();  // 新增AI分析器停止逻辑
    }
    
    // 退出DBus事件循环
    dispatcher_.leave();
}