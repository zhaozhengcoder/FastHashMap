#pragma once
#include <vector>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <optional>
#include <string>
#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>
#include <memory>

template <typename KeyType, typename ValueType>
class FastHashMap {
public:
    enum class ReadMode {
        DISK,   // 默认磁盘模式，不拷贝到内存
        MMAP    // 使用mmap和mlock
    };

    struct HashTableHeader {
        uint64_t bucketCount;
        uint64_t keyCount;
    };

    struct Bucket {
        KeyType key;
        ValueType value;
        bool occupied = false;
        bool deleted = false;
    };

    class Reader {
    public:
        virtual ~Reader() = default;
        virtual const void* GetData() const = 0;
        virtual size_t GetSize() const = 0;
    };

    // 磁盘模式
    class DiskReader : public Reader {
    public:
        DiskReader(const std::string& filePath) : _filePath(filePath), _fileSize(0), _headerRead(false) {
            // 打开文件并获取大小
            _fd = open(filePath.c_str(), O_RDONLY);
            if (_fd != -1) {
                off_t fileSize = lseek(_fd, 0, SEEK_END);
                if (fileSize != -1) {
                    _fileSize = static_cast<size_t>(fileSize);
                }
            }
        }

        ~DiskReader() override {
            if (_fd != -1) {
                close(_fd);
            }
        }

        const void* GetData() const override {
            return nullptr;
        }

        size_t GetSize() const override {
            return _fileSize;
        }

        int GetFileDescriptor() const {
            return _fd;
        }

        bool ReadAt(void* buffer, size_t size, off_t offset) const {
            if (_fd == -1) {
                return false;
            }

            ssize_t readBytes = pread(_fd, buffer, size, offset);
            return readBytes == static_cast<ssize_t>(size);
        }

        bool ReadHeader(HashTableHeader& header) const {
            if (_fd == -1 || _fileSize < sizeof(HashTableHeader)) {
                return false;
            }

            return ReadAt(&header, sizeof(HashTableHeader), 0);
        }

        bool ReadBucket(Bucket& bucket, size_t bucketIndex) const {
            if (_fd == -1) {
                return false;
            }

            size_t offset = sizeof(HashTableHeader) + bucketIndex * sizeof(Bucket);
            return ReadAt(&bucket, sizeof(Bucket), offset);
        }

    private:
        int _fd = -1;
        std::string _filePath;
        size_t _fileSize = 0;
        mutable bool _headerRead = false;
    };

    // MmapReader实现：使用mmap和mlock
    class MmapReader : public Reader {
    public:
        MmapReader(const std::string& filePath) {
            int fd = open(filePath.c_str(), O_RDONLY);
            if (fd == -1) {
                return;
            }

            off_t fileSize = lseek(fd, 0, SEEK_END);
            if (fileSize == -1) {
                close(fd);
                return;
            }
            lseek(fd, 0, SEEK_SET);

            _size = static_cast<size_t>(fileSize);
            _data = mmap(NULL, _size, PROT_READ, MAP_PRIVATE, fd, 0);
            if (_data == MAP_FAILED) {
                _data = nullptr;
                _size = 0;
            } else {
                mlock(_data, _size);
            }

            close(fd);
        }

        ~MmapReader() override {
            if (_data && _data != MAP_FAILED) {
                munlock(_data, _size);
                munmap(_data, _size);
            }
        }

        const void* GetData() const override {
            return _data;
        }

        size_t GetSize() const override {
            return _size;
        }

    private:
        void* _data = nullptr;
        size_t _size = 0;
    };

    FastHashMap() : _bucket(nullptr), _bucketCount(0), _keyCount(0), _header(nullptr), _isExternalMemory(false), _isReadOnly(false) {}

    ~FastHashMap() {
        if (_bucket && !_isExternalMemory && !_reader) {
            delete[] reinterpret_cast<char*>(_header);
        }
        // _reader will be automatically deleted by unique_ptr
    }

    bool Init(size_t initialCapacity = 1024) {
        _bucketCount = 1;
        while (_bucketCount < initialCapacity) {
            _bucketCount <<= 1;
        }

        size_t totalSize = sizeof(HashTableHeader) + _bucketCount * sizeof(Bucket);
        _header = new (new char[totalSize]) HashTableHeader();
        _header->bucketCount = _bucketCount;
        _header->keyCount = 0;
        _bucket = reinterpret_cast<Bucket*>(reinterpret_cast<char*>(_header) + sizeof(HashTableHeader));
        _keyCount = 0;
        _isExternalMemory = false;

        for (size_t i = 0; i < _bucketCount; ++i) {
            _bucket[i].occupied = false;
            _bucket[i].deleted = false;
        }

        return true;
    }

    bool Insert(const KeyType& key, const ValueType& value) {
        if (_isReadOnly) {
            return false;
        }

        if (_bucket == nullptr) {
            if (!Init()) {
                return false;
            }
        }

        if (_keyCount >= _bucketCount * 0.75) {
            if (!Resize(_bucketCount * 2)) {
                return false;
            }
        }

        uint64_t hashValue = Hash(key);
        uint64_t bucketIndex = hashValue & (_bucketCount - 1);
        uint64_t probeCount = 0;

        while (probeCount < _bucketCount) {
            if (!_bucket[bucketIndex].occupied || _bucket[bucketIndex].deleted) {
                _bucket[bucketIndex].key = key;
                _bucket[bucketIndex].value = value;
                _bucket[bucketIndex].occupied = true;
                _bucket[bucketIndex].deleted = false;
                _keyCount++;
                _header->keyCount = _keyCount;
                return true;
            } else if (_bucket[bucketIndex].key == key) {
                _bucket[bucketIndex].value = value;
                return true;
            }

            // 线性探测
            bucketIndex = (bucketIndex + 1) & (_bucketCount - 1);
            probeCount++;
        }
        return false;
    }

    std::optional<ValueType> Find(const KeyType& key) const {
        if (_bucketCount == 0) {
            return std::nullopt;
        }

        uint64_t hashValue = Hash(key);
        uint64_t bucketIndex = hashValue & (_bucketCount - 1);
        uint64_t probeCount = 0;

        // 检查是否为Disk模式
        bool isDiskMode = (_bucket == nullptr && _reader != nullptr);
        DiskReader* diskReader = nullptr;
        
        if (isDiskMode) {
            diskReader = static_cast<DiskReader*>(_reader.get());
        }

        while (probeCount < _bucketCount) {
            Bucket currentBucket;
            
            if (isDiskMode) {
                // Disk模式：读取特定桶
                if (!diskReader->ReadBucket(currentBucket, bucketIndex)) {
                    return std::nullopt;
                }
            } else {
                // MMAP或普通模式：直接访问内存
                currentBucket = _bucket[bucketIndex];
            }

            if (!currentBucket.occupied) {
                return std::nullopt;
            } else if (currentBucket.key == key && !currentBucket.deleted) {
                return currentBucket.value;
            }

            // 线性探测
            bucketIndex = (bucketIndex + 1) & (_bucketCount - 1);
            probeCount++;
        }

        return std::nullopt;
    }

    bool Delete(const KeyType& key) {
        if (_isReadOnly) {
            return false;
        }

        if (_bucket == nullptr) {
            return false;
        }

        uint64_t hashValue = Hash(key);
        uint64_t bucketIndex = hashValue & (_bucketCount - 1);
        uint64_t probeCount = 0;

        while (probeCount < _bucketCount) {
            if (!_bucket[bucketIndex].occupied) {
                return false;
            } else if (_bucket[bucketIndex].key == key && !_bucket[bucketIndex].deleted) {
                _bucket[bucketIndex].deleted = true;
                _keyCount--;
                _header->keyCount = _keyCount;
                return true;
            }

            // 线性探测
            bucketIndex = (bucketIndex + 1) & (_bucketCount - 1);
            probeCount++;
        }

        return false;
    }

    // 导出为bytes块
    void* Export(size_t& size) const {
        if (_header == nullptr) {
            size = 0;
            return nullptr;
        }

        size = sizeof(HashTableHeader) + _bucketCount * sizeof(Bucket);
        void* data = new char[size];
        std::memcpy(data, _header, size);
        return data;
    }

    // 从bytes块加载数据（对应MountForRead）
    bool MountForRead(const void* data, size_t size) {
        if (size < sizeof(HashTableHeader)) {
            return false;
        }

        if (_bucket && !_isExternalMemory) {
            delete[] reinterpret_cast<char*>(_header);
        }

        // 复制数据
        _header = new (new char[size]) HashTableHeader();
        std::memcpy(_header, data, size);
        _bucketCount = _header->bucketCount;
        _keyCount = _header->keyCount;
        _bucket = reinterpret_cast<Bucket*>(reinterpret_cast<char*>(_header) + sizeof(HashTableHeader));
        _isExternalMemory = false; // 复制了数据，所以这是内部内存

        return true;
    }

    // 为写入挂载内存（对应MountForWrite）
    // 基于一块外部的内存空间，构建hashmap. 后续这段空间可以直接 dump 到文件后，被其他 hashmap 挂载
    bool MountForWrite(void* data, size_t size) {
        if (size < sizeof(HashTableHeader)) {
            return false;
        }

        if (_bucket && !_isExternalMemory) {
            delete[] reinterpret_cast<char*>(_header);
        }

        // 直接使用提供的内存
        _header = reinterpret_cast<HashTableHeader*>(data);
        _bucketCount = _header->bucketCount;
        _keyCount = _header->keyCount;
        _bucket = reinterpret_cast<Bucket*>(reinterpret_cast<char*>(_header) + sizeof(HashTableHeader));
        _isExternalMemory = true; // 这是外部提供的内存，不要在析构函数中释放

        return true;
    }

    size_t Size() const {
        return _keyCount;
    }

    size_t Capacity() const {
        return _bucketCount;
    }

    void Clear() {
        if (_isReadOnly || !_bucket) {
            return;
        }

        for (size_t i = 0; i < _bucketCount; ++i) {
            _bucket[i].occupied = false;
            _bucket[i].deleted = false;
        }
        _keyCount = 0;
        _header->keyCount = 0;
    }

    bool IsExternalMemory() const {
        return _isExternalMemory;
    }

    // 从文件加载数据
    bool LoadFromFile(const std::string& filePath, ReadMode mode = ReadMode::DISK, bool warmup = false) {
        if (_bucket && !_isExternalMemory) {
            delete[] reinterpret_cast<char*>(_header);
        }

        // 重置状态
        _bucket = nullptr;
        _bucketCount = 0;
        _keyCount = 0;
        _header = nullptr;
        _isExternalMemory = false;
        _isReadOnly = true;

        // 根据模式创建不同的Reader
        if (mode == ReadMode::MMAP) {
            _reader = std::make_unique<MmapReader>(filePath);
            const void* data = _reader->GetData();
            size_t size = _reader->GetSize();

            if (!data || size < sizeof(HashTableHeader)) {
                _reader.reset();
                return false;
            }

            // 直接使用mmap提供的数据
            _header = const_cast<HashTableHeader*>(reinterpret_cast<const HashTableHeader*>(data));
            _bucketCount = _header->bucketCount;
            _keyCount = _header->keyCount;
            _bucket = const_cast<Bucket*>(reinterpret_cast<const Bucket*>(reinterpret_cast<const char*>(data) + sizeof(HashTableHeader)));
            _isExternalMemory = true; // 使用外部内存

            // 预热
            if (warmup) {
                for (size_t i = 0; i < _bucketCount; ++i) {
                    volatile bool occupied = _bucket[i].occupied;
                    (void)occupied; // 防止编译器优化
                }
            }
        } else {
            _reader = std::make_unique<DiskReader>(filePath);
            size_t size = _reader->GetSize();

            if (size < sizeof(HashTableHeader)) {
                _reader.reset();
                return false;
            }

            // 读取哈希表头部
            HashTableHeader header;
            DiskReader* diskReader = static_cast<DiskReader*>(_reader.get());
            if (!diskReader->ReadHeader(header)) {
                _reader.reset();
                return false;
            }

            // 保存头部信息
            _bucketCount = header.bucketCount;
            _keyCount = header.keyCount;
            _isExternalMemory = true; // 使用外部存储

            // 预热
            if (warmup) {
                Bucket bucket;
                for (size_t i = 0; i < _bucketCount; ++i) {
                    diskReader->ReadBucket(bucket, i);
                }
            }
        }

        return true;
    }

private:
    uint64_t Hash(const KeyType& key) const {
        // 针对不同类型的键使用不同的哈希策略
        if constexpr (std::is_integral_v<KeyType>) {
            // 对于整数类型，使用Jenkins哈希函数
            uint64_t hash = key;
            hash = (hash + 0x7ed55d16) + (hash << 12);
            hash = (hash ^ 0xc761c23c) ^ (hash >> 19);
            hash = (hash + 0x165667b1) + (hash << 5);
            hash = (hash + 0xd3a2646c) ^ (hash << 9);
            hash = (hash + 0xfd7046c5) + (hash << 3);
            hash = (hash ^ 0xb55a4f09) ^ (hash >> 16);
            return hash;
        } else if constexpr (std::is_same_v<KeyType, std::string>) {
            // 对于字符串类型，使用djb2哈希函数
            uint64_t hash = 5381;
            for (char c : key) {
                hash = ((hash << 5) + hash) + c; // hash * 33 + c
            }
            return hash;
        } else {
            // 对于其他类型，使用std::hash
            return std::hash<KeyType>()(key);
        }
    }

    // 扩容哈希表
    bool Resize(size_t newCapacity) {
        if (_isReadOnly) {
            return false;
        }

        // 保存旧数据
        HashTableHeader* oldHeader = _header;
        Bucket* oldBucket = _bucket;
        size_t oldBucketCount = _bucketCount;

        _bucket = nullptr;
        _bucketCount = 0;
        _keyCount = 0;
        _header = nullptr;

        if (!Init(newCapacity)) {
            // 恢复旧数据
            _header = oldHeader;
            _bucket = oldBucket;
            _bucketCount = oldBucketCount;
            _keyCount = oldHeader->keyCount;
            return false;
        }

        // 重新插入旧数据
        for (size_t i = 0; i < oldBucketCount; ++i) {
            if (oldBucket[i].occupied && !oldBucket[i].deleted) {
                Insert(oldBucket[i].key, oldBucket[i].value);
            }
        }

        delete[] reinterpret_cast<char*>(oldHeader);
        return true;
    }

private:
    Bucket* _bucket;
    size_t _bucketCount;
    size_t _keyCount;
    HashTableHeader* _header;
    bool _isExternalMemory;          // 标记是否使用外部提供的内存
    bool _isReadOnly;                // 标记是否为只读模式
    std::unique_ptr<Reader> _reader; // Reader用于从文件加载数据
};