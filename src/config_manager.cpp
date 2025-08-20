#include "config_manager.h"
#include <fstream>
#include <sstream>
#include <iostream>
#include <algorithm>

ConfigManager::ConfigManager() 
    : ping_timeout_(1000), 
      ping_interval_(5000), 
      tcp_monitor_interval_(1000) {
    default_ping_hosts_.push_back("8.8.8.8");
    default_ping_hosts_.push_back("114.114.114.114");
}

bool ConfigManager::load(const std::string& path) {
    std::ifstream file(path);
    if (!file.is_open()) {
        std::cerr << "Failed to open config file: " << path << std::endl;
        return false;
    }
    
    std::string line;
    while (std::getline(file, line)) {
        // 忽略注释和空行
        if (line.empty() || line[0] == '#') {
            continue;
        }
        parseConfigLine(line);
    }
    
    return true;
}

void ConfigManager::parseConfigLine(const std::string& line) {
    std::istringstream iss(line);
    std::string key, value;
    
    if (std::getline(iss, key, '=') && std::getline(iss, value)) {
        // 去除前后空格
        key.erase(key.find_last_not_of(" \t") + 1);
        key.erase(0, key.find_first_not_of(" \t"));
        value.erase(value.find_last_not_of(" \t") + 1);
        value.erase(0, value.find_first_not_of(" \t"));
        
        if (key == "ping_timeout") {
            ping_timeout_ = std::stoi(value);
        } else if (key == "ping_interval") {
            ping_interval_ = std::stoi(value);
        } else if (key == "tcp_monitor_interval") {
            tcp_monitor_interval_ = std::stoi(value);
        } else if (key == "default_ping_hosts") {
            default_ping_hosts_.clear();
            std::istringstream host_ss(value);
            std::string host;
            while (std::getline(host_ss, host, ',')) {
                // 去除空格
                host.erase(host.find_last_not_of(" \t") + 1);
                host.erase(0, host.find_first_not_of(" \t"));
                if (!host.empty()) {
                    default_ping_hosts_.push_back(host);
                }
            }
        }
    }
}
