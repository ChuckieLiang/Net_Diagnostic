#ifndef AI_ANALYZER_H
#define AI_ANALYZER_H

#include <string>
#include <vector>

/**
 * @brief AI分析结果结构体
 * 
 * 存储AI分析网络状况后的结果信息
 */
struct AIAnalysisResult {
    std::string summary;              // 总体摘要
    std::string problem_description;  // 问题描述
    std::string suggested_solution;   // 建议解决方案
    int severity_level;               // 问题严重等级 (1-5)
};

/**
 * @brief AI网络分析器类
 * 
 * 模拟与AI模型交互，分析网络状况并提供诊断建议。
 * 在实际实现中，这部分可能需要与外部AI服务通信。
 */
class AIAnalyzer {
public:
    /**
     * @brief 构造函数
     * 
     * 初始化AI分析器
     */
    AIAnalyzer();
    
    /**
     * @brief 析构函数
     */
    ~AIAnalyzer();
    
    /**
     * @brief 分析网络状况
     * 
     * 根据提供的网络指标数据，使用AI模型分析网络状况
     * 
     * @param metrics_json JSON格式的网络指标数据
     * @return AI分析结果
     */
    AIAnalysisResult analyzeNetwork(const std::string& metrics_json);
    
    /**
     * @brief 分析特定应用的网络问题
     * 
     * 根据应用的网络使用情况，分析可能存在的问题
     * 
     * @param app_name 应用名称
     * @param app_metrics_json JSON格式的应用网络指标数据
     * @return AI分析结果
     */
    AIAnalysisResult analyzeAppNetwork(const std::string& app_name, 
                                      const std::string& app_metrics_json);
    
    /**
     * @brief 生成网络报告
     * 
     * 根据历史数据生成详细的网络状况报告
     * 
     * @param period_seconds 分析周期（秒）
     * @return 网络报告内容
     */
    std::string generateNetworkReport(int period_seconds);
    
private:
    /**
     * @brief 与AI模型通信
     * 
     * 发送数据到AI模型并获取分析结果
     * 
     * @param request_json JSON格式的请求数据
     * @return JSON格式的响应数据
     */
    std::string communicateWithAIModel(const std::string& request_json);
    
    /**
     * @brief 格式化输出结果
     * 
     * 将AI分析结果格式化为标准格式
     * 
     * @param raw_result 原始AI分析结果
     * @return 格式化后的分析结果
     */
    AIAnalysisResult formatResult(const std::string& raw_result);
    
    // AI模型相关参数
    std::string model_endpoint_;     // AI模型服务端点
    int timeout_seconds_;            // 请求超时时间
    bool is_enabled_;                // AI分析功能是否启用
};

#endif // AI_ANALYZER_H