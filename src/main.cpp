#include "net_diagnostic.h"
#include <iostream>
#include <string>

int main(int argc, char* argv[]) {
    std::cout << "Network Diagnostic Service" << std::endl;
    std::cout << "==========================" << std::endl;
    
    NetDiagnostic diagnostic;
    std::string config_path;
    
    // 解析命令行参数
    if (argc > 1) {
        config_path = argv[1];
    }
    
    // 初始化服务
    if (!diagnostic.init(config_path)) {
        std::cerr << "Failed to initialize diagnostic service" << std::endl;
        return 1;
    }
    
    // 运行服务
    diagnostic.run();
    
    std::cout << "Service stopped" << std::endl;
    return 0;
}
