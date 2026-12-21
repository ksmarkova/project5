#pragma once
#include <chrono>
#include <filesystem>
#include <fstream>
#include <stdexcept>

namespace lab5_files {
    namespace fs = std::filesystem;
    // демонстрация и тесты работают только со своими временными файлами
    class DemoFolder {
    public:
        const fs::path path =
            fs::temp_directory_path() /
            ("shop-lab5-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        DemoFolder() {
            if (!fs::create_directory(path))
                throw std::runtime_error("Не удалось создать временную папку");
        }
        ~DemoFolder() {
            std::error_code ignored;
            for (const char* file : {"shop1.sav", "mid.sav", "promo.sav", "again.sav"})
                fs::remove(path / file, ignored);
            fs::remove(path, ignored);
        }
    };

    inline void damage(const fs::path& path) {
        std::fstream file(path, std::ios::in | std::ios::out | std::ios::binary);
        file.exceptions(std::ios::badbit | std::ios::failbit);
        file.seekp(-1, std::ios::end);
        file.put('!');
        file.close();
    }

} // namespace lab5_files
