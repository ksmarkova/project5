#include "shop_storage.hpp"
#include <charconv>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <locale>
#include <stdexcept>
#include <utility>

namespace fs = std::filesystem;
namespace {
    constexpr char signature[] = "SHOP_SAVE_V1";
    constexpr char version[] = "1";
} // namespace

ShopMemento::ShopMemento(std::string body) : body_(std::move(body)) {}

// crc32 iso-hdlc считается по точным байтам json
std::uint32_t FileValidator::checksum(const std::string& body) noexcept {
    std::uint32_t crc = 0xffffffffu;
    for (char value : body) {
        crc ^= static_cast<unsigned char>(value);
        for (int bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ ((crc & 1u) ? 0xedb88320u : 0u);
    }
    return ~crc;
}

void ShopSaver::save(const ShopMemento& snapshot, const std::string& filename) {
    if (filename.empty())
        throw std::invalid_argument("Укажите имя файла");
    const auto target = fs::u8path(filename);
    const auto folder =
        target.parent_path() /
        (".shop-save-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    if (!fs::create_directory(folder))
        throw std::runtime_error("Не удалось подготовить запись");
    const auto pending = folder / "snapshot";
    try {
        std::ofstream out(pending, std::ios::binary);
        out.exceptions(std::ios::badbit | std::ios::failbit);
        out.imbue(std::locale::classic());
        out << signature << '\n'
            << version << '\n'
            << std::hex << std::setw(8) << std::setfill('0') << FileValidator::checksum(snapshot.body_)
            << '\n'
            << snapshot.body_;
        out.close();
        // заменяем прежний снимок только после успешного закрытия потока
        fs::rename(pending, target);
    } catch (...) {
        std::error_code ignored;
        fs::remove(pending, ignored);
        fs::remove(folder, ignored);
        throw;
    }
    std::error_code ignored;
    fs::remove(folder, ignored);
}

// сверяем заголовок и crc32 до передачи снимка фасаду
ShopMemento ShopLoader::load(const std::string& filename) {
    // поток закрывается автоматически, даже если проверка прервётся с ошибкой
    std::ifstream in(fs::u8path(filename), std::ios::binary);
    if (!in)
        throw std::runtime_error("Не удалось открыть снимок");
    std::string line;
    if (!std::getline(in, line) || line != signature)
        throw std::runtime_error("Неверная сигнатура снимка");
    if (!std::getline(in, line) || line != version)
        throw std::runtime_error("Неизвестная версия снимка");
    if (!std::getline(in, line) || line.size() != 8)
        throw std::runtime_error("Неверный заголовок CRC32");
    std::uint32_t expected = 0;
    const auto end = line.data() + line.size();
    const auto parsed = std::from_chars(line.data(), end, expected, 16);
    if (parsed.ec != std::errc{} || parsed.ptr != end)
        throw std::runtime_error("Неверный заголовок CRC32");

    // считаем crc32 по байтам тела, прочитанным из файла
    std::string body;
    char buffer[8192];
    while (in.read(buffer, sizeof buffer))
        body.append(buffer, sizeof buffer);
    body.append(buffer, static_cast<std::size_t>(in.gcount()));
    if (in.bad() || !in.eof())
        throw std::runtime_error("Ошибка чтения снимка");
    if (FileValidator::checksum(body) != expected)
        throw std::runtime_error("Ошибка контрольной суммы CRC32");
    return ShopMemento(std::move(body));
}
