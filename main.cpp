#include "shop_commands.hpp"
#include "tests.hpp"
#include "lab5.hpp"

#include "lab5_files.hpp"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace {
    using lab5_files::damage;
    using lab5_files::DemoFolder;

    // лр1 — фабрики, обход, копирование и перемещение склада
    void demonstrateLab1() {
        std::cout << "\nЛР1. Товары и склад\n";
        std::cout << "\n1. Создание товаров и обход склада\n";
        Warehouse stock(10, "Основной");
        SmartphoneFactory phones;
        MilkFactory food;
        stock.addProduct(phones.createProduct(1, "Смартфон", Price::rubles(1000), 3, Weight::kg(0.2)));
        stock.addProduct(food.createProduct(2, "Молоко", Price::rubles(100), 5, Weight::kg(1)));
        for (const auto& product : stock)
            std::cout << product << '\n';
        std::cout << "\n2. Независимость копии склада\n";
        Warehouse copy = stock;
        copy.changeStock(1, 2);
        std::cout << "Независимая копия. Остатки " << stock.available(1) << " и " << copy.available(1)
                  << '\n';
        std::cout << "\n3. Перемещение склада\n";
        Warehouse moved = std::move(copy);
        std::cout << "Товаров после перемещения склада: " << moved.size() << '\n'
                  << "\n4. Поиск по категории и цене\nПоиск по категории: "
                  << stock.findByCategory("electronics").size() << '\n'
                  << "Поиск по цене: " << stock.findByPrice(Price::rubles(100)).size() << '\n';
        std::cout << "\n5. Перенос товара и удаление\n";
        Warehouse reserve(4, "Резервный");
        stock.moveTo(1, reserve);
        stock.removeByIndex(0);
        std::cout << "После переноса и удаления: " << stock.size() << " на основном, " << reserve.size()
                  << " на резервном\n";
    }

    class DemoOrderObserver final : public IOrderObserver {
    public:
        void onOrderStatusChanged(const OrderEvent& event) override {
            std::cout << "Наблюдатель: " << event.id << " — " << statusName(event.newStatus) << '\n';
        }
    };

    // лр2 — стратегии доставки и скидок, наблюдатель и возврат
    void demonstrateLab2() {
        std::cout << "\nЛР2. Заказы, доставка и акции\n";
        std::cout << "\n1. Три способа доставки и ограничения\n";
        BookProduct book(1, "Книга по C++", Price::rubles(1200), Quantity(4), Weight::kg(0.5));
        auto courier = std::make_shared<DeliveryProxy>(
            std::make_shared<CourierDelivery>(),
            [](const std::string& message) { std::cout << "Прокси доставки: " << message << '\n'; });
        PickupDelivery pickup;
        PostalDelivery postal;
        Order postalOrder("Учебный", "Иван", Region::Other);
        postalOrder.addItem(book, 1);
        Order wrongRegion("Другой регион", "Иван", Region::Other);
        wrongRegion.addItem(book, 1);
        std::cout << "Сроки: курьер " << courier->getEstimatedTime() << ", самовывоз "
                  << pickup.getEstimatedTime() << ", почта " << postal.getEstimatedTime() << '\n'
                  << "Почтовый тариф: " << postal.cost(postalOrder).str() << '\n'
                  << "Курьер вне региона: " << (courier->available(wrongRegion) ? "доступен" : "отказ")
                  << '\n';

        std::cout << "\n2. Стратегии акций и кеширование тарифа\n";
        Warehouse catalog;
        catalog.addProduct(book.clone());
        OrderManager manager(catalog);
        auto& order = manager.create("Иван", Region::Spb);
        DemoOrderObserver observer;
        order.subscribe(observer);
        order.addItem(book, 1);
        order.setDelivery(courier);
        order.addPromotion(std::make_shared<PercentageDiscount>(1000));
        order.addPromotion(std::make_shared<CashbackPromotion>(500));
        order.addPromotion(std::make_shared<FreeDeliveryPromotion>());
        order.addPromotion(std::make_shared<GiftPromotion>("Закладка"));
        const auto price = order.calculate();
        (void)order.calculate();
        std::cout << "К оплате: " << price.total.str() << " | кешбэк " << price.cashback.str()
                  << " | подарок " << price.gifts.at(0) << '\n';
        std::cout << "\n3. Оплата, уведомление и возврат\n";
        manager.pay(order.id());
        catalog.setPrice(1, Price::rubles(2000));
        std::cout << "Сумма после изменения цены в каталоге: " << order.paidAmount().str() << '\n';
        manager.cancel(order.id());
        order.unsubscribe(observer);
        std::cout << "Возвраты: " << manager.statistics().refunds.str() << '\n';
    }

    // лр3 — команды проходят через фасад, посредник согласует склад и заказ
    void demonstrateLab3(const Handler& chain) {
        std::cout << "\nЛР3. Команды магазина и складской резерв\n";
        ShopFacade shop(false);
        shop.setLogger("null");
        // показываем, как команды меняют состояние магазина по шагам
        const auto run = [&](const char* command) {
            std::cout << "> " << command << '\n';
            shop.processInput(command, chain);
        };

        std::cout << "\n1. Создание заказа и резерв\n";
        run("add smartphone 1 Смартфон 1000 3 0.2");
        run("create Иван spb pickup 1:2");
        run("show products");

        std::cout << "\n2. Отказ при попытке заказать больше доступного остатка\n";
        try {
            run("create Анна spb pickup 1:2");
        } catch (const std::exception& error) {
            std::cout << "Ожидаемая ошибка: " << error.what() << '\n';
        }
        run("show products");

        std::cout << "\n3. Оплата, отправка и остаток после списания\n";
        run("pay O1001");
        run("ship O1001");
        run("deliver O1001");
        run("show orders");
        run("show products");
        run("show statistics");
    }

    // лр4 — переключаем формат и получателя записей через прокси
    void demonstrateLab4(const Handler& chain) {
        std::cout << "\nЛР4. Журнал магазина\n";
        DemoFolder folder;
        ShopFacade shop(false);
        shop.processInput("set_logger console", chain);
        shop.processInput("set_format text", chain);
        std::cout << "\n1. Текстовый журнал в консоли\n";
        shop.processInput("add laptop 1 Ноутбук 1000 2 2", chain);
        std::cout << "\n2. JSON-журнал в файле\n";
        const auto file = folder.path / "shop1.sav";
        std::ostringstream command;
        command << "set_logger file " << std::quoted(file.u8string());
        shop.processInput("set_format json", chain);
        shop.processInput(command.str(), chain);
        shop.processInput("price 1 900", chain);
        shop.processInput("set_logger console", chain);
        std::ifstream log(file, std::ios::binary);
        std::string line;
        while (std::getline(log, line))
            std::cout << line << '\n';

        shop.processInput("set_format text", chain);
        std::cout << "\n3. Ошибка и отключение журнала\n";
        try {
            shop.processInput("ship O9999", chain);
        } catch (const std::exception& error) {
            std::cout << "Ожидаемая ошибка: " << error.what() << '\n';
        }
        shop.processInput("set_logger null", chain);
        shop.processInput("stock 1 1", chain);
        shop.processInput("set_logger console", chain);
        std::cout << "\n4. Один склад в CSV и текстовом формате\n";
        shop.processInput("set_format csv", chain);
        shop.processInput("show warehouse", chain);
        shop.processInput("set_format text", chain);
        shop.processInput("show warehouse", chain);
    }

    // показываем пять сценариев лр5 на отдельном магазине
    void demonstrateLab5(const Handler& chain) {
        DemoFolder folder;
        ShopFacade shop(false);
        shop.setLogger("null");
        auto command = [&](const std::string& line) { shop.processInput(line, chain); };
        auto fileCommand = [&](const char* verb, const char* name) {
            std::ostringstream line;
            line << verb << ' ' << std::quoted((folder.path / name).u8string());
            command(line.str());
        };

        std::cout << "\nЛР5. Демонстрация снимков магазина\n1. Сохранение\n";
        command("add smartphone 1 \"iPhone 15\" 100000 5 0.2");
        command("create Иван spb courier 1:1");
        fileCommand("save", "shop1.sav");

        std::cout << "\n2. Восстановление каталога и заказов\n";
        command("cancel O1001");
        fileCommand("load", "shop1.sav");
        command("show products");
        command("show orders");

        std::cout << "\n3. Проверка повреждённого файла\n";
        damage(folder.path / "shop1.sav");
        try {
            fileCommand("load", "shop1.sav");
            throw std::logic_error("Повреждённый файл принят");
        } catch (const std::runtime_error& error) {
            std::cout << "Загрузка отменена: " << error.what() << '\n';
        }
        command("show orders");

        std::cout << "\n4. Возврат цены без перезапуска\n";
        fileCommand("save", "mid.sav");
        command("price 1 90000");
        fileCommand("load", "mid.sav");
        command("show products");

        std::cout << "\n5. Восстановление активной скидки\n";
        command("activate discount 10");
        fileCommand("save", "promo.sav");
        command("activate discount 20");
        fileCommand("load", "promo.sav");
        command("show statistics");
    }

} // namespace

int main(int argc, char** argv) {
#ifdef _WIN32
    // строки программы и консоль используют одну кодировку
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
#endif
    try {
        if (argc > 1 && std::string(argv[1]) == "--test") {
            runTests();
            return 0;
        }
        if (argc > 1 && std::string(argv[1]) == "--test-lab5") {
            testLab5();
            return 0;
        }
        ShopFacade shop;
        auto chain = std::make_unique<ProductHandler>();
        auto& orders = chain->setNext(std::make_unique<OrderHandler>());
        orders.setNext(std::make_unique<InfoHandler>()).setNext(std::make_unique<SnapshotHandler>());
        std::cout << "Магазин и склад — лабораторная работа №5 (C++17). Введите help.\n";
        demonstrateLab1();
        demonstrateLab2();
        demonstrateLab3(*chain);
        demonstrateLab4(*chain);
        demonstrateLab5(*chain);
        std::cout << shop.showProducts("main");
        std::string line;
        while (std::cout << "> " && std::getline(std::cin, line)) {
            if (line == "exit" || line == "quit")
                break;
            if (line.empty())
                continue;
            try {
                shop.processInput(line, *chain);
            } catch (const std::exception& e) {
                std::cout << "Ошибка: " << e.what() << '\n';
            }
        }
        std::cout << "Работа завершена.\n";
    } catch (const std::exception& e) {
        std::cerr << "Критическая ошибка: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
