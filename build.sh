#!/bin/bash

# 创建构建目录
mkdir -p build
cd build

# 配置项目
# cmake .. -DCMAKE_BUILD_TYPE=Release
cmake .. -DCMAKE_BUILD_TYPE=Debug

# 构建项目
make -j$(nproc)

echo "构建完成！可执行文件在: build/bin/fastHashMap"
