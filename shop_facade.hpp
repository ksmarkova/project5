#pragma once
#include "shop_orders.hpp"
#include "shop_storage.hpp"

class Handler;

class ErrorHandler {
    std::shared_ptr<ILogger> logger_;

public:
    explicit ErrorHandler(std::shared_ptr<ILogger> logger) : logger_(std::move(logger)) {}
    void reportError(const std::string& message) const {
        logSafely(logger_, LogEvent::create("ERROR", "ERROR", message));
    }
};

class PriceManager {
    std::shared_ptr<ILogger> logger_;
    static std::string priceText(Price price) {
        std::ostringstream result;
        result << price.kopecks() / 100 << '.' << std::setw(2) << std::setfill('0') << price.kopecks() % 100;
        return result.str();
    }

public:
    explicit PriceManager(std::shared_ptr<ILogger> logger) : logger_(std::move(logger)) {}
    void changePrice(Warehouse& warehouse, int id, Price newPrice, const std::string& user = "admin") {
        Product* product = warehouse.findById(id);
        if (!product)
            throw std::runtime_error("Товар не найден");
        const Price oldPrice = product->price();
        warehouse.setPrice(id, newPrice);
        if (oldPrice != newPrice && logger_) {
            logSafely(logger_,
                      LogEvent::create("INFO", "PRICE",
                                       "price change: " + product->name() + " old=" + priceText(oldPrice) +
                                           " new=" + priceText(newPrice) + " (user: " + user + ")"));
        }
    }
};

// фасад связывает склады, заказы, доставку и журнал с командами пользователя
class ShopFacade {
    std::shared_ptr<const IPromotion> activePromotion_;
    Warehouse main_{100, "Main"}, reserve_{100, "Secondary"};
    std::shared_ptr<DeliveryProxy> courier_, pickup_, postal_;
    OrderManager manager_{main_, 5};
    OrderMediator mediator_{main_, manager_};
    std::shared_ptr<LoggingProxy> logger_;
    std::shared_ptr<ErrorHandler> errorHandler_;
    std::shared_ptr<PriceManager> priceManager_;

    Warehouse& warehouse(const std::string& name) {
        if (name == "main")
            return main_;
        if (name == "reserve")
            return reserve_;
        throw std::invalid_argument("Склад должен быть main или reserve");
    }
    std::shared_ptr<const IDelivery> delivery(const std::string& name) const {
        if (name == "courier")
            return courier_;
        if (name == "pickup")
            return pickup_;
        if (name == "postal")
            return postal_;
        throw std::invalid_argument("Доставка: courier, pickup или postal");
    }
    static std::shared_ptr<const IPromotion> promotion(const std::string& name) {
        if (name.empty() || name == "none")
            return {};
        if (name == "discount10")
            return std::make_shared<PercentageDiscount>(1000);
        if (name == "cashback5")
            return std::make_shared<CashbackPromotion>(500);
        if (name == "free")
            return std::make_shared<FreeDeliveryPromotion>();
        if (name == "gift")
            return std::make_shared<GiftPromotion>();
        throw std::invalid_argument("Акция: discount10, cashback5, free, gift или none");
    }

public:
    explicit ShopFacade(bool seed = true) {
        logger_ = std::make_shared<LoggingProxy>();
        auto deliveryLog = [this](const std::string& message) {
            logSafely(logger_, LogEvent::create("INFO", "DELIVERY_PROXY", message));
        };
        courier_ = std::make_shared<DeliveryProxy>(std::make_shared<CourierDelivery>(), deliveryLog);
        pickup_ = std::make_shared<DeliveryProxy>(std::make_shared<PickupDelivery>(), deliveryLog);
        postal_ = std::make_shared<DeliveryProxy>(std::make_shared<PostalDelivery>(), deliveryLog);
        if (seed) {
            addProduct("smartphone", 1, "Учебный смартфон", Price::rubles(50000), 3, Weight::kg(0.2), "main");
            addProduct("milk", 2, "Молоко", Price::rubles(120), 4, Weight::kg(1), "main");
            addProduct("bread", 3, "Хлеб", Price::rubles(60), 10, Weight::kg(0.5), "main");
            addProduct("laptop", 4, "Ноутбук", Price::rubles(80000), 2, Weight::kg(2.5), "reserve");
        }
        main_.setLogger(logger_);
        reserve_.setLogger(logger_);
        manager_.setLogger(logger_);
        errorHandler_ = std::make_shared<ErrorHandler>(logger_);
        priceManager_ = std::make_shared<PriceManager>(logger_);
    }

    ShopMemento createMemento() const;
    void restore(const ShopMemento& snapshot);
    void saveShop(const std::string& filename) const;
    void loadShop(const std::string& filename);
    void activatePromotion(const std::string& code, int percent);

    void setLogger(const std::string& type, const std::string& fileName = "shop.log") {
        logger_->setLoggerFromString(type, fileName);
    }
    void setFormat(const std::string& type) { logger_->setFormatterFromString(type); }
    void processInput(const std::string& line, const Handler& chain);

    void addProduct(const std::string& type, int id, const std::string& name, Price price, int quantity,
                    Weight weight, const std::string& warehouseName) {
        if (main_.findById(id) || reserve_.findById(id))
            throw std::invalid_argument("ID уже используется в системе");
        std::unique_ptr<ProductFactory> factory;
        if (type == "smartphone")
            factory = std::make_unique<SmartphoneFactory>();
        else if (type == "laptop")
            factory = std::make_unique<LaptopFactory>();
        else if (type == "tshirt")
            factory = std::make_unique<TShirtFactory>();
        else if (type == "jacket")
            factory = std::make_unique<JacketFactory>();
        else if (type == "milk")
            factory = std::make_unique<MilkFactory>();
        else if (type == "bread")
            factory = std::make_unique<BreadFactory>();
        else if (type == "book")
            factory = std::make_unique<TypedFactory<BookProduct>>();
        else
            throw std::invalid_argument("Тип: smartphone, laptop, tshirt, jacket, milk, bread или book");
        warehouse(warehouseName).addProduct(factory->createProduct(id, name, price, quantity, weight));
    }
    void setPrice(int id, Price newPrice, const std::string& warehouseName,
                  const std::string& user = "admin") {
        priceManager_->changePrice(warehouse(warehouseName), id, newPrice, user);
    }
    void changeStock(int id, int delta, const std::string& warehouseName) {
        warehouse(warehouseName).changeStock(id, delta);
    }
    void remove(int id, const std::string& warehouseName) { warehouse(warehouseName).removeById(id); }
    void move(int id, const std::string& from, const std::string& to) {
        if (from == to)
            throw std::invalid_argument("Склады должны различаться");
        warehouse(from).moveTo(id, warehouse(to));
    }
    // если акция явно не указана, берём действующую акцию магазина
    std::string createOrder(const std::string& customer, Region region, const std::string& deliveryName,
                            const std::vector<std::pair<int, int>>& rows, const std::string& promo) {
        return mediator_.create(customer, region, delivery(deliveryName), rows,
                                promo.empty() ? activePromotion_ : promotion(promo));
    }
    bool pay(const std::string& id) { return mediator_.pay(id); }
    void ship(const std::string& id) { mediator_.ship(id); }
    bool cancel(const std::string& id) { return mediator_.cancel(id); }
    void deliver(const std::string& id) { mediator_.deliver(id); }
    void setDeliveryEnabled(const std::string& name, bool enabled) {
        if (name == "courier")
            courier_->setEnabled(enabled);
        else if (name == "pickup")
            pickup_->setEnabled(enabled);
        else if (name == "postal")
            postal_->setEnabled(enabled);
        else
            throw std::invalid_argument("Неизвестная доставка");
    }
    int available(int id) const { return main_.available(id); }
    const Order& order(const std::string& id) const { return manager_.find(id); }
    Price paid(const std::string& id) const { return manager_.find(id).paidAmount(); }
    Statistics stats() const { return manager_.statistics(); }
    std::string showProducts(const std::string& warehouseName) {
        Warehouse& selectedWarehouse = warehouse(warehouseName);
        std::ostringstream result;
        result << "Склад " << warehouseName << ":\n";
        for (auto i = selectedWarehouse.begin(); i != selectedWarehouse.end(); ++i) {
            Product& product = *i;
            result << "ID " << product.id() << " | " << product.typeName() << " | " << product.name() << " | "
                   << product.category() << " | " << product.price().str() << " | остаток "
                   << product.stock().value() << " | резерв " << selectedWarehouse.reserved(product.id())
                   << " | доступно " << selectedWarehouse.available(product.id()) << " | "
                   << product.unitWeight().str() << '\n';
        }
        if (!selectedWarehouse.size())
            result << "(пусто)\n";
        return result.str();
    }
    std::string showWarehouse(const std::string& warehouseName) {
        std::ostringstream result;
        result << warehouse(warehouseName);
        const std::string snapshot = result.str();
        logSafely(logger_, LogEvent::create("INFO", "WAREHOUSE", "snapshot: " + snapshot));
        return snapshot + '\n';
    }
    std::string showOrders() const {
        std::ostringstream result;
        for (const auto& item : manager_.all())
            result << item.second->toString() << '\n';
        if (manager_.all().empty())
            result << "Заказов пока нет\n";
        return result.str();
    }
    std::string showOrder(const std::string& id) const { return manager_.find(id).toString(); }
    std::string showStats() const {
        const auto statistics = stats();
        std::ostringstream result;
        result << "Заказов: " << statistics.orders << " | клиентов: " << statistics.customers
               << " | активных: " << statistics.active << '\n'
               << "Оплаченный оборот: " << statistics.gross.str()
               << " | возвраты: " << statistics.refunds.str() << " | чистый оборот: " << statistics.net.str()
               << '\n';
        if (activePromotion_) {
            result << "Активная акция: " << activePromotion_->code();
            if (const auto* discount = dynamic_cast<const PercentageDiscount*>(activePromotion_.get()))
                result << " " << discount->rate() / 100 << "%";
            if (const auto* cashback = dynamic_cast<const CashbackPromotion*>(activePromotion_.get()))
                result << " " << cashback->rate() / 100 << "%";
            result << '\n';
        }
        return result.str();
    }
    std::string settings() const {
        return "Валюта: RUB; Price: копейки, округление до ближайшей копейки; Weight: граммы; ввод веса: "
               "кг.\n"
               "Доставки: courier (500 руб., SPB/Moscow, до 20 кг), pickup (0 руб., SPB), postal (200 руб., "
               "Other, до 10 кг).\n"
               "Акции: discount10, cashback5, free, gift. Основной склад: main; учебный второй: reserve.\n"
               "Логирование: set_logger console | set_logger file <имя> | set_logger null; set_format "
               "text|json|csv.\n";
    }
};
