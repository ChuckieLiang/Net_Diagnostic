CXX = g++
CXXFLAGS = -std=c++11 -Wall -Wextra -Iinclude `pkg-config --cflags dbus-1 dbus-glib-1 libnl-3.0`
LDFLAGS = `pkg-config --libs dbus-1 dbus-glib-1 libnl-3.0` -lpthread

# 目录结构
SRC_DIR = src
INCLUDE_DIR = include
DBUS_DIR = dbus
CONFIG_DIR = config
BUILD_DIR = build

# 生成DBus代码
DBUS_XML = $(DBUS_DIR)/com.network.diagnostic.xml
DBUS_CODE_GEN = dbusxx-xml2cpp
DBUS_H = $(INCLUDE_DIR)/dbus_adaptor.h
DBUS_CPP = $(SRC_DIR)/dbus_adaptor.cpp

# 源文件和目标文件
SRCS = $(wildcard $(SRC_DIR)/*.cpp)
OBJS = $(patsubst $(SRC_DIR)/%.cpp, $(BUILD_DIR)/%.o, $(SRCS))

# 目标可执行文件
TARGET = network_diagnostic

# 默认目标
all: $(BUILD_DIR) $(DBUS_H) $(DBUS_CPP) $(TARGET)

# 创建构建目录
$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

# 生成DBus适配器代码
$(DBUS_H) $(DBUS_CPP): $(DBUS_XML)
	$(DBUS_CODE_GEN) $(DBUS_XML) --adaptor=$(DBUS_CPP) --proxy=$(DBUS_H)

# 编译源文件，支持子目录
$(BUILD_DIR)/%.o: $(SRC_DIR)/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

# 链接目标文件
$(TARGET): $(OBJS)
	$(CXX) $(OBJS) -o $@ $(LDFLAGS)

# 清理
clean:
	rm -rf $(BUILD_DIR) $(TARGET) $(DBUS_H) $(DBUS_CPP)

# 安装
install: $(TARGET)
	install -d /usr/local/bin
	install -m 755 $(TARGET) /usr/local/bin/
	install -d /etc/$(TARGET)
	install -m 644 $(CONFIG_DIR)/network_diagnostic.conf /etc/$(TARGET)/

# 卸载
uninstall:
	rm -f /usr/local/bin/$(TARGET)
	rm -rf /etc/$(TARGET)

.PHONY: all clean install uninstall