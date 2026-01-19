# 构建说明

## 快速开始

1. 给构建脚本添加执行权限：
   ```bash
   chmod +x build.sh
   ```

2. 运行构建脚本：
   ```bash
   ./build.sh
   ```

3. 运行程序：
   ```bash
   ./build/bin/fastHashMap
   ```

## 手动构建

1. 创建构建目录：
   ```bash
   mkdir build && cd build
   ```

2. 配置项目：
   ```bash
   cmake .. -DCMAKE_BUILD_TYPE=Release
   ```

3. 构建：
   ```bash
   make -j$(nproc)
   ```

## 构建类型

- **Release** (默认): 优化版本
  ```bash
  cmake .. -DCMAKE_BUILD_TYPE=Release
  ```

- **Debug**: 调试版本
  ```bash
  cmake .. -DCMAKE_BUILD_TYPE=Debug
  ```

## 清理构建

```bash
rm -rf build
```

## 依赖

- CMake 3.10 或更高版本
- C++17 兼容的编译器 (g++ 7+, clang++ 5+)