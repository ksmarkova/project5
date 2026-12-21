#pragma once
#include "shop_facade.hpp"

// Команды — отдельные объекты. Они только вызывают фасад, торговой логики в парсере нет.
// команда хранит уже разобранные аргументы и выполняет одно действие через фасад
class ICommand {
public:
    virtual ~ICommand() = default;
    virtual void execute(ShopFacade&) const = 0;
};
class AddCommand final : public ICommand {
    std::string type_, name_, wh_;
    int id_, qty_;
    Price price_;
    Weight weight_;

public:
    AddCommand(std::string t, int i, std::string n, Price p, int q, Weight w, std::string h)
        : type_(t), name_(n), wh_(h), id_(i), qty_(q), price_(p), weight_(w) {}
    void execute(ShopFacade& f) const override {
        f.addProduct(type_, id_, name_, price_, qty_, weight_, wh_);
        std::cout << "Товар добавлен, ID " << id_ << '\n';
    }
};
class PriceCommand final : public ICommand {
    int id_;
    Price p_;
    std::string wh_, user_;

public:
    PriceCommand(int i, Price p, std::string w, std::string user)
        : id_(i), p_(p), wh_(std::move(w)), user_(std::move(user)) {}
    void execute(ShopFacade& f) const override {
        f.setPrice(id_, p_, wh_, user_);
        std::cout << "Цена изменена\n";
    }
};
class StockCommand final : public ICommand {
    int id_, delta_;
    std::string wh_;

public:
    StockCommand(int i, int d, std::string w) : id_(i), delta_(d), wh_(w) {}
    void execute(ShopFacade& f) const override {
        f.changeStock(id_, delta_, wh_);
        std::cout << "Остаток изменён\n";
    }
};
class RemoveCommand final : public ICommand {
    int id_;
    std::string wh_;

public:
    RemoveCommand(int i, std::string w) : id_(i), wh_(w) {}
    void execute(ShopFacade& f) const override {
        f.remove(id_, wh_);
        std::cout << "Товар удалён\n";
    }
};
class MoveCommand final : public ICommand {
    int id_;
    std::string from_, to_;

public:
    MoveCommand(int i, std::string a, std::string b) : id_(i), from_(a), to_(b) {}
    void execute(ShopFacade& f) const override {
        f.move(id_, from_, to_);
        std::cout << "Товар перемещён\n";
    }
};
class CreateOrderCommand final : public ICommand {
    std::string customer_, delivery_, promo_;
    Region region_;
    std::vector<std::pair<int, int>> rows_;

public:
    CreateOrderCommand(std::string c, Region r, std::string d, std::vector<std::pair<int, int>> v,
                       std::string p)
        : customer_(c), delivery_(d), promo_(p), region_(r), rows_(std::move(v)) {}
    void execute(ShopFacade& f) const override {
        auto id = f.createOrder(customer_, region_, delivery_, rows_, promo_);
        std::cout << "Создан заказ " << id << ". Оплата и отправка выполняются отдельно.\n"
                  << f.showOrder(id);
    }
};
class PayCommand final : public ICommand {
    std::string orderId_;

public:
    explicit PayCommand(std::string orderId) : orderId_(std::move(orderId)) {}

    void execute(ShopFacade& shop) const override {
        shop.pay(orderId_);
        std::cout << "Оплата обработана" << '\n';
    }
};

class ShipCommand final : public ICommand {
    std::string orderId_;

public:
    explicit ShipCommand(std::string orderId) : orderId_(std::move(orderId)) {}

    void execute(ShopFacade& shop) const override {
        shop.ship(orderId_);
        std::cout << "Заказ отправлен" << '\n';
    }
};

class CancelCommand final : public ICommand {
    std::string orderId_;

public:
    explicit CancelCommand(std::string orderId) : orderId_(std::move(orderId)) {}

    void execute(ShopFacade& shop) const override {
        shop.cancel(orderId_);
        std::cout << "Заказ отменён или уже был отменён" << '\n';
    }
};

class DeliverCommand final : public ICommand {
    std::string orderId_;

public:
    explicit DeliverCommand(std::string orderId) : orderId_(std::move(orderId)) {}

    void execute(ShopFacade& shop) const override {
        shop.deliver(orderId_);
        std::cout << "Доставка подтверждена" << '\n';
    }
};

class ShowCommand final : public ICommand {
    std::string what_, arg_;

public:
    ShowCommand(std::string w, std::string a = "") : what_(w), arg_(a) {}
    void execute(ShopFacade& f) const override {
        if (what_ == "products")
            std::cout << f.showProducts(arg_.empty() ? "main" : arg_);
        else if (what_ == "warehouse")
            std::cout << f.showWarehouse(arg_.empty() ? "main" : arg_);
        else if (what_ == "orders")
            std::cout << f.showOrders();
        else if (what_ == "order")
            std::cout << f.showOrder(arg_);
        else if (what_ == "statistics")
            std::cout << f.showStats();
        else
            std::cout << f.settings();
    }
};
class DeliveryToggleCommand final : public ICommand {
    std::string name_;
    bool on_;

public:
    DeliveryToggleCommand(std::string n, bool on) : name_(n), on_(on) {}
    void execute(ShopFacade& f) const override {
        f.setDeliveryEnabled(name_, on_);
        std::cout << "Настройка доставки обновлена\n";
    }
};
class HelpCommand final : public ICommand {
public:
    void execute(ShopFacade&) const override {
        std::cout << R"(Команды:
  add <type> <id> "<название>" <цена-руб> <кол-во> <масса-кг> [main|reserve]
  price <id> <цена-руб> [main|reserve] [пользователь]       stock <id> <дельта> [main|reserve]
  move <id> <main|reserve> <main|reserve>    remove <id> [main|reserve]
  create "<клиент>" <spb|moscow|other> <courier|pickup|postal> <id:qty>... [discount10|cashback5|free|gift]
  pay <orderId>     ship <orderId>     deliver <orderId>     cancel <orderId>
  show products [main|reserve]    show warehouse [main|reserve]
  show order <id>    show orders   show statistics   show settings
  set_logger <console|file <имя>|null>   set_format <text|json|csv>
  save "<файл>"   load "<файл>"   activate discount <percent>
  delivery <courier|pickup|postal> <on|off>   help   exit
Типы: smartphone, laptop, tshirt, jacket, milk, bread, book. Деньги вводятся в рублях, вес — в кг.
Заказ резервирует товар; ship списывает его физически; cancel до отправки освобождает резерв.
)";
    }
};

int toInt(const std::string& s);
double toDouble(const std::string& s);
Region parseRegion(const std::string& s);
std::pair<int, int> parseRow(const std::string& s);
std::vector<std::string> tokenize(const std::string& line);

// Chain of Responsibility: товарные, заказные и информационные обработчики.
class Handler {
    std::unique_ptr<Handler> next_;

protected:
    virtual std::unique_ptr<ICommand> parse(const std::vector<std::string>&) const = 0;

public:
    virtual ~Handler() = default;
    Handler& setNext(std::unique_ptr<Handler> n) {
        next_ = std::move(n);
        return *next_;
    }
    std::unique_ptr<ICommand> handle(const std::vector<std::string>& a) const {
        auto c = parse(a);
        if (c)
            return c;
        if (next_)
            return next_->handle(a);
        throw std::runtime_error("Неизвестная команда: " + (a.empty() ? std::string() : a[0]));
    }
};
// проверяем аргументы товарных команд до вызова склада
class ProductHandler final : public Handler {
    std::unique_ptr<ICommand> parse(const std::vector<std::string>& a) const override {
        if (a.empty())
            return {};
        auto need = [&](std::size_t n) {
            if (a.size() != n)
                throw std::invalid_argument("Неверные аргументы команды " + a[0]);
        };
        if (a[0] == "add") {
            if (a.size() != 7 && a.size() != 8)
                need(7);
            return std::make_unique<AddCommand>(a[1], toInt(a[2]), a[3], Price::rubles(toDouble(a[4])),
                                                toInt(a[5]), Weight::kg(toDouble(a[6])),
                                                a.size() == 8 ? a[7] : "main");
        }
        if (a[0] == "price") {
            if (a.size() < 3 || a.size() > 5)
                need(3);
            return std::make_unique<PriceCommand>(toInt(a[1]), Price::rubles(toDouble(a[2])),
                                                  a.size() >= 4 ? a[3] : "main",
                                                  a.size() == 5 ? a[4] : "admin");
        }
        if (a[0] == "stock") {
            if (a.size() != 3 && a.size() != 4)
                need(3);
            return std::make_unique<StockCommand>(toInt(a[1]), toInt(a[2]), a.size() == 4 ? a[3] : "main");
        }
        if (a[0] == "remove") {
            if (a.size() != 2 && a.size() != 3)
                need(2);
            return std::make_unique<RemoveCommand>(toInt(a[1]), a.size() == 3 ? a[2] : "main");
        }
        if (a[0] == "move") {
            need(4);
            return std::make_unique<MoveCommand>(toInt(a[1]), a[2], a[3]);
        }
        return {};
    }
};
// разбираем клиента, регион, доставку и позиции заказа
class OrderHandler final : public Handler {
    std::unique_ptr<ICommand> parse(const std::vector<std::string>& a) const override {
        if (a.empty())
            return {};
        if (a[0] == "create") {
            if (a.size() < 5)
                throw std::invalid_argument("Формат: create client region delivery id:qty... [promo]");
            std::string promo;
            auto isPromo = [](const std::string& x) {
                return x == "discount10" || x == "cashback5" || x == "free" || x == "gift" || x == "none";
            };
            std::size_t end = a.size();
            if (isPromo(a.back()))
                promo = a[--end];
            if (end < 5)
                throw std::invalid_argument("В заказе должна быть хотя бы одна позиция id:qty");
            std::vector<std::pair<int, int>> rows;
            for (std::size_t i = 4; i < end; ++i)
                rows.push_back(parseRow(a[i]));
            return std::make_unique<CreateOrderCommand>(a[1], parseRegion(a[2]), a[3], rows, promo);
        }
        if (a[0] == "pay" || a[0] == "ship" || a[0] == "cancel" || a[0] == "deliver") {
            if (a.size() != 2)
                throw std::invalid_argument("Команда " + a[0] + " требует один ID заказа");
            if (a[0] == "pay")
                return std::make_unique<PayCommand>(a[1]);
            if (a[0] == "ship")
                return std::make_unique<ShipCommand>(a[1]);
            if (a[0] == "cancel")
                return std::make_unique<CancelCommand>(a[1]);
            return std::make_unique<DeliverCommand>(a[1]);
        }
        return {};
    }
};
class SetLoggerCommand final : public ICommand {
    std::string type_, fileName_;

public:
    SetLoggerCommand(std::string type, std::string fileName)
        : type_(std::move(type)), fileName_(std::move(fileName)) {}
    void execute(ShopFacade& facade) const override {
        facade.setLogger(type_, fileName_);
        std::cout << "Логгер переключён: " << type_ << '\n';
    }
};
class SetFormatCommand final : public ICommand {
    std::string type_;

public:
    explicit SetFormatCommand(std::string type) : type_(std::move(type)) {}
    void execute(ShopFacade& facade) const override {
        facade.setFormat(type_);
        std::cout << "Формат логирования переключён: " << type_ << '\n';
    }
};

// выбираем команды просмотра и настройки журнала
class InfoHandler final : public Handler {
    std::unique_ptr<ICommand> parse(const std::vector<std::string>& a) const override {
        if (a.empty())
            return {};
        if (a[0] == "help") {
            if (a.size() != 1)
                throw std::invalid_argument("Команда help не принимает аргументы");
            return std::make_unique<HelpCommand>();
        }
        if (a[0] == "set_logger") {
            if ((a.size() != 2 && a.size() != 3) || (a[1] == "file" && a.size() != 3) ||
                (a[1] != "file" && a.size() != 2))
                throw std::invalid_argument(
                    "Формат: set_logger console | set_logger file <имя> | set_logger null");
            if (a[1] != "console" && a[1] != "file" && a[1] != "null")
                throw std::invalid_argument("Логгер должен быть console, file или null");
            return std::make_unique<SetLoggerCommand>(a[1], a.size() == 3 ? a[2] : "shop.log");
        }
        if (a[0] == "set_format") {
            if (a.size() != 2)
                throw std::invalid_argument("Формат: set_format text|json|csv");
            if (a[1] != "text" && a[1] != "json" && a[1] != "csv")
                throw std::invalid_argument("Формат должен быть text, json или csv");
            return std::make_unique<SetFormatCommand>(a[1]);
        }
        if (a[0] == "delivery") {
            if (a.size() != 3 || (a[2] != "on" && a[2] != "off"))
                throw std::invalid_argument("Формат: delivery courier|pickup|postal on|off");
            return std::make_unique<DeliveryToggleCommand>(a[1], a[2] == "on");
        }
        if (a[0] == "show") {
            if (a.size() < 2)
                throw std::invalid_argument("Укажите, что показать");
            if (a[1] == "products" && (a.size() == 2 || a.size() == 3))
                return std::make_unique<ShowCommand>("products", a.size() == 3 ? a[2] : "main");
            if (a[1] == "warehouse" && (a.size() == 2 || a.size() == 3))
                return std::make_unique<ShowCommand>("warehouse", a.size() == 3 ? a[2] : "main");
            if (a[1] == "orders" && a.size() == 2)
                return std::make_unique<ShowCommand>("orders");
            if (a[1] == "order" && a.size() == 3)
                return std::make_unique<ShowCommand>("order", a[2]);
            if (a[1] == "statistics" && a.size() == 2)
                return std::make_unique<ShowCommand>("statistics");
            if (a[1] == "settings" && a.size() == 2)
                return std::make_unique<ShowCommand>("settings");
            throw std::invalid_argument("Неверные аргументы команды show");
        }
        return {};
    }
};

// команды сохранения используют общий интерфейс существующей цепочки
class SaveShopCommand final : public ICommand {
    std::string filename_;

public:
    explicit SaveShopCommand(std::string filename) : filename_(std::move(filename)) {}
    void execute(ShopFacade& shop) const override {
        shop.saveShop(filename_);
        std::cout << "Магазин сохранён: " << filename_ << '\n';
    }
};

class LoadShopCommand final : public ICommand {
    std::string filename_;

public:
    explicit LoadShopCommand(std::string filename) : filename_(std::move(filename)) {}
    void execute(ShopFacade& shop) const override {
        shop.loadShop(filename_);
        std::cout << "Магазин восстановлен: " << filename_ << '\n';
    }
};

class ActivateDiscountCommand final : public ICommand {
    int percent_;

public:
    explicit ActivateDiscountCommand(int percent) : percent_(percent) {}
    void execute(ShopFacade& shop) const override { shop.activatePromotion("discount", percent_); }
};

// обрабатываем команды лр5 в той же цепочке, что и остальные команды
class SnapshotHandler final : public Handler {
    std::unique_ptr<ICommand> parse(const std::vector<std::string>& args) const override {
        if (args.empty())
            return {};
        if (args[0] == "save" || args[0] == "load") {
            if (args.size() != 2 || args[1].empty())
                throw std::invalid_argument("Укажите имя файла снимка");
            if (args[0] == "save")
                return std::make_unique<SaveShopCommand>(args[1]);
            return std::make_unique<LoadShopCommand>(args[1]);
        }
        if (args[0] == "activate") {
            if (args.size() != 3 || args[1] != "discount")
                throw std::invalid_argument("Формат: activate discount <percent>");
            return std::make_unique<ActivateDiscountCommand>(toInt(args[2]));
        }
        return {};
    }
};
