#pragma once
#include "shop_base.hpp"

// Strategy для акций.
struct Pricing {
    Price goods, discounted, discount, delivery, cashback, total;
    std::vector<std::string> gifts;
};
class IPromotion {
public:
    virtual ~IPromotion() = default;
    virtual std::string code() const = 0;
    virtual int priority() const = 0;
    virtual void apply(Pricing& p) const = 0;
};
class PercentageDiscount final : public IPromotion {
    int bp_;

public:
    explicit PercentageDiscount(int bp) : bp_(bp) {
        if (bp <= 0 || bp > 10000)
            throw std::invalid_argument("Скидка должна быть от 0 до 100%");
    }
    int rate() const { return bp_; }
    std::string code() const override { return "discount"; }
    int priority() const override { return 10; }
    void apply(Pricing& p) const override {
        auto d = Price::percent(p.discounted, bp_);
        p.discounted -= d;
        p.discount += d;
    }
};
class CashbackPromotion final : public IPromotion {
    int bp_;

public:
    explicit CashbackPromotion(int bp) : bp_(bp) {
        if (bp <= 0 || bp > 10000)
            throw std::invalid_argument("Cashback должен быть от 0 до 100%");
    }
    int rate() const { return bp_; }
    std::string code() const override { return "cashback"; }
    int priority() const override { return 20; }
    void apply(Pricing& p) const override { p.cashback += Price::percent(p.discounted, bp_); }
};
class FreeDeliveryPromotion final : public IPromotion {
public:
    std::string code() const override { return "free"; }
    int priority() const override { return 30; }
    void apply(Pricing& p) const override { p.delivery = Price(); }
};
class GiftPromotion final : public IPromotion {
    std::string giftName_;

public:
    explicit GiftPromotion(std::string giftName = "Подарок магазина") : giftName_(std::move(giftName)) {
        if (giftName_.empty())
            throw std::invalid_argument("Укажите название подарка");
    }
    const std::string& giftName() const noexcept { return giftName_; }

public:
    std::string code() const override { return "gift"; }
    int priority() const override { return 40; }
    void apply(Pricing& p) const override { p.gifts.push_back(giftName_); }
};

// позиция заказа хранит цену и массу на момент оформления
struct OrderItem {
    int productId = 0, quantity = 0;
    std::string name, category;
    Price unitPrice;
    Weight unitWeight;
    Price lineTotal() const { return unitPrice.times(quantity); }
    Weight totalWeight() const { return unitWeight.times(quantity); }
};
class Order;
struct OrderEvent {
    std::string id, customer;
    Status oldStatus, newStatus;
    Price paid, cashback;
};
// наблюдатель получает событие после изменения статуса заказа
class IOrderObserver {
public:
    virtual ~IOrderObserver() = default;
    virtual void onOrderStatusChanged(const OrderEvent&) = 0;
};

// Strategy интерфейс доставки.
class IDelivery {
public:
    virtual ~IDelivery() = default;
    virtual Price cost(const Order&) const = 0;
    virtual bool available(const Order&) const = 0;
    virtual std::string name() const = 0;
    virtual std::string identity() const = 0;
    virtual std::string getEstimatedTime() const { return {}; }
};
class CourierDelivery final : public IDelivery {
public:
    Price cost(const Order&) const override { return Price::rubles(500); }
    bool available(const Order&) const override;
    std::string name() const override { return "Курьер"; }
    std::string identity() const override { return "courier-v1"; }
    std::string getEstimatedTime() const override { return "1–2 дня"; }
};
class PickupDelivery final : public IDelivery {
public:
    Price cost(const Order&) const override { return Price(); }
    bool available(const Order& o) const override;
    std::string name() const override { return "Самовывоз"; }
    std::string identity() const override { return "pickup-v1"; }
    std::string getEstimatedTime() const override { return "1–3 дня"; }
};
class PostalDelivery final : public IDelivery {
public:
    Price cost(const Order&) const override { return Price::rubles(200); }
    bool available(const Order& o) const override;
    std::string name() const override { return "Почта"; }
    std::string identity() const override { return "postal-v1"; }
    std::string getEstimatedTime() const override { return "5–10 дней"; }
};

class Order {
    friend class ShopFacade;
    std::string createdAt_ = LogEvent::create("", "", "").timestamp;
    std::string id_, customer_;
    Region region_;
    Status status_ = Status::Pending;
    std::vector<OrderItem> items_;
    std::shared_ptr<const IDelivery> delivery_;
    std::vector<std::shared_ptr<const IPromotion>> promotions_;
    std::vector<IOrderObserver*> observers_;
    Pricing paid_;
    bool hasPaid_ = false, reserved_ = false;
    // подписчик может отписаться прямо во время уведомления
    void notify(Status old) {
        OrderEvent e{id_,
                     customer_,
                     old,
                     status_,
                     hasPaid_ ? paid_.total : Price(),
                     hasPaid_ ? paid_.cashback : Price()};
        auto copy = observers_;
        for (auto* o : copy)
            if (o && std::find(observers_.begin(), observers_.end(), o) != observers_.end())
                o->onOrderStatusChanged(e);
    }

public:
    Order(std::string id, std::string customer, Region region)
        : id_(std::move(id)), customer_(std::move(customer)), region_(region) {}
    ~Order() = default;
    const std::string& id() const { return id_; }
    const std::string& customer() const { return customer_; }
    Region region() const { return region_; }
    Status status() const { return status_; }
    const std::vector<OrderItem>& items() const { return items_; }
    bool hasReservation() const { return reserved_; }
    void setReservation(bool v) { reserved_ = v; }
    // состав и регион можно менять у черновика без складского резерва
    void setRegion(Region region) {
        if (status_ != Status::Pending || reserved_)
            throw std::logic_error("Регион заказа зафиксирован");
        region_ = region;
    }
    bool removeItem(int productId) {
        if (status_ != Status::Pending || reserved_)
            throw std::logic_error("Состав заказа зафиксирован");
        const auto item = std::find_if(items_.begin(), items_.end(), [productId](const OrderItem& row) {
            return row.productId == productId;
        });
        if (item == items_.end())
            return false;
        items_.erase(item);
        return true;
    }
    void addItem(const Product& p, int q) {
        if (status_ != Status::Pending || q <= 0)
            throw std::invalid_argument("Нельзя добавить эту позицию");
        items_.push_back({p.id(), q, p.name(), p.category(), p.price(), p.unitWeight()});
    }
    void setDelivery(std::shared_ptr<const IDelivery> d) {
        if (status_ != Status::Pending || !d)
            throw std::invalid_argument("Некорректная доставка");
        delivery_ = std::move(d);
    }
    void addPromotion(std::shared_ptr<const IPromotion> p) {
        if (status_ != Status::Pending || !p)
            throw std::invalid_argument("Некорректная акция");
        for (const auto& x : promotions_)
            if (x->code() == p->code())
                throw std::invalid_argument("Эта акция уже добавлена");
        promotions_.push_back(std::move(p));
        std::stable_sort(promotions_.begin(), promotions_.end(),
                         [](const auto& a, const auto& b) { return a->priority() < b->priority(); });
    }
    Weight totalWeight() const {
        Weight w;
        for (const auto& i : items_)
            w = w + i.totalWeight();
        return w;
    }
    // после оплаты возвращаем зафиксированный расчёт, до оплаты применяем текущие стратегии заказа
    Pricing calculate() const {
        if (hasPaid_)
            return paid_;
        if (!delivery_)
            throw std::runtime_error("Не выбрана доставка");
        Pricing p;
        for (const auto& i : items_)
            p.goods += i.lineTotal();
        p.discounted = p.goods;
        p.delivery = delivery_->cost(*this);
        for (const auto& x : promotions_)
            x->apply(p);
        p.total = p.discounted + p.delivery;
        return p;
    }
    Price paidAmount() const { return hasPaid_ ? paid_.total : Price(); }
    Price cashbackAmount() const { return hasPaid_ ? paid_.cashback : Price(); }
    // сохраняем итоговую сумму перед тем, как известить менеджер об оплате
    bool pay() {
        if (status_ == Status::Paid || status_ == Status::Shipped || status_ == Status::Delivered)
            return false;
        if (status_ != Status::Pending)
            throw std::runtime_error("Отменённый заказ нельзя оплатить");
        paid_ = calculate();
        hasPaid_ = true;
        Status old = status_;
        status_ = Status::Paid;
        notify(old);
        return true;
    }
    void ship() {
        if (status_ != Status::Paid)
            throw std::runtime_error("Отправить можно только оплаченный заказ");
        Status old = status_;
        status_ = Status::Shipped;
        notify(old);
    }
    void deliver() {
        if (status_ == Status::Delivered)
            return;
        if (status_ != Status::Shipped)
            throw std::runtime_error("Доставить можно только отправленный заказ");
        Status old = status_;
        status_ = Status::Delivered;
        notify(old);
    }
    bool cancel() {
        if (status_ == Status::Cancelled)
            return false;
        if (status_ != Status::Pending && status_ != Status::Paid)
            throw std::runtime_error("Отменить можно только до отправки");
        Status old = status_;
        status_ = Status::Cancelled;
        notify(old);
        return true;
    }
    bool subscribe(IOrderObserver& o) {
        if (std::find(observers_.begin(), observers_.end(), &o) != observers_.end())
            return false;
        observers_.push_back(&o);
        return true;
    }
    void unsubscribe(IOrderObserver& o) {
        observers_.erase(std::remove(observers_.begin(), observers_.end(), &o), observers_.end());
    }
    std::shared_ptr<const IDelivery> delivery() const { return delivery_; }
    std::string toString() const {
        std::ostringstream s;
        s << "Заказ " << id_ << " | клиент: " << customer_ << " | регион: " << regionName(region_)
          << " | статус: " << statusName(status_) << '\n';
        for (const auto& i : items_)
            s << "  " << i.name << " x" << i.quantity << " — " << i.lineTotal().str() << '\n';
        s << "Масса: " << totalWeight().str() << " | доставка: " << (delivery_ ? delivery_->name() : "нет")
          << '\n';
        if (hasPaid_)
            s << "Зафиксировано к оплате: " << paid_.total.str() << " | cashback: " << paid_.cashback.str()
              << '\n';
        else {
            try {
                s << "К оплате: " << calculate().total.str() << '\n';
            } catch (const std::exception& e) {
                s << "Сумма пока не рассчитана: " << e.what() << '\n';
            }
        }
        return s.str();
    }
};

std::ostream& operator<<(std::ostream& out, const Order& order);

// Proxy: проверяет доступность, кеширует только успешный тариф и журналирует обращения.
class DeliveryProxy final : public IDelivery {
    friend class ShopFacade;
    std::shared_ptr<const IDelivery> real_;
    mutable std::unordered_map<std::string, Price> cache_;
    std::function<void(const std::string&)> log_;
    bool enabled_ = true;
    // тариф зависит от способа доставки, региона и массы заказа
    std::string key(const Order& o) const {
        return real_->identity() + ":" + std::to_string(static_cast<int>(o.region())) + ":" +
               std::to_string(o.totalWeight().grams());
    }

public:
    DeliveryProxy(std::shared_ptr<const IDelivery> d, std::function<void(const std::string&)> log = {})
        : real_(std::move(d)), log_(std::move(log)) {
        if (!real_)
            throw std::invalid_argument("Proxy без реальной доставки");
    }
    Price cost(const Order& o) const override {
        if (!available(o))
            throw std::runtime_error("Доставка «" + name() + "» недоступна для заказа");
        auto k = key(o);
        auto i = cache_.find(k);
        if (i != cache_.end()) {
            if (log_)
                log_(name() + ": cache hit");
            return i->second;
        }
        Price p = real_->cost(o);
        cache_[k] = p;
        if (log_)
            log_(name() + ": расчёт тарифа");
        return p;
    }
    bool available(const Order& o) const override {
        bool ok = enabled_ && real_->available(o);
        if (!ok && log_)
            log_(name() + ": отказ по доступности");
        return ok;
    }
    std::string name() const override { return real_->name(); }
    std::string identity() const override { return real_->identity(); }
    std::string getEstimatedTime() const override { return real_->getEstimatedTime(); }
    void setEnabled(bool v) {
        enabled_ = v;
        cache_.clear();
        if (log_)
            log_(name() + (v ? ": сервис включён" : ": сервис отключён"));
    }
    std::size_t cacheSize() const { return cache_.size(); }
};

struct Statistics {
    std::size_t customers = 0, orders = 0, active = 0;
    Price gross, refunds, net;
};
class OrderManager : public IOrderObserver {
    friend class ShopFacade;
    Warehouse& warehouse_;
    std::map<std::string, std::unique_ptr<Order>> orders_;
    std::shared_ptr<ILogger> logger_;
    std::size_t limit_;
    int next_ = 1001;
    Price gross_, refunds_;
    std::unordered_map<std::string, Price> bonuses_;
    Order& require(const std::string& id) {
        auto i = orders_.find(id);
        if (i == orders_.end())
            throw std::runtime_error("Заказ не найден: " + id);
        return *i->second;
    }
    void record(const std::string& message, const std::string& level = "INFO") const {
        logSafely(logger_, LogEvent::create(level, "ORDER", message));
    }

public:
    explicit OrderManager(Warehouse& warehouse, std::size_t limit = 5)
        : warehouse_(warehouse), limit_(limit) {}
    ~OrderManager() override {
        for (auto& item : orders_)
            item.second->unsubscribe(*this);
    }
    void setLogger(std::shared_ptr<ILogger> logger) { logger_ = std::move(logger); }
    bool canCreate(const std::string& customer) const {
        std::size_t count = 0;
        for (const auto& item : orders_) {
            const Status status = item.second->status();
            if (item.second->customer() == customer &&
                (status == Status::Pending || status == Status::Paid || status == Status::Shipped))
                ++count;
        }
        return count < limit_;
    }
    // менеджер владеет заказом и подписывается на изменение его статуса
    Order& create(const std::string& customer, Region region) {
        if (customer.empty() || !canCreate(customer))
            throw std::runtime_error("Пустой клиент или превышен лимит активных заказов");
        const std::string id = "O" + std::to_string(next_++);
        auto order = std::make_unique<Order>(id, customer, region);
        order->subscribe(*this);
        auto& reference = *order;
        orders_[id] = std::move(order);
        return reference;
    }
    void logCreated(const Order& order) const {
        std::ostringstream message;
        message << "created " << order;
        record(message.str());
    }
    void erasePending(const std::string& id) {
        auto i = orders_.find(id);
        if (i != orders_.end() && i->second->status() == Status::Pending) {
            i->second->unsubscribe(*this);
            orders_.erase(i);
        }
    }
    void addItem(const std::string& orderId, int productId, int quantity) {
        auto product = warehouse_.findById(productId);
        if (!product)
            throw std::runtime_error("Товар не найден: " + std::to_string(productId));
        require(orderId).addItem(*product, quantity);
    }
    Order& find(const std::string& id) { return require(id); }
    const Order& find(const std::string& id) const {
        auto i = orders_.find(id);
        if (i == orders_.end())
            throw std::runtime_error("Заказ не найден: " + id);
        return *i->second;
    }
    const std::map<std::string, std::unique_ptr<Order>>& all() const { return orders_; }
    bool pay(const std::string& id) { return require(id).pay(); }
    void ship(const std::string& id) { require(id).ship(); }
    void deliver(const std::string& id) { require(id).deliver(); }
    bool cancel(const std::string& id) { return require(id).cancel(); }
    Statistics statistics() const {
        Statistics result;
        std::set<std::string> users;
        result.orders = orders_.size();
        result.gross = gross_;
        result.refunds = refunds_;
        result.net = gross_ - refunds_;
        for (const auto& item : orders_) {
            users.insert(item.second->customer());
            const Status status = item.second->status();
            if (status == Status::Pending || status == Status::Paid || status == Status::Shipped)
                ++result.active;
        }
        result.customers = users.size();
        return result;
    }
    Price bonus(const std::string& customer) const {
        auto i = bonuses_.find(customer);
        return i == bonuses_.end() ? Price() : i->second;
    }
    // учитываем выручку, возвраты и кешбэк по фактическим переходам статуса
    void onOrderStatusChanged(const OrderEvent& event) override {
        if (event.oldStatus == Status::Pending && event.newStatus == Status::Paid) {
            gross_ += event.paid;
            bonuses_[event.customer] += event.cashback;
        }
        if (event.oldStatus == Status::Paid && event.newStatus == Status::Cancelled) {
            refunds_ += event.paid;
            bonuses_[event.customer] -= event.cashback;
        }
        record("order " + event.id + ": status changed from " + statusName(event.oldStatus) + " to " +
               statusName(event.newStatus));
    }
};
// Mediator: единственное место координации склада, менеджера заказов и доставки.
class OrderMediator {
    Warehouse& warehouse_;
    OrderManager& manager_;

public:
    OrderMediator(Warehouse& w, OrderManager& m) : warehouse_(w), manager_(m) {}
    // собираем строки по id и проверяем остатки перед созданием заказа
    std::string create(const std::string& customer, Region region, std::shared_ptr<const IDelivery> delivery,
                       const std::vector<std::pair<int, int>>& rows,
                       std::shared_ptr<const IPromotion> promo) {
        if (rows.empty() || !delivery)
            throw std::invalid_argument("Нужны товары и способ доставки");
        std::map<int, int> merged;
        for (auto [id, q] : rows) {
            if (q <= 0)
                throw std::invalid_argument("Количество должно быть положительным");
            if (merged[id] > std::numeric_limits<int>::max() - q)
                throw std::overflow_error("Слишком большое количество в строках заказа");
            merged[id] += q;
        }
        std::vector<std::pair<int, int>> items(merged.begin(), merged.end());
        for (auto [id, q] : items)
            if (!warehouse_.findById(id) || warehouse_.available(id) < q)
                throw std::runtime_error("Недостаточный остаток или отсутствует товар ID " +
                                         std::to_string(id));
        if (!manager_.canCreate(customer))
            throw std::runtime_error("Превышен лимит активных заказов клиента");
        Order* order = nullptr;
        std::string id;
        try {
            order = &manager_.create(customer, region);
            id = order->id();
            for (auto [pid, q] : items)
                manager_.addItem(id, pid, q);
            order->setDelivery(std::move(delivery));
            if (promo)
                order->addPromotion(std::move(promo));
            // проверяем возможность доставки до резервирования товара
            (void)order->calculate();
            warehouse_.reserve(items);
            order->setReservation(true);
        } catch (...) {
            if (order)
                manager_.erasePending(order->id());
            throw;
        }
        manager_.logCreated(*order);
        return id;
    }
    bool pay(const std::string& id) { return manager_.pay(id); }
    void ship(const std::string& id) {
        Order& o = manager_.find(id);
        if (o.status() != Status::Paid)
            throw std::runtime_error("Сначала необходимо оплатить заказ");
        if (!o.delivery() || !o.delivery()->available(o))
            throw std::runtime_error("Отправка отменена: доставка сейчас недоступна");
        if (o.hasReservation()) {
            std::vector<std::pair<int, int>> rows;
            for (const auto& x : o.items())
                rows.push_back({x.productId, x.quantity});
            warehouse_.shipReserved(rows);
            o.setReservation(false);
        }
        manager_.ship(id);
    }
    bool cancel(const std::string& id) {
        Order& o = manager_.find(id);
        if (o.status() == Status::Cancelled)
            return false;
        if (o.status() != Status::Pending && o.status() != Status::Paid)
            throw std::runtime_error("Отменить можно только до отправки");
        if (o.hasReservation()) {
            std::vector<std::pair<int, int>> rows;
            for (const auto& x : o.items())
                rows.push_back({x.productId, x.quantity});
            warehouse_.release(rows);
            o.setReservation(false);
        }
        return manager_.cancel(id);
    }
    void deliver(const std::string& id) { manager_.deliver(id); }
};
