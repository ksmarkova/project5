#include "shop_facade.hpp"
#include <charconv>
#include <climits>
#include <filesystem>
#define PICOJSON_USE_INT64
#include "third_party/picojson.h"

namespace {
    using Json = picojson::value;
    using Object = picojson::object;
    using Array = picojson::array;

    void require(bool condition, const char* message) {
        if (!condition)
            throw std::runtime_error(message);
    }

    template <class T> const T& checked(const Json& value) {
        require(value.is<T>(), "Некорректный тип поля снимка");
        return value.get<T>();
    }

    template <class T> const T& field(const Object& object, const char* name) {
        const auto found = object.find(name);
        if (found == object.end())
            throw std::runtime_error(std::string("Нет поля снимка: ") + name);
        return checked<T>(found->second);
    }

    Json number(std::int64_t value) {
        return Json(value);
    }

    int integer(const Object& object, const char* name, int min = 0, int max = INT_MAX) {
        const auto value = field<std::int64_t>(object, name);
        require(value >= min && value <= max, "Число вне диапазона");
        return static_cast<int>(value);
    }

    const char* deliveryCode(const IDelivery& delivery) {
        if (delivery.identity() == "courier-v1")
            return "courier";
        if (delivery.identity() == "pickup-v1")
            return "pickup";
        if (delivery.identity() == "postal-v1")
            return "postal";
        throw std::runtime_error("Неизвестный способ доставки");
    }

    Object describePromotion(const IPromotion& promotion) {
        int rate = 0;
        if (auto discount = dynamic_cast<const PercentageDiscount*>(&promotion))
            rate = discount->rate();
        if (auto cashback = dynamic_cast<const CashbackPromotion*>(&promotion))
            rate = cashback->rate();
        Object data{{"code", Json(promotion.code())}, {"basisPoints", number(rate)}};
        if (auto gift = dynamic_cast<const GiftPromotion*>(&promotion))
            data.emplace("giftName", Json(gift->giftName()));
        return data;
    }

    // используем те же стратегии при создании заказа и при загрузке
    std::shared_ptr<const IPromotion> makePromotion(const std::string& code, int rate) {
        if (code == "discount")
            return std::make_shared<PercentageDiscount>(rate);
        if (code == "cashback")
            return std::make_shared<CashbackPromotion>(rate);
        if (code == "free" && rate == 0)
            return std::make_shared<FreeDeliveryPromotion>();
        if (code == "gift" && rate == 0)
            return std::make_shared<GiftPromotion>();
        throw std::runtime_error("Неизвестная акция или неверная ставка");
    }

    // записываем остатки, резервы и точные цены в копейках
    std::shared_ptr<const IPromotion> readPromotion(const Object& data) {
        const auto& code = field<std::string>(data, "code");
        const int rate = integer(data, "basisPoints");
        const auto gift = data.find("giftName");
        if (code == "gift" && rate == 0 && gift != data.end())
            return std::make_shared<GiftPromotion>(checked<std::string>(gift->second));
        return makePromotion(code, rate);
    }

    Array describeWarehouse(const Warehouse& warehouse) {
        Array products;
        for (const auto& product : warehouse) {
            auto type = product.typeName();
            for (char& ch : type)
                if (ch >= 'A' && ch <= 'Z')
                    ch = static_cast<char>(ch - 'A' + 'a');
            products.emplace_back(Object{{"id", number(product.id())},
                                         {"type", Json(type)},
                                         {"name", Json(product.name())},
                                         {"category", Json(product.category())},
                                         {"price", number(product.price().kopecks())},
                                         {"quantity", number(product.stock().value())},
                                         {"grams", number(product.unitWeight().grams())},
                                         {"reserved", number(warehouse.reserved(product.id()))}});
        }
        return products;
    }
} // namespace

void ShopFacade::activatePromotion(const std::string& code, int percent) {
    require(percent >= 0 && percent <= 100, "Процент вне диапазона");
    activePromotion_ = makePromotion(code, percent * 100);
}

// фасад собирает снимок по текущему состоянию магазина
ShopMemento ShopFacade::createMemento() const {
    // в снимке остаются значения полей, а связи записываются через id
    Array orders;
    // в снимок заказа входят исторические цены, способы доставки и параметры акций
    for (const auto& entry : manager_.orders_) {
        const Order& order = *entry.second;
        Array items;
        for (const auto& item : order.items_) {
            items.emplace_back(Object{{"productId", number(item.productId)},
                                      {"quantity", number(item.quantity)},
                                      {"name", Json(item.name)},
                                      {"category", Json(item.category)},
                                      {"price", number(item.unitPrice.kopecks())},
                                      {"grams", number(item.unitWeight.grams())}});
        }
        Array promotions;
        for (const auto& promo : order.promotions_)
            promotions.emplace_back(describePromotion(*promo));
        orders.emplace_back(Object{{"id", Json(order.id_)},
                                   {"customer", Json(order.customer_)},
                                   {"createdAt", Json(order.createdAt_)},
                                   {"region", number(static_cast<int>(order.region_))},
                                   {"status", number(static_cast<int>(order.status_))},
                                   {"items", Json(items)},
                                   {"delivery", Json(std::string(deliveryCode(*order.delivery_)))},
                                   {"promotions", Json(promotions)},
                                   {"reserved", Json(order.reserved_)},
                                   {"paid", Json(order.hasPaid_)},
                                   {"paidAmount", number(order.paidAmount().kopecks())},
                                   {"cashback", number(order.cashbackAmount().kopecks())}});
    }
    const Object settings{{"mainLimit", number(static_cast<std::int64_t>(main_.maxSize()))},
                          {"reserveLimit", number(static_cast<std::int64_t>(reserve_.maxSize()))},
                          {"orderLimit", number(static_cast<std::int64_t>(manager_.limit_))},
                          {"nextOrder", number(manager_.next_)},
                          {"courier", Json(courier_->enabled_)},
                          {"pickup", Json(pickup_->enabled_)},
                          {"postal", Json(postal_->enabled_)}};
    return ShopMemento(Json(Object{{"main", Json(describeWarehouse(main_))},
                                   {"reserve", Json(describeWarehouse(reserve_))},
                                   {"settings", Json(settings)},
                                   {"orders", Json(orders)},
                                   {"activePromotion",
                                    activePromotion_ ? Json(describePromotion(*activePromotion_)) : Json()}})
                           .serialize());
}

void ShopFacade::restore(const ShopMemento& snapshot) {
    Json json;
    std::string error;
    const auto& body = snapshot.body_;
    const auto end = picojson::parse(json, body.cbegin(), body.cend(), &error);
    require(error.empty() &&
                std::all_of(end, body.cend(),
                            [](char ch) { return ch == ' ' || ch == '\r' || ch == '\n' || ch == '\t'; }),
            "Некорректный JSON снимка");
    // после разбора json проверяем обязательные поля и их типы
    const auto& root = checked<Object>(json);
    const auto& settings = field<Object>(root, "settings");

    // собираем временный магазин, рабочие данные пока не меняются
    ShopFacade staged(false);
    staged.setLogger("null");
    staged.main_.limit_ = static_cast<std::size_t>(integer(settings, "mainLimit", 1));
    staged.reserve_.limit_ = static_cast<std::size_t>(integer(settings, "reserveLimit", 1));
    staged.manager_.limit_ = static_cast<std::size_t>(integer(settings, "orderLimit", 1));
    staged.manager_.next_ = integer(settings, "nextOrder", 1001, INT_MAX - 1);
    const bool courierEnabled = field<bool>(settings, "courier");
    const bool pickupEnabled = field<bool>(settings, "pickup");
    const bool postalEnabled = field<bool>(settings, "postal");
    const auto& active = root.at("activePromotion");
    if (!active.is<picojson::null>()) {
        const auto& data = checked<Object>(active);
        staged.activePromotion_ = readPromotion(data);
    }

    // сначала собираем оба склада и запоминаем заявленные резервы
    std::map<int, int> savedReserves;
    for (const std::string location : {"main", "reserve"}) {
        for (const auto& value : field<Array>(root, location.c_str())) {
            const auto& data = checked<Object>(value);
            const int id = integer(data, "id", 1);
            const int quantity = integer(data, "quantity");
            const int reserved = integer(data, "reserved", 0, quantity);
            require(location == "main" || reserved == 0, "Резерв допустим только на основном складе");
            staged.addProduct(field<std::string>(data, "type"), id, field<std::string>(data, "name"),
                              Price(field<std::int64_t>(data, "price")), quantity,
                              Weight(field<std::int64_t>(data, "grams")), location);
            require(staged.warehouse(location).findById(id)->category() ==
                        field<std::string>(data, "category"),
                    "Категория расходится с типом товара");
            if (reserved)
                savedReserves.emplace(id, reserved);
        }
    }

    // восстанавливаем строки заказов по сохранённым ценам
    for (const auto& value : field<Array>(root, "orders")) {
        const auto& data = checked<Object>(value);
        const auto& id = field<std::string>(data, "id");
        const auto& customer = field<std::string>(data, "customer");
        int serial = 0;
        require(id.size() > 1 && id.front() == 'O' && !customer.empty(), "Неверные данные заказа");
        const auto parsed = std::from_chars(id.data() + 1, id.data() + id.size(), serial);
        require(parsed.ec == std::errc{} && parsed.ptr == id.data() + id.size() && serial >= 1001 &&
                    serial < staged.manager_.next_ && id == "O" + std::to_string(serial),
                "Неверный ID заказа");

        auto order =
            std::make_unique<Order>(id, customer, static_cast<Region>(integer(data, "region", 0, 2)));
        order->createdAt_ = field<std::string>(data, "createdAt");
        require(!order->createdAt_.empty(), "Не указана дата заказа");
        // восстанавливаем статус и проверяем, что он согласуется с оплатой и резервом
        const Status status = static_cast<Status>(integer(data, "status", 0, 4));
        const auto& deliveryName = field<std::string>(data, "delivery");
        order->setDelivery(staged.delivery(deliveryName));
        for (const auto& item : field<Array>(data, "items")) {
            const auto& row = checked<Object>(item);
            order->items_.push_back({integer(row, "productId", 1), integer(row, "quantity", 1),
                                     field<std::string>(row, "name"), field<std::string>(row, "category"),
                                     Price(field<std::int64_t>(row, "price")),
                                     Weight(field<std::int64_t>(row, "grams"))});
        }
        require(!order->items_.empty(), "В заказе нет позиций");
        for (const auto& item : field<Array>(data, "promotions")) {
            const auto& promo = checked<Object>(item);
            order->addPromotion(readPromotion(promo));
        }

        // сохраняем цену на момент заказа и восстанавливаем учёт продаж
        const bool paid = field<bool>(data, "paid");
        const bool reserved = field<bool>(data, "reserved");
        require(status == Status::Cancelled || paid == (status != Status::Pending),
                "Оплата расходится со статусом");
        require(reserved == (status == Status::Pending || status == Status::Paid), "Неверный резерв заказа");
        const Pricing pricing = order->calculate();
        if (paid) {
            order->paid_ = pricing;
            order->hasPaid_ = true;
            staged.manager_.gross_ += pricing.total;
            if (status == Status::Cancelled)
                staged.manager_.refunds_ += pricing.total;
            else
                staged.manager_.bonuses_[customer] += pricing.cashback;
        }
        require(order->paidAmount().kopecks() == field<std::int64_t>(data, "paidAmount") &&
                    order->cashbackAmount().kopecks() == field<std::int64_t>(data, "cashback"),
                "Суммы заказа не совпадают");
        order->status_ = status;
        order->reserved_ = reserved;
        if (reserved) {
            std::set<int> ids;
            for (const auto& item : order->items_) {
                require(ids.insert(item.productId).second, "Повторная позиция заказа");
                staged.main_.reserve({{item.productId, item.quantity}});
            }
        }

        if (status == Status::Pending || status == Status::Paid || status == Status::Shipped)
            require(staged.manager_.canCreate(customer), "Превышен лимит заказов клиента");
        // привязываем заказ к доставке и менеджеру рабочего магазина
        // переносим заказ на прокси доставки рабочего магазина, у которого свой срок жизни
        order->delivery_ = delivery(deliveryName);
        order->subscribe(manager_);
        require(staged.manager_.orders_.emplace(id, std::move(order)).second, "Повторный ID заказа");
    }

    // сверяем резервы из файла с суммой позиций действующих заказов
    std::map<int, int> actualReserves(staged.main_.reserved_.begin(), staged.main_.reserved_.end());
    require(savedReserves == actualReserves, "Резервы склада расходятся с заказами");

    // меняем состояние только после полной проверки, ссылки посредника остаются действительными
    staged.main_.setLogger(logger_);
    staged.reserve_.setLogger(logger_);
    main_ = std::move(staged.main_);
    reserve_ = std::move(staged.reserve_);
    manager_.orders_.swap(staged.manager_.orders_);
    manager_.bonuses_.swap(staged.manager_.bonuses_);
    manager_.gross_ = staged.manager_.gross_;
    manager_.refunds_ = staged.manager_.refunds_;
    manager_.next_ = staged.manager_.next_;
    manager_.limit_ = staged.manager_.limit_;
    activePromotion_.swap(staged.activePromotion_);
    courier_->enabled_ = courierEnabled;
    pickup_->enabled_ = pickupEnabled;
    postal_->enabled_ = postalEnabled;
    courier_->cache_.clear();
    pickup_->cache_.clear();
    postal_->cache_.clear();
}

void ShopFacade::saveShop(const std::string& filename) const {
    ShopSaver::save(createMemento(), filename);
    logSafely(logger_, LogEvent::create("INFO", "SAVE", filename));
}

void ShopFacade::loadShop(const std::string& filename) {
    restore(ShopLoader::load(filename));
    logSafely(logger_, LogEvent::create("INFO", "LOAD", filename));
}
