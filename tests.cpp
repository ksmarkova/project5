#include "shop_commands.hpp"
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <sstream>
#include <type_traits>

void require(bool ok, const std::string& msg) {
    if (!ok)
        throw std::runtime_error("Тест не пройден: " + msg);
    std::cout << "[OK] " << msg << '\n';
}

void runLoggingTests() {
    std::cout << "Проверка подсистемы логирования ЛР4\n";
    const LogEvent sample{"2026-12-14T12:00:00", "INFO", "USER",
                          std::string("quote \" ; newline\nnext\\path\t") + char(1)};
    const std::string json = JsonFormatter().format(sample);
    require(json.find("\\\"") != std::string::npos && json.find("\\n") != std::string::npos &&
                json.find("\\\\") != std::string::npos && json.find("\\u0001") != std::string::npos &&
                json.find('\n') == std::string::npos && json.find(char(1)) == std::string::npos,
            "JSON-сериализатор экранирует кавычки, слеши и управляющие символы");
    const std::string csv = CsvFormatter().format(sample);
    require(csv.find("2026-12-14 12:00:00;INFO;USER;") == 0 &&
                csv.find("newline next") != std::string::npos &&
                csv.find("quote \"\"") != std::string::npos && csv.find('\n') == std::string::npos,
            "CSV использует точку с запятой, экранирует кавычки и сохраняет одну строку");
    const std::string text = TextFormatter().format(sample);
    require(text.find("[INFO] [USER]") != std::string::npos && text.find('\n') == std::string::npos,
            "текстовый формат содержит уровень/источник и сохраняет одну запись в строке");
    static_assert(!std::is_copy_constructible<FileLogger>::value,
                  "FileLogger не должен копировать владельца открытого файла");
    static_assert(!std::is_move_constructible<FileLogger>::value,
                  "FileLogger не должен перемещать владельца открытого файла");

    const LogEvent consoleEvent{"2026-12-14T12:00:01", "INFO", "USER", "console record"};
    std::ostringstream consoleOutput;
    std::streambuf* previousConsole = std::cout.rdbuf(consoleOutput.rdbuf());
    {
        LoggingProxy consoleProxy;
        consoleProxy.log(consoleEvent);
    }
    std::cout.rdbuf(previousConsole);
    require(consoleOutput.str() == TextFormatter().format(consoleEvent) + "\n",
            "ConsoleLogger получает от LoggingProxy уже отформатированную строку");

    const std::string fileName = "lab4_logging_test.log";
    std::remove(fileName.c_str());
    std::string contents;
    bool oldFileClosedAfterSwitch = false;
    {
        LoggingProxy proxy;
        proxy.setLogger(std::make_unique<FileLogger>(fileName));
        proxy.setFormatterFromString("json");
        proxy.log(LogEvent::create("INFO", "USER", "first record"));
        proxy.setFormatterFromString("csv");
        proxy.log(LogEvent::create("WARNING", "WAREHOUSE", "second; record\nnext line"));
        proxy.setLogger(std::make_unique<NullLogger>());
        proxy.log(LogEvent::create("INFO", "USER", "must not be written"));
        std::ifstream input(fileName);
        contents.assign(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
        input.close();
        oldFileClosedAfterSwitch = std::remove(fileName.c_str()) == 0;
    }
    const auto lineCount = static_cast<std::size_t>(std::count(contents.begin(), contents.end(), '\n'));
    require(contents.find("\"source\":\"USER\"") != std::string::npos &&
                contents.find("WAREHOUSE") != std::string::npos && lineCount == 2,
            "файл принимает JSON/CSV, а NullLogger не создаёт запись");
    require(oldFileClosedAfterSwitch, "замена FileLogger на NullLogger закрывает прежний файл немедленно");

    bool openError = false;
    try {
        FileLogger invalid("/");
    } catch (const std::exception&) {
        openError = true;
    }
    require(openError, "FileLogger сообщает об ошибке открытия файла");
    std::ifstream fullDevice("/dev/full");
    if (fullDevice.good()) {
        bool writeError = false;
        try {
            FileLogger full("/dev/full");
            full.write("test write failure");
        } catch (const std::exception&) {
            writeError = true;
        }
        require(writeError, "FileLogger сообщает об ошибке записи и сброса буфера");
        auto failingLogger = std::make_shared<LoggingProxy>(std::make_unique<FileLogger>("/dev/full"),
                                                            std::make_unique<TextFormatter>());
        Warehouse safeWarehouse(4, "FailureTest");
        safeWarehouse.setLogger(failingLogger);
        safeWarehouse.addProduct(
            std::make_unique<Smartphone>(1, "SafeWrite", Price::rubles(1), Quantity(1), Weight::kg(0.1)));
        require(safeWarehouse.findById(1) != nullptr,
                "сбой записи в журнал не отменяет успешно выполненную операцию склада");
        ShopFacade safeCommandShop(false);
        safeCommandShop.setLogger("file", "/dev/full");
        auto safeCommandChain = std::make_unique<ProductHandler>();
        auto& safeOrders = safeCommandChain->setNext(std::make_unique<OrderHandler>());
        safeOrders.setNext(std::make_unique<InfoHandler>());
        safeCommandShop.processInput("add smartphone 92 ProcessSafe 100 1 0.1 main", *safeCommandChain);
        require(safeCommandShop.showProducts("main").find("ProcessSafe") != std::string::npos,
                "сбой записи USER не блокирует выполнение пользовательской команды");
    }

    const std::string integrationFile = "lab4_integration_test.jsonl";
    std::remove(integrationFile.c_str());
    ShopFacade shop(false);
    auto chain = std::make_unique<ProductHandler>();
    auto& orderHandler = chain->setNext(std::make_unique<OrderHandler>());
    orderHandler.setNext(std::make_unique<InfoHandler>());
    shop.setLogger("file", integrationFile);
    shop.setFormat("json");
    shop.processInput("add smartphone 77 TestPhone 1000 2 0.2 main", *chain);
    shop.processInput("price 77 900 main", *chain);
    shop.processInput("create test spb pickup 77:1 none", *chain);
    bool rejectedShip = false;
    try {
        shop.processInput("ship O1001", *chain);
    } catch (const std::exception&) {
        rejectedShip = true;
    }
    require(rejectedShip, "ошибка предметной операции передаётся в ErrorHandler");
    shop.processInput("pay O1001", *chain);
    shop.processInput("ship O1001", *chain);
    shop.processInput("stock 77 1 main", *chain);
    shop.processInput("move 77 main reserve", *chain);
    shop.processInput("remove 77 reserve", *chain);
    shop.processInput("set_format csv", *chain);
    shop.processInput("show warehouse main", *chain);
    shop.processInput("set_logger null", *chain);
    shop.processInput("show warehouse main", *chain);
    std::ifstream integrationInput(integrationFile);
    const std::string integration((std::istreambuf_iterator<char>(integrationInput)),
                                  std::istreambuf_iterator<char>());
    integrationInput.close();
    require(integration.find("\"source\":\"USER\"") != std::string::npos &&
                integration.find("\"source\":\"DELIVERY_PROXY\"") != std::string::npos &&
                integration.find("\"source\":\"WAREHOUSE\"") != std::string::npos &&
                integration.find("\"source\":\"PRICE\"") != std::string::npos &&
                integration.find("\"source\":\"ORDER\"") != std::string::npos &&
                integration.find("\"source\":\"ERROR\"") != std::string::npos,
            "ShopFacade, Warehouse и OrderManager логируют события своих категорий");
    require(integration.find("received Product{id=77") != std::string::npos &&
                integration.find("snapshot: Warehouse{Main") != std::string::npos,
            "оператор вывода Product и Warehouse используется при логировании");
    require(integration.find("price change: TestPhone old=1000.00 new=900.00 (user: admin)") !=
                std::string::npos,
            "изменение цены сохраняет старое и новое значения и имя пользователя");
    require(integration.find("created Заказ O1001") != std::string::npos &&
                integration.find("TestPhone") != std::string::npos &&
                integration.find("status changed from ожидает оплаты to оплачен") != std::string::npos &&
                integration.find("status changed from оплачен to отправлен") != std::string::npos,
            "создание заказа и смена его статусов логируются с составом заказа");
    require(integration.find("stock changed by 1") != std::string::npos &&
                integration.find("shipped 1 units") != std::string::npos &&
                integration.find("write-off") != std::string::npos,
            "изменение остатка, отгрузка и списание товара регистрируются складом");
    const std::string movement = "warehouse movement: TestPhone moved from Main to Secondary";
    const auto movementStart = integration.find(movement);
    require(movementStart != std::string::npos &&
                integration.find(movement, movementStart + movement.size()) == std::string::npos,
            "перемещение товара создаёт ровно одну запись, без повторного логирования вложенных вызовов");
    std::remove(integrationFile.c_str());

    const std::string actorFile = "lab4_actor_test.log";
    std::remove(actorFile.c_str());
    ShopFacade actorShop(false);
    actorShop.setLogger("file", actorFile);
    actorShop.setFormat("json");
    actorShop.processInput("add smartphone 88 ActorPhone 100 8 0.1 main", *chain);
    actorShop.processInput("price 88 90 main alice", *chain);
    std::ifstream actorInput(actorFile);
    const std::string actorLog((std::istreambuf_iterator<char>(actorInput)),
                               std::istreambuf_iterator<char>());
    actorInput.close();
    require(actorLog.find("user: alice") != std::string::npos,
            "команда price поддерживает явное имя пользователя");
    std::remove(actorFile.c_str());

    const std::string errorFile = "lab4_error_categories_test.jsonl";
    std::remove(errorFile.c_str());
    ShopFacade errorShop(false);
    errorShop.setLogger("file", errorFile);
    errorShop.setFormat("json");
    errorShop.processInput("add bread 93 ErrorBread 10 10 0.1 main", *chain);
    for (int i = 0; i < 5; ++i)
        errorShop.processInput("create limit-user spb pickup 93:1 none", *chain);
    bool limitError = false;
    try {
        errorShop.processInput("create limit-user spb pickup 93:1 none", *chain);
    } catch (const std::exception&) {
        limitError = true;
    }
    bool stockError = false;
    try {
        errorShop.processInput("create stock-user spb pickup 93:99 none", *chain);
    } catch (const std::exception&) {
        stockError = true;
    }
    bool deliveryError = false;
    try {
        errorShop.processInput("create region-user other pickup 93:1 none", *chain);
    } catch (const std::exception&) {
        deliveryError = true;
    }
    std::ifstream errorInput(errorFile);
    const std::string errorLog((std::istreambuf_iterator<char>(errorInput)),
                               std::istreambuf_iterator<char>());
    errorInput.close();
    require(limitError && stockError && deliveryError &&
                errorLog.find("Превышен лимит активных заказов клиента") != std::string::npos &&
                errorLog.find("Недостаточный остаток или отсутствует товар ID 93") != std::string::npos &&
                errorLog.find("Доставка") != std::string::npos,
            "ошибки лимита заказов, недостатка товара и недоступной доставки записываются в журнал");
    std::remove(errorFile.c_str());

    std::ostringstream quietOutput;
    bool quietOrderPaid = false;
    std::streambuf* previousOutput = std::cout.rdbuf(quietOutput.rdbuf());
    {
        ShopFacade quietShop(false);
        quietShop.setLogger("null");
        quietShop.addProduct("smartphone", 89, "QuietPhone", Price::rubles(100), 2, Weight::kg(0.1), "main");
        const std::string quietOrder =
            quietShop.createOrder("quiet", Region::Spb, "pickup", {{89, 1}}, "none");
        quietShop.pay(quietOrder);
        quietShop.setDeliveryEnabled("pickup", false);
        quietShop.setDeliveryEnabled("pickup", true);
        quietOrderPaid = quietShop.order(quietOrder).status() == Status::Paid;
    }
    std::cout.rdbuf(previousOutput);
    require(quietOrderPaid, "операции магазина продолжаются при включённом NullLogger");
    require(quietOutput.str().find("[DeliveryProxy]") == std::string::npos,
            "DeliveryProxy использует LoggingProxy и не обходит NullLogger выводом в консоль");

    ShopFacade limitShop(false);
    limitShop.setLogger("null");
    limitShop.addProduct("bread", 90, "Bread", Price::rubles(10), 10, Weight::kg(0.1), "main");
    std::vector<std::string> activeOrders;
    for (int i = 0; i < 5; ++i)
        activeOrders.push_back(
            limitShop.createOrder("same-client", Region::Spb, "pickup", {{90, 1}}, "none"));
    bool limitRejected = false;
    try {
        (void)limitShop.createOrder("same-client", Region::Spb, "pickup", {{90, 1}}, "none");
    } catch (const std::exception&) {
        limitRejected = true;
    }
    require(limitRejected, "сохраняется ограничение в пять активных заказов на клиента");
}

void runTests() {
    runLoggingTests();
    std::cout << "Проверка лабораторных работ №3–4\n";
    ShopFacade f(false);
    f.setLogger("null");
    f.addProduct("smartphone", 1, "Смартфон", Price::rubles(1000), 3, Weight::kg(0.2), "main");
    f.addProduct("milk", 2, "Молоко", Price::rubles(100), 1, Weight::kg(1), "main");
    f.addProduct("bread", 3, "Хлеб", Price::rubles(50), 2, Weight::kg(0.5), "main");
    auto a = f.createOrder("client", Region::Spb, "courier", {{1, 2}}, "discount10");
    require(f.available(1) == 1, "создание заказа резервирует товар");
    bool shortage = false;
    try {
        f.createOrder("other", Region::Spb, "pickup", {{1, 1}, {2, 2}}, "none");
    } catch (const std::exception&) {
        shortage = true;
    }
    require(shortage && f.available(1) == 1 && f.available(2) == 1,
            "ошибка во второй строке не оставляет частичный резерв");
    Price expected = f.order(a).calculate().total;
    f.setPrice(1, Price::rubles(9000), "main");
    require(f.pay(a) && !f.pay(a), "повторная оплата не проводится");
    require(f.paid(a) == expected && f.stats().gross == expected,
            "снимок цены и оплаченная сумма не зависят от каталога");
    f.ship(a);
    require(f.available(1) == 1, "отправка списывает резерв из физического остатка");
    auto b = f.createOrder("client2", Region::Spb, "pickup", {{3, 1}}, "none");
    require(f.available(3) == 1, "второй заказ резервирует позицию");
    require(f.cancel(b) && !f.cancel(b) && f.available(3) == 2, "отмена освобождает резерв ровно один раз");
    auto d = f.createOrder("client4", Region::Spb, "pickup", {{3, 1}}, "none");
    f.pay(d);
    Price refund = f.paid(d);
    require(f.cancel(d) && !f.cancel(d) && f.stats().refunds == refund && f.available(3) == 2,
            "оплаченная отмена возвращает сумму и резерв один раз");
    auto c = f.createOrder("client3", Region::Spb, "courier", {{2, 1}}, "none");
    f.pay(c);
    f.setDeliveryEnabled("courier", false);
    bool denied = false;
    try {
        f.ship(c);
    } catch (const std::exception&) {
        denied = true;
    }
    require(denied && f.order(c).status() == Status::Paid && f.available(2) == 0,
            "недоступная доставка не отправляет заказ и не теряет резерв");
    f.setDeliveryEnabled("courier", true);
    f.ship(c);
    require(f.available(2) == 0, "после восстановления доставки отправка проходит");
    Warehouse copy(4);
    copy.addProduct(std::make_unique<Smartphone>(10, "Копия", Price::rubles(1), Quantity(3), Weight::kg(.1)));
    Warehouse copy2 = copy;
    copy2.changeStock(10, -1);
    require(copy.findById(10)->stock().value() == 3 && copy2.findById(10)->stock().value() == 2,
            "склад копируется независимо, фабричная иерархия сохранена");
    std::cout << "Все проверки успешно завершены.\n";
}
