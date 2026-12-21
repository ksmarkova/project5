#include "lab5.hpp"
#include "shop_commands.hpp"
#include "lab5_files.hpp"
#include <filesystem>

namespace fs = std::filesystem;
namespace {
    using lab5_files::damage;
    using lab5_files::DemoFolder;
    void check(bool passed, const char* message) {
        if (!passed)
            throw std::runtime_error(message);
    }

    std::string read(const fs::path& path) {
        std::ifstream file(path, std::ios::binary);
        check(file.is_open(), "Не удалось открыть тестовый снимок");
        return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    }
} // namespace

// проверяем восстановление и отказ при повреждении снимка
void testLab5() {
    check(FileValidator::checksum("123456789") == 0xcbf43926u, "Неверный CRC32");
    DemoFolder folder;
    const auto source = folder.path / "shop1.sav";
    const auto copy = folder.path / "again.sav";
    ShopFacade original;
    original.setLogger("null");
    original.activatePromotion("discount", 15);
    const auto pending = original.createOrder("Иван", Region::Spb, "courier", {{1, 2}}, "");
    const auto refunded = original.createOrder("Анна", Region::Spb, "pickup", {{2, 1}}, "cashback5");
    original.pay(refunded);
    original.cancel(refunded);
    const auto paid = original.createOrder("Анна", Region::Spb, "pickup", {{2, 1}}, "cashback5");
    original.pay(paid);
    original.setDeliveryEnabled("courier", false);
    original.saveShop(source.u8string());

    ShopFacade loaded(false);
    loaded.setLogger("null");
    loaded.loadShop(source.u8string());
    check(loaded.showProducts("main") == original.showProducts("main") &&
              loaded.showProducts("reserve") == original.showProducts("reserve"),
          "Не восстановились оба склада");
    check(loaded.showStats() == original.showStats(), "Не восстановились скидка или статистика");
    check(loaded.order(paid).paidAmount() == original.order(paid).paidAmount(), "Потеряна оплата");
    check(loaded.order(refunded).status() == Status::Cancelled && loaded.available(1) == 1,
          "Потеряны статус или резерв");
    check(!loaded.order(pending).delivery()->available(loaded.order(pending)), "Потеряна настройка доставки");
    loaded.saveShop(copy.u8string());
    const auto expected = read(copy);
    check(read(source) == expected, "Снимок изменился после загрузки и повторного сохранения");
    damage(source);
    bool rejected = false;
    try {
        loaded.loadShop(source.u8string());
    } catch (const std::runtime_error& error) {
        rejected = std::string(error.what()).find("CRC32") != std::string::npos;
    }
    loaded.saveShop(copy.u8string());
    check(rejected && read(copy) == expected, "Ошибочная загрузка изменила магазин");

    // тот же заказ обслуживается после загрузки и обновляет учёт через подписку
    loaded.setDeliveryEnabled("courier", true);
    check(loaded.pay(pending), "Заказ невозможно оплатить после загрузки");
    loaded.ship(pending);
    loaded.deliver(pending);
    check(loaded.available(1) == 1, "Неверное списание после загрузки");
    const auto next = loaded.createOrder("Иван", Region::Spb, "pickup", {{1, 1}}, "");
    check(next == "O1004" && loaded.order(next).calculate().discount.kopecks() > 0,
          "Потерян следующий ID или активная скидка");
    std::cout << "Проверки ЛР5 пройдены\n";
}
