#include <iostream>
#include <string>
#include <optional>  // 用于返回可选值（成功/失败）
#include <cstring>   // 用于字符串操作
#include <unistd.h>  // 用于 sleep（周期性监控）
// 引入 wpa_supplicant 控制接口的库（C 语言库，用 extern "C" 兼容 C++）
extern "C" {
#include <wpa_ctrl.h>
}

/**
 * 检查网卡是否为 WiFi 网卡
 * @param ifname 网卡名（如 wlan0）
 * @return true=是 WiFi 网卡，false=不是
 */
bool is_wifi_interface(const std::string& ifname) {
    // 检查 /sys/class/net/<ifname>/wireless 是否存在（WiFi 网卡特有目录）
    std::string path = "/sys/class/net/" + ifname + "/wireless";
    // 用 access 函数判断目录是否存在（F_OK 表示检查存在性）
    return access(path.c_str(), F_OK) == 0;
}

/**
 * 获取 WiFi 网卡的 RSSI 值
 * @param ifname WiFi 网卡名（如 wlan0）
 * @return 成功返回 RSSI 值（如 -61），失败返回空
 */
std::optional<int> get_wifi_rssi(const std::string& ifname) {
    // 步骤 1：尝试打开控制接口（先试新系统路径，失败再试旧系统）
    std::string ctrl_path = "/run/wpa_supplicant/" + ifname;
    wpa_ctrl* ctrl = wpa_ctrl_open(ctrl_path.c_str());  // 打开套接字文件
    if (!ctrl) {  // 新路径失败，尝试旧路径
        ctrl_path = "/var/run/wpa_supplicant/" + ifname;
        ctrl = wpa_ctrl_open(ctrl_path.c_str());
    }
    if (!ctrl) {  // 仍失败，说明接口不存在或无权限
        std::cerr << "无法打开控制接口：" << ctrl_path << "\n";
        return std::nullopt;  // 返回空，表示失败
    }

    // 步骤 2：发送 SIGNAL_POLL 命令，请求信号信息
    const char* cmd = "SIGNAL_POLL";  // 命令：获取信号相关指标
    char resp_buf[512];  // 存储响应的缓冲区
    size_t resp_len = sizeof(resp_buf);  // 缓冲区长度
    // 发送命令：参数依次为（控制接口、命令、命令长度、响应缓冲区、响应长度、超时回调）
    int ret = wpa_ctrl_request(ctrl, cmd, strlen(cmd), resp_buf, &resp_len, nullptr);
    if (ret < 0) {  // 命令发送失败
        std::cerr << "发送命令失败\n";
        wpa_ctrl_close(ctrl);  // 关闭接口，释放资源
        return std::nullopt;
    }

    // 步骤 3：关闭控制接口（用完及时释放）
    wpa_ctrl_close(ctrl);

    // 步骤 4：解析响应，提取 RSSI
    std::string resp(resp_buf, resp_len);  // 转换为 C++ 字符串
    size_t rssi_pos = resp.find("RSSI=");  // 查找 "RSSI=" 位置
    if (rssi_pos == std::string::npos) {  // 没找到 RSSI 字段
        std::cerr << "响应中未找到 RSSI\n";
        return std::nullopt;
    }
    // 从 "RSSI=" 后提取数值（到换行符为止）
    size_t end_pos = resp.find('\n', rssi_pos);
    std::string rssi_str = resp.substr(rssi_pos + 5, end_pos - (rssi_pos + 5));
    return std::stoi(rssi_str);  // 转换为整数并返回
}

/**
 * 周期性监控 WiFi 信号强度（每 5 秒一次）
 * @param ifname WiFi 网卡名
 */
void monitor_rssi_periodically(const std::string& ifname) {
    std::cout << "开始周期性监控 " << ifname << " 的信号强度（每 5 秒更新一次）...\n";
    while (true) {  // 无限循环，按 Ctrl+C 退出
        auto rssi = get_wifi_rssi(ifname);
        if (rssi) {
            std::cout << "当前 RSSI：" << *rssi << " dBm（";
            // 根据 RSSI 给出信号质量描述
            if (*rssi >= -50) std::cout << "极强）\n";
            else if (*rssi >= -70) std::cout << "良好）\n";
            else if (*rssi >= -80) std::cout << "一般）\n";
            else if (*rssi >= -90) std::cout << "较弱）\n";
            else std::cout << "极弱，可能断开）\n";
        } else {
            std::cout << "获取 RSSI 失败\n";
        }
        sleep(5);  // 等待 5 秒
    }
}

int main(int argc, char* argv[]) {
    // 检查参数：需要传入网卡名（如 ./wifi_rssi wlan0）
    if (argc != 2) {
        std::cerr << "用法：" << argv[0] << " <WiFi网卡名>\n";
        std::cerr << "示例：" << argv[0] << " wlan0\n";
        std::cerr << "提示：用 'ip link' 命令查看你的网卡名\n";
        return 1;
    }
    std::string ifname = argv[1];  // 从命令行获取网卡名

    // 步骤 1：先判断是不是 WiFi 网卡
    if (!is_wifi_interface(ifname)) {
        std::cerr << "错误：" << ifname << " 不是 WiFi 网卡\n";
        return 1;
    }

    // 步骤 2：获取一次 RSSI 并打印
    auto rssi = get_wifi_rssi(ifname);
    if (rssi) {
        std::cout << "WiFi 信号强度：" << *rssi << " dBm\n";
    } else {
        std::cout << "获取 RSSI 失败\n";
        return 1;
    }

    // 步骤 3：（可选）开启周期性监控
    monitor_rssi_periodically(ifname);

    return 0;
}