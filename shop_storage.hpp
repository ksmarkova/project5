#pragma once
#include <cstdint>
#include <string>

class ShopFacade;

// снимок владеет данными и передаётся по значению
class ShopMemento {
    std::string body_;
    explicit ShopMemento(std::string body);
    friend class ShopFacade;
    friend class ShopSaver;
    friend class ShopLoader;
};

class FileValidator {
public:
    static std::uint32_t checksum(const std::string& body) noexcept;
};

class ShopSaver {
public:
    static void save(const ShopMemento& snapshot, const std::string& filename);
};

class ShopLoader {
public:
    static ShopMemento load(const std::string& filename);
};
