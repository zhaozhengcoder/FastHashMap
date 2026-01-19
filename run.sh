#!/bin/bash

# 检查可执行文件是否存在
if [ ! -f "build/bin/fastHashMap" ]; then
    echo "错误: 可执行文件 build/bin/fastHashMap 不存在！"
    echo "请先运行 ./build.sh 进行编译"
    exit 1
fi

# 运行程序
echo "运行 fastHashMap..."
echo "==================="
./build/bin/fastHashMap "$@"

echo "==================="
echo "程序执行完成"
