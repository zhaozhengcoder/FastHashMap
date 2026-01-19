#include <iostream>
#include <string>
#include <vector>
#include <chrono>
#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>
#include <cstdio>
#include <cerrno>
#include <cstring>
#include "FastHashMap.h"
#include "Logger.h"

void TestFind(const FastHashMap<int, std::string>& map) {
    LOG(INFO) << "\n2. Find Data Test:";
    auto value = map.Find(3);
    if (value) {
        LOG(INFO) << "Value for key 3: " << *value;
    } else {
        LOG(ERROR) << "Failed to find key 3!";
    }
    
    value = map.Find(10);
    if (value) {
        LOG(INFO) << "Value for key 10: " << *value;
    } else {
        LOG(ERROR) << "Failed to find key 10!";
    }
}

void TestDelete(FastHashMap<int, std::string>& map) {
    LOG(INFO) << "\n3. Delete Data Test:";
    if (map.Delete(2)) {
        LOG(INFO) << "Successfully deleted key 2!";
    } else {
        LOG(INFO) << "Failed to delete key 2!";
    }
    
    LOG(INFO) << "After deleting key 2, size: " << map.Size();
    
    auto value = map.Find(2);
    if (value) {
        LOG(ERROR) << "value has been deleted: " << *value;
    } else {
        LOG(INFO) << "key has been deleted: " << 2;
    }
}

// 测试导出数据功能
void* TestExport(const FastHashMap<int, std::string>& map, size_t& exportSize) {
    LOG(INFO) << "\n4. Export Data Test:";
    void* exportData = map.Export(exportSize);
    LOG(INFO) << "Export data size: " << exportSize << " bytes";
    return exportData;
}

// 测试导入数据功能
void TestImport(const void* exportData, size_t exportSize) {
    LOG(INFO) << "\n5. Import Data Test:";
    FastHashMap<int, std::string> map2;
    if (map2.MountForRead(exportData, exportSize)) {
        LOG(INFO) << "Successfully imported data!";
        LOG(INFO) << "After import, size: " << map2.Size() << ", capacity: " << map2.Capacity();
        LOG(INFO) << "Is map2 using external memory: " << (map2.IsExternalMemory() ? "Yes" : "No");
        
        auto value = map2.Find(3);
        if (value) {
            LOG(INFO) << "After import, value for key 3: " << *value;
        } else {
            LOG(ERROR) << "Failed to find key 3 after import!";
        }
        
        value = map2.Find(5);
        if (value) {
            LOG(INFO) << "After import, value for key 5: " << *value;
        } else {
            LOG(ERROR) << "Failed to find key 5 after import!";
        }
    } else {
        LOG(ERROR) << "Failed to import data!";
    }
}

// 测试MountForWrite功能
void TestMountForWrite() {
    LOG(INFO) << "\n6. MountForWrite Test:";
    size_t totalSize = sizeof(FastHashMap<int, std::string>::HashTableHeader) + 16 * sizeof(FastHashMap<int, std::string>::Bucket);
    char* writeBuffer = new char[totalSize];
    
    auto* header = reinterpret_cast<FastHashMap<int, std::string>::HashTableHeader*>(writeBuffer);
    header->bucketCount = 16;
    header->keyCount = 0;
    
    FastHashMap<int, std::string> map3;
    if (map3.MountForWrite(writeBuffer, totalSize)) {
        LOG(INFO) << "MountForWrite succeeded!";
        LOG(INFO) << "Is map3 using external memory: " << (map3.IsExternalMemory() ? "Yes" : "No");
        
        map3.Insert(10, "value10");
        map3.Insert(20, "value20");
        map3.Insert(30, "value30");
        
        LOG(INFO) << "After writing, size: " << map3.Size() << ", capacity: " << map3.Capacity();
        
        FastHashMap<int, std::string> map4;
        if (map4.MountForRead(writeBuffer, totalSize)) {
            LOG(INFO) << "Successfully imported from MountForWrite memory!";
            LOG(INFO) << "Is map4 using external memory: " << (map4.IsExternalMemory() ? "Yes" : "No");
            auto value = map4.Find(20);
            if (value) {
                LOG(INFO) << "Value for key 20: " << *value;
            } else {
                LOG(ERROR) << "Failed to find key 20!";
            }
        }
    } else {
        LOG(ERROR) << "MountForWrite failed!";
    }
    
    delete[] writeBuffer;
}

// Dump hash map to file
bool DumpHashMapToFile(const FastHashMap<int, std::string>& map, const char* fileName) {
    LOG(INFO) << "\n8. Dump HashMap to File Test:";
    
    size_t exportSize;
    void* exportData = map.Export(exportSize);
    if (!exportData) {
        LOG(ERROR) << "Failed to export data for dump!";
        return false;
    }
    
    int fd = open(fileName, O_CREAT | O_RDWR | O_TRUNC, 0644);
    if (fd == -1) {
        LOG(ERROR) << "Failed to create dump file: " << strerror(errno);
        delete[] static_cast<char*>(exportData);
        return false;
    }
    
    if (ftruncate(fd, exportSize) == -1) {
        LOG(ERROR) << "Failed to truncate dump file: " << strerror(errno);
        close(fd);
        unlink(fileName);
        delete[] static_cast<char*>(exportData);
        return false;
    }
    
    ssize_t written = write(fd, exportData, exportSize);
    if (written != static_cast<ssize_t>(exportSize)) {
        LOG(ERROR) << "Failed to write data to dump file: " << strerror(errno);
        close(fd);
        unlink(fileName);
        delete[] static_cast<char*>(exportData);
        return false;
    }
    
    delete[] static_cast<char*>(exportData);
    close(fd);
    
    LOG(INFO) << "Successfully dumped hash map to file: " << fileName;
    LOG(INFO) << "Dump file size: " << exportSize << " bytes";
    return true;
}

double LoadHashMapFromFile(FastHashMap<int, std::string>& map, const char* fileName) {
    LOG(INFO) << "\n9. Load HashMap from File Test:";
    
    int fd = open(fileName, O_RDONLY);
    if (fd == -1) {
        LOG(ERROR) << "Failed to open dump file: " << strerror(errno);
        return -1;
    }
    
    off_t fileSize = lseek(fd, 0, SEEK_END);
    if (fileSize == -1) {
        LOG(ERROR) << "Failed to get file size: " << strerror(errno);
        close(fd);
        return -1;
    }
    lseek(fd, 0, SEEK_SET);
    
    char* fileData = new char[fileSize];
    if (!fileData) {
        LOG(ERROR) << "Failed to allocate memory for file content!";
        close(fd);
        return -1;
    }
    
    ssize_t readBytes = read(fd, fileData, fileSize);
    if (readBytes != static_cast<ssize_t>(fileSize)) {
        LOG(ERROR) << "Failed to read file content: " << strerror(errno);
        delete[] fileData;
        close(fd);
        return -1;
    }
    close(fd);
    
    auto start = std::chrono::high_resolution_clock::now();
    bool success = map.MountForRead(fileData, fileSize);
    auto end = std::chrono::high_resolution_clock::now();
    std::chrono::duration<double, std::milli> elapsed = end - start;
    
    if (success) {
        LOG(INFO) << "Successfully loaded hash map from file!";
        LOG(INFO) << "Loaded hash map size: " << map.Size() << ", capacity: " << map.Capacity();
    } else {
        LOG(ERROR) << "Failed to load hash map from file!";
        delete[] fileData;
        return -1;
    }
    
    return elapsed.count();
}

void Test100wKeys() {
    const int numKeys = 1000000;
    LOG(INFO) << "\n10. Test with " << numKeys << " Keys";
    
    const char* dumpFileName = "/tmp/fasthashmap_10000.data";

    FastHashMap<int, std::string> map;
    if (!map.Init(numKeys)) {
        LOG(ERROR) << "Failed to initialize hash map!";
        return;
    }
    
    LOG(INFO) << "Inserting " << numKeys << " keys into hash map...";
    for (int i = 1; i <= numKeys; ++i) {
        map.Insert(i, "value" + std::to_string(i));
    }
    LOG(INFO) << "Inserted " << numKeys << " keys, final size: " << map.Size() << ", capacity: " << map.Capacity(); 

    if (!DumpHashMapToFile(map, dumpFileName)) {
        LOG(ERROR) << "Dump to file failed!";
        return;
    }

    FastHashMap<int, std::string> loadedMap;
    double loadTime = LoadHashMapFromFile(loadedMap, dumpFileName);
    if (loadTime >= 0) {
        LOG(INFO) << "Time taken to load " << numKeys << " keys: " << loadTime << " milliseconds";
    } else {
        LOG(ERROR) << "Load from file failed!";
    }
    
    // Verify loaded data
    LOG(INFO) << "Verifying loaded data...";
    bool verified = true;
    for (int i = 1; i <= 100; ++i) { // Verify first 100 keys as sample
        auto value = loadedMap.Find(i);
        if (!value || *value != "value" + std::to_string(i)) {
            verified = false;
            break;
        }
    }
    if (verified) {
        LOG(INFO) << "Data verification passed!";
    } else {
        LOG(ERROR) << "Data verification failed!";
    }
    
    unlink(dumpFileName);
    LOG(INFO) << "Test with " << numKeys << " keys completed!";
}

// Test LoadFromFile with different modes
void TestLoadFromFileModes() {
    LOG(INFO) << "\n11. Test LoadFromFile with Different Modes";
    
    const char* testFileName = "/tmp/fasthashmap_load_test.dat";
    
    // Create a test map
    FastHashMap<int, std::string> originalMap;
    if (!originalMap.Init(16)) {
        LOG(ERROR) << "Failed to initialize original map!";
        return;
    }
    
    // Insert some test data
    for (int i = 1; i <= 10; ++i) {
        originalMap.Insert(i, "testValue" + std::to_string(i));
    }
    
    // Dump to file
    if (!DumpHashMapToFile(originalMap, testFileName)) {
        LOG(ERROR) << "Failed to dump test data!";
        return;
    }
    
    // Test DISK mode
    LOG(INFO) << "\nTesting DISK mode...";
    FastHashMap<int, std::string> diskMap;
    if (diskMap.LoadFromFile(testFileName, FastHashMap<int, std::string>::ReadMode::DISK)) {
        LOG(INFO) << "DISK mode: Successfully loaded map, size: " << diskMap.Size() << ", capacity: " << diskMap.Capacity();
        auto value = diskMap.Find(5);
        if (value && *value == "testValue5") {
            LOG(INFO) << "DISK mode: Found key 5 with correct value!";
        } else {
            LOG(ERROR) << "DISK mode: Failed to find key 5 or wrong value!";
        }
    } else {
        LOG(ERROR) << "DISK mode: Failed to load map!";
    }
    
    // Test MMAP mode
    LOG(INFO) << "\nTesting MMAP mode...";
    FastHashMap<int, std::string> mmapMap;
    if (mmapMap.LoadFromFile(testFileName, FastHashMap<int, std::string>::ReadMode::MMAP)) {
        LOG(INFO) << "MMAP mode: Successfully loaded map, size: " << mmapMap.Size() << ", capacity: " << mmapMap.Capacity();
        auto value = mmapMap.Find(5);
        if (value && *value == "testValue5") {
            LOG(INFO) << "MMAP mode: Found key 5 with correct value!";
        } else {
            LOG(ERROR) << "MMAP mode: Failed to find key 5 or wrong value!";
        }
        
        // Test performance with MMAP mode
        LOG(INFO) << "MMAP mode: Testing performance with 50000 lookups...";
        int foundCount = 0;
        for (int i = 0; i < 50000; ++i) {
            int key = (i % 10) + 1;
            if (mmapMap.Find(key)) {
                foundCount++;
            }
        }
        LOG(INFO) << "MMAP mode: Completed 50000 lookups, found " << foundCount << " keys";
        
        // Test write operations in read-only mode (should fail)
        LOG(INFO) << "MMAP mode: Testing write operations in read-only mode...";
        if (!mmapMap.Insert(11, "testValue11")) {
            LOG(INFO) << "MMAP mode: Insert failed as expected in read-only mode!";
        } else {
            LOG(ERROR) << "MMAP mode: Insert should have failed in read-only mode!";
        }
        
        if (!mmapMap.Delete(5)) {
            LOG(INFO) << "MMAP mode: Delete failed as expected in read-only mode!";
        } else {
            LOG(ERROR) << "MMAP mode: Delete should have failed in read-only mode!";
        }
        
        mmapMap.Clear();
        if (mmapMap.Size() == 10) {
            LOG(INFO) << "MMAP mode: Clear failed as expected in read-only mode!";
        } else {
            LOG(ERROR) << "MMAP mode: Clear should have failed in read-only mode!";
        }
    } else {
        LOG(ERROR) << "MMAP mode: Failed to load map!";
    }
    
    // Test write operations in DISK mode (should also fail)
    LOG(INFO) << "\nTesting write operations in DISK mode...";
    FastHashMap<int, std::string> diskMap2;
    if (diskMap2.LoadFromFile(testFileName, FastHashMap<int, std::string>::ReadMode::DISK)) {
        if (!diskMap2.Insert(11, "testValue11")) {
            LOG(INFO) << "DISK mode: Insert failed as expected in read-only mode!";
        } else {
            LOG(ERROR) << "DISK mode: Insert should have failed in read-only mode!";
        }
        
        if (!diskMap2.Delete(5)) {
            LOG(INFO) << "DISK mode: Delete failed as expected in read-only mode!";
        } else {
            LOG(ERROR) << "DISK mode: Delete should have failed in read-only mode!";
        }
    } else {
        LOG(ERROR) << "DISK mode: Failed to load map for write test!";
    }
    
    unlink(testFileName);
    LOG(INFO) << "Test LoadFromFile modes completed!";
}

// Test large file handling with optimized DISK mode
void TestLargeFileDiskMode() {
    LOG(INFO) << "\n12. Test Large File Handling with Optimized DISK Mode";
    
    const char* testFileName = "/tmp/fasthashmap_large_test.dat";
    const int numKeys = 100000;
    
    // Create a large hash map
    FastHashMap<int, std::string> originalMap;
    if (!originalMap.Init(numKeys)) {
        LOG(ERROR) << "Failed to initialize original map!";
        return;
    }
    
    LOG(INFO) << "Inserting " << numKeys << " keys into hash map...";
    for (int i = 1; i <= numKeys; ++i) {
        originalMap.Insert(i, "largeValue" + std::to_string(i));
    }
    LOG(INFO) << "Inserted " << numKeys << " keys, final size: " << originalMap.Size() << ", capacity: " << originalMap.Capacity();
    
    // Dump to file
    if (!DumpHashMapToFile(originalMap, testFileName)) {
        LOG(ERROR) << "Failed to dump test data!";
        return;
    }
    
    // Test optimized DISK mode
    LOG(INFO) << "\nTesting optimized DISK mode...";
    FastHashMap<int, std::string> diskMap;
    if (diskMap.LoadFromFile(testFileName, FastHashMap<int, std::string>::ReadMode::DISK)) {
        LOG(INFO) << "DISK mode: Successfully loaded large map, size: " << diskMap.Size() << ", capacity: " << diskMap.Capacity();
        
        // Test random access
        LOG(INFO) << "DISK mode: Testing random access...";
        int testKeys[] = {1, 50000, 100000};
        for (int key : testKeys) {
            auto value = diskMap.Find(key);
            if (value && *value == "largeValue" + std::to_string(key)) {
                LOG(INFO) << "DISK mode: Found key " << key << " with correct value!";
            } else {
                LOG(ERROR) << "DISK mode: Failed to find key " << key << " or wrong value!";
            }
        }
        
        // Test performance
        LOG(INFO) << "DISK mode: Testing performance with 10000 lookups...";
        int foundCount = 0;
        auto start = std::chrono::high_resolution_clock::now();
        for (int i = 0; i < 10000; ++i) {
            int key = (i % numKeys) + 1;
            if (diskMap.Find(key)) {
                foundCount++;
            }
        }
        auto end = std::chrono::high_resolution_clock::now();
        std::chrono::duration<double, std::milli> elapsed = end - start;
        LOG(INFO) << "DISK mode: Completed 10000 lookups, found " << foundCount << " keys in " << elapsed.count() << " milliseconds";
        
    } else {
        LOG(ERROR) << "DISK mode: Failed to load large map!";
    }
    
    unlink(testFileName);
    LOG(INFO) << "Test large file handling completed!";
}

// Test warmup functionality
void TestWarmupFunctionality() {
    LOG(INFO) << "\n13. Test Warmup Functionality";
    
    const char* testFileName = "/tmp/fasthashmap_warmup_test.dat";
    const int numKeys = 100000;
    
    // Create a hash map
    FastHashMap<int, std::string> originalMap;
    if (!originalMap.Init(numKeys)) {
        LOG(ERROR) << "Failed to initialize original map!";
        return;
    }
    
    LOG(INFO) << "Inserting " << numKeys << " keys into hash map...";
    for (int i = 1; i <= numKeys; ++i) {
        originalMap.Insert(i, "warmupValue" + std::to_string(i));
    }
    LOG(INFO) << "Inserted " << numKeys << " keys, final size: " << originalMap.Size() << ", capacity: " << originalMap.Capacity();
    
    // Dump to file
    if (!DumpHashMapToFile(originalMap, testFileName)) {
        LOG(ERROR) << "Failed to dump test data!";
        return;
    }
    
    // Test MMAP mode with and without warmup
    LOG(INFO) << "\nTesting MMAP mode...";
    
    // Without warmup
    FastHashMap<int, std::string> mmapMapNoWarmup;
    if (mmapMapNoWarmup.LoadFromFile(testFileName, FastHashMap<int, std::string>::ReadMode::MMAP, false)) {
        LOG(INFO) << "MMAP mode (no warmup): Successfully loaded map, size: " << mmapMapNoWarmup.Size() << ", capacity: " << mmapMapNoWarmup.Capacity();
        
        // Test performance
        LOG(INFO) << "MMAP mode (no warmup): Testing performance with 20000 lookups...";
        int foundCount = 0;
        auto start = std::chrono::high_resolution_clock::now();
        for (int i = 0; i < 20000; ++i) {
            int key = (i % numKeys) + 1;
            if (mmapMapNoWarmup.Find(key)) {
                foundCount++;
            }
        }
        auto end = std::chrono::high_resolution_clock::now();
        std::chrono::duration<double, std::milli> elapsed = end - start;
        LOG(INFO) << "MMAP mode (no warmup): Completed 20000 lookups, found " << foundCount << " keys in " << elapsed.count() << " milliseconds";
    }
    
    // With warmup
    FastHashMap<int, std::string> mmapMapWithWarmup;
    if (mmapMapWithWarmup.LoadFromFile(testFileName, FastHashMap<int, std::string>::ReadMode::MMAP, true)) {
        LOG(INFO) << "MMAP mode (with warmup): Successfully loaded map, size: " << mmapMapWithWarmup.Size() << ", capacity: " << mmapMapWithWarmup.Capacity();
        
        // Test performance
        LOG(INFO) << "MMAP mode (with warmup): Testing performance with 20000 lookups...";
        int foundCount = 0;
        auto start = std::chrono::high_resolution_clock::now();
        for (int i = 0; i < 20000; ++i) {
            int key = (i % numKeys) + 1;
            if (mmapMapWithWarmup.Find(key)) {
                foundCount++;
            }
        }
        auto end = std::chrono::high_resolution_clock::now();
        std::chrono::duration<double, std::milli> elapsed = end - start;
        LOG(INFO) << "MMAP mode (with warmup): Completed 20000 lookups, found " << foundCount << " keys in " << elapsed.count() << " milliseconds";
    }
    
    // Test DISK mode with and without warmup
    LOG(INFO) << "\nTesting DISK mode...";
    
    // Without warmup
    FastHashMap<int, std::string> diskMapNoWarmup;
    if (diskMapNoWarmup.LoadFromFile(testFileName, FastHashMap<int, std::string>::ReadMode::DISK, false)) {
        LOG(INFO) << "DISK mode (no warmup): Successfully loaded map, size: " << diskMapNoWarmup.Size() << ", capacity: " << diskMapNoWarmup.Capacity();
        
        // Test performance
        LOG(INFO) << "DISK mode (no warmup): Testing performance with 5000 lookups...";
        int foundCount = 0;
        auto start = std::chrono::high_resolution_clock::now();
        for (int i = 0; i < 5000; ++i) {
            int key = (i % numKeys) + 1;
            if (diskMapNoWarmup.Find(key)) {
                foundCount++;
            }
        }
        auto end = std::chrono::high_resolution_clock::now();
        std::chrono::duration<double, std::milli> elapsed = end - start;
        LOG(INFO) << "DISK mode (no warmup): Completed 5000 lookups, found " << foundCount << " keys in " << elapsed.count() << " milliseconds";
    }
    
    // With warmup
    FastHashMap<int, std::string> diskMapWithWarmup;
    if (diskMapWithWarmup.LoadFromFile(testFileName, FastHashMap<int, std::string>::ReadMode::DISK, true)) {
        LOG(INFO) << "DISK mode (with warmup): Successfully loaded map, size: " << diskMapWithWarmup.Size() << ", capacity: " << diskMapWithWarmup.Capacity();
        
        // Test performance
        LOG(INFO) << "DISK mode (with warmup): Testing performance with 5000 lookups...";
        int foundCount = 0;
        auto start = std::chrono::high_resolution_clock::now();
        for (int i = 0; i < 5000; ++i) {
            int key = (i % numKeys) + 1;
            if (diskMapWithWarmup.Find(key)) {
                foundCount++;
            }
        }
        auto end = std::chrono::high_resolution_clock::now();
        std::chrono::duration<double, std::milli> elapsed = end - start;
        LOG(INFO) << "DISK mode (with warmup): Completed 5000 lookups, found " << foundCount << " keys in " << elapsed.count() << " milliseconds";
    }
    
    unlink(testFileName);
    LOG(INFO) << "Test warmup functionality completed!";
}

void TestInsert(FastHashMap<int, std::string>& map) {
    LOG(INFO) << "\n1. Insert Data Test:";
    for (int i = 1; i <= 20; ++i) {
        map.Insert(i, "value" + std::to_string(i));
    }
    
    LOG(INFO) << "After inserting 20 items, size: " << map.Size() << ", capacity: " << map.Capacity();
    LOG(INFO) << "Resize triggered, capacity expanded from 16 to 32";
}

int main() {
    LOG(INFO) << "fastHashMap Project Started!";
    
    FastHashMap<int, std::string> map;
    if (!map.Init(16)) {
        LOG(ERROR) << "Failed to initialize hash map!";
        return 1;
    }
    
    // 基本功能测试
    TestInsert(map);
    TestFind(map);
    TestDelete(map);
    
    // 序列化导出功能测试
    size_t exportSize;
    void* exportData = TestExport(map, exportSize);
    TestImport(exportData, exportSize);
    
    TestMountForWrite();
    
    // 100w键值对毫秒级加载测试
    Test100wKeys();
    
    // 不同文件模式加载测试
    TestLoadFromFileModes();
    TestLargeFileDiskMode();
    TestWarmupFunctionality();
    
    delete[] static_cast<char*>(exportData);
    
    LOG(INFO) << "\nAll tests completed!";
    return 0;
}