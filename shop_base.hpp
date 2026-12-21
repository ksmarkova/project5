#pragma once

#include "logging.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <functional>
#include <fstream>
#include <cstdio>
#include <iostream>
#include <limits>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

// Денежные суммы хранятся в копейках, масса — в граммах.
class Price {
    std::int64_t value_ = 0;

public:
    Price() = default;
    explicit Price(std::int64_t kopecks) : value_(kopecks) {
        if (kopecks < 0)
            throw std::invalid_argument("Цена не может быть отрицательной");
    }
    static Price rubles(double v) {
        if (!std::isfinite(v) || v < 0 || v > 9e15)
            throw std::invalid_argument("Некорректная цена в рублях");
        return Price(static_cast<std::int64_t>(std::llround(v * 100)));
    }
    static Price percent(const Price& p, int bp) {
        if (bp < 0 || bp > 10000)
            throw std::invalid_argument("Процент должен быть от 0 до 100%");
        return Price((p.value_ / 10000) * bp + ((p.value_ % 10000) * bp + 5000) / 10000);
    }
    std::int64_t kopecks() const { return value_; }
    std::string str() const {
        std::ostringstream s;
        s << value_ / 100 << ',' << std::setw(2) << std::setfill('0') << value_ % 100 << " руб.";
        return s.str();
    }
    Price times(int q) const {
        if (q < 0 || (q && value_ > std::numeric_limits<std::int64_t>::max() / q))
            throw std::overflow_error("Переполнение суммы");
        return Price(value_ * q);
    }
    Price operator+(Price p) const {
        if (p.value_ > std::numeric_limits<std::int64_t>::max() - value_)
            throw std::overflow_error("Переполнение суммы");
        return Price(value_ + p.value_);
    }
    Price operator-(Price p) const {
        if (p.value_ > value_)
            throw std::invalid_argument("Денежная сумма стала отрицательной");
        return Price(value_ - p.value_);
    }
    Price& operator+=(Price p) { return *this = *this + p; }
    Price& operator-=(Price p) { return *this = *this - p; }
    bool operator==(Price p) const { return value_ == p.value_; }
    bool operator!=(Price p) const { return !(*this == p); }
};

class Quantity {
    int value_ = 0;

public:
    explicit Quantity(int v = 0) : value_(v) {
        if (v < 0)
            throw std::invalid_argument("Количество не может быть отрицательным");
    }
    int value() const { return value_; }
    void changeBy(int d) {
        long long n = static_cast<long long>(value_) + d;
        if (n < 0)
            throw std::invalid_argument("Недостаточно товара на складе");
        if (n > std::numeric_limits<int>::max())
            throw std::overflow_error("Слишком большое количество");
        value_ = static_cast<int>(n);
    }
};

class Weight {
    std::int64_t grams_ = 0;

public:
    explicit Weight(std::int64_t g = 0) : grams_(g) {
        if (g < 0)
            throw std::invalid_argument("Масса не может быть отрицательной");
    }
    static Weight kg(double v) {
        if (!std::isfinite(v) || v < 0 || v > 9e15)
            throw std::invalid_argument("Некорректная масса в кг");
        return Weight(static_cast<std::int64_t>(std::llround(v * 1000)));
    }
    std::int64_t grams() const { return grams_; }
    std::string str() const {
        std::ostringstream s;
        s << grams_ / 1000 << ',' << std::setw(3) << std::setfill('0') << grams_ % 1000 << " кг";
        return s.str();
    }
    Weight operator+(Weight w) const {
        if (w.grams_ > std::numeric_limits<std::int64_t>::max() - grams_)
            throw std::overflow_error("Переполнение массы");
        return Weight(grams_ + w.grams_);
    }
    Weight times(int q) const {
        if (q < 0 || (q && grams_ > std::numeric_limits<std::int64_t>::max() / q))
            throw std::overflow_error("Переполнение массы");
        return Weight(grams_ * q);
    }
};

enum class Region { Spb, Moscow, Other };
enum class Status { Pending, Paid, Shipped, Delivered, Cancelled };
std::string statusName(Status s);
std::string regionName(Region r);

class Warehouse;
// товар хранит свои характеристики, фабрика выбирает конкретный тип
class Product {
    int id_;
    std::string name_, category_;
    Price price_;
    Quantity stock_;
    Weight weight_;

public:
    Product(int id, std::string name, std::string category, Price price, Quantity stock, Weight weight)
        : id_(id), name_(std::move(name)), category_(std::move(category)), price_(price), stock_(stock),
          weight_(weight) {
        if (id <= 0 || name_.empty() || category_.empty())
            throw std::invalid_argument("Некорректные данные товара");
    }
    virtual ~Product() = default;
    int id() const { return id_; }
    int getId() const { return id_; }
    const std::string& name() const { return name_; }
    const std::string& getName() const { return name_; }
    const std::string& category() const { return category_; }
    const std::string& getCategory() const { return category_; }
    Price price() const { return price_; }
    Price getPrice() const { return price_; }
    Quantity stock() const { return stock_; }
    Quantity getQuantity() const { return stock_; }
    Weight unitWeight() const { return weight_; }
    Weight getWeight() const { return weight_; }
    void setPrice(Price p) { price_ = p; }
    // после изменения остатка на складе должно хватать товара на принятые заказы
    void changeStock(int d) { stock_.changeBy(d); }
    void changeQuantity(int d) { changeStock(d); }
    virtual std::string typeName() const { return "Товар"; }
    virtual std::unique_ptr<Product> clone() const { return std::make_unique<Product>(*this); }
    void transferTo(Warehouse& other) const;
};

class Electronics : public Product {
public:
    Electronics(int i, std::string n, Price p, Quantity q, Weight w)
        : Product(i, std::move(n), "electronics", p, q, w) {}
};
class Clothing : public Product {
public:
    Clothing(int i, std::string n, Price p, Quantity q, Weight w)
        : Product(i, std::move(n), "clothing", p, q, w) {}
};
class Food : public Product {
public:
    Food(int i, std::string n, Price p, Quantity q, Weight w) : Product(i, std::move(n), "food", p, q, w) {}
};
// у конкретных товаров одинаковые операции вывода типа и полиморфного копирования
#define PRODUCT_TYPE(Name, Base)                                                                             \
    class Name final : public Base {                                                                         \
    public:                                                                                                  \
        using Base::Base;                                                                                    \
        std::string typeName() const override {                                                              \
            return #Name;                                                                                    \
        }                                                                                                    \
        std::unique_ptr<Product> clone() const override {                                                    \
            return std::make_unique<Name>(*this);                                                            \
        }                                                                                                    \
    };
PRODUCT_TYPE(Smartphone, Electronics)
PRODUCT_TYPE(Laptop, Electronics)
PRODUCT_TYPE(TShirt, Clothing)
PRODUCT_TYPE(Jacket, Clothing)
PRODUCT_TYPE(Milk, Food)
PRODUCT_TYPE(Bread, Food)
#undef PRODUCT_TYPE

// сохраняем книжный товар из каталога лр2
class BookProduct final : public Product {
public:
    BookProduct(int id, std::string name, Price price, Quantity stock, Weight weight)
        : Product(id, std::move(name), "books", price, stock, weight) {}
    std::string typeName() const override { return "Book"; }
    std::unique_ptr<Product> clone() const override { return std::make_unique<BookProduct>(*this); }
};

std::ostream& operator<<(std::ostream& out, const Product& product);

// Factory сохраняет имена фабрик работы №1. Цена задаётся в рублях только на границе ввода.
class ProductFactory {
public:
    virtual ~ProductFactory() = default;
    virtual std::unique_ptr<Product> createProduct(int id, const std::string& name, Price price, int qty,
                                                   Weight weight) const = 0;
};
template <class T> class TypedFactory : public ProductFactory {
public:
    std::unique_ptr<Product> createProduct(int id, const std::string& n, Price p, int q,
                                           Weight w) const override {
        return std::make_unique<T>(id, n, p, Quantity(q), w);
    }
};
using SmartphoneFactory = TypedFactory<Smartphone>;
using LaptopFactory = TypedFactory<Laptop>;
using TShirtFactory = TypedFactory<TShirt>;
using JacketFactory = TypedFactory<Jacket>;
using MilkFactory = TypedFactory<Milk>;
using BreadFactory = TypedFactory<Bread>;

// склад владеет товарами и отдельно учитывает резерв по id
class Warehouse {
    friend class ShopFacade;
    std::vector<std::unique_ptr<Product>> products_;
    std::unordered_map<int, int> reserved_;
    std::shared_ptr<ILogger> logger_;
    std::string name_;
    std::size_t limit_;

    void record(const std::string& message, const std::string& level = "INFO") const {
        logSafely(logger_, LogEvent::create(level, "WAREHOUSE", message));
    }
    void canAdd(const Product& p) const {
        if (products_.size() >= limit_)
            throw std::runtime_error("Склад заполнен");
        if (findById(p.id()))
            throw std::invalid_argument("Товар с таким ID уже есть на складе");
    }

public:
    class Iterator {
        using It = std::vector<std::unique_ptr<Product>>::iterator;
        It it_;

    public:
        explicit Iterator(It i) : it_(i) {}
        Product& operator*() const { return **it_; }
        Iterator& operator++() {
            ++it_;
            return *this;
        }
        bool operator!=(const Iterator& x) const { return it_ != x.it_; }
        bool operator==(const Iterator& x) const { return it_ == x.it_; }
    };
    class ConstIterator {
        using It = std::vector<std::unique_ptr<Product>>::const_iterator;
        It it_;

    public:
        explicit ConstIterator(It i) : it_(i) {}
        const Product& operator*() const { return **it_; }
        ConstIterator& operator++() {
            ++it_;
            return *this;
        }
        bool operator!=(const ConstIterator& x) const { return it_ != x.it_; }
    };

    explicit Warehouse(std::size_t limit = 100, std::string name = "Warehouse")
        : name_(std::move(name)), limit_(limit) {
        if (!limit)
            throw std::invalid_argument("Размер склада должен быть положительным");
    }
    // копируем каждый товар через clone(), сохраняя его конкретный тип
    Warehouse(const Warehouse& x) : logger_(x.logger_), name_(x.name_), limit_(x.limit_) {
        if (!x.reserved_.empty())
            throw std::logic_error("Нельзя копировать склад с активными резервами");
        for (const auto& product : x.products_)
            products_.push_back(product->clone());
    }
    Warehouse& operator=(const Warehouse& x) {
        if (this != &x) {
            Warehouse copy(x);
            *this = std::move(copy);
        }
        return *this;
    }
    Warehouse(Warehouse&& x) noexcept
        : products_(std::move(x.products_)), reserved_(std::move(x.reserved_)), logger_(std::move(x.logger_)),
          name_(std::move(x.name_)), limit_(x.limit_) {
        x.limit_ = 0;
        x.reserved_.clear();
    }
    Warehouse& operator=(Warehouse&& x) noexcept {
        if (this != &x) {
            products_ = std::move(x.products_);
            reserved_ = std::move(x.reserved_);
            logger_ = std::move(x.logger_);
            name_ = std::move(x.name_);
            limit_ = x.limit_;
            x.limit_ = 0;
            x.reserved_.clear();
        }
        return *this;
    }

    void setLogger(std::shared_ptr<ILogger> logger) { logger_ = std::move(logger); }
    const std::string& name() const { return name_; }
    void addProduct(std::unique_ptr<Product> product) {
        if (!product)
            throw std::invalid_argument("Пустой товар");
        canAdd(*product);
        products_.push_back(std::move(product));
        std::ostringstream message;
        message << "warehouse " << name_ << ": received " << *products_.back();
        record(message.str());
    }
    Product* findById(int id) {
        for (auto& product : products_)
            if (product->id() == id)
                return product.get();
        return nullptr;
    }
    const Product* findById(int id) const {
        for (const auto& product : products_)
            if (product->id() == id)
                return product.get();
        return nullptr;
    }
    int reserved(int id) const {
        auto i = reserved_.find(id);
        return i == reserved_.end() ? 0 : i->second;
    }
    // доступный остаток равен физическому за вычетом резерва
    int available(int id) const {
        auto product = findById(id);
        if (!product)
            throw std::runtime_error("Товар не найден: " + std::to_string(id));
        return product->stock().value() - reserved(id);
    }
    std::size_t size() const { return products_.size(); }
    Iterator begin() { return Iterator(products_.begin()); }
    Iterator end() { return Iterator(products_.end()); }
    ConstIterator begin() const { return ConstIterator(products_.begin()); }
    ConstIterator end() const { return ConstIterator(products_.end()); }
    std::size_t maxSize() const { return limit_; }
    std::vector<const Product*> findByCategory(const std::string& category) const {
        std::vector<const Product*> result;
        for (const auto& product : products_)
            if (product->category() == category)
                result.push_back(product.get());
        return result;
    }
    std::vector<const Product*> findByPrice(Price price) const {
        std::vector<const Product*> result;
        for (const auto& product : products_)
            if (product->price() == price)
                result.push_back(product.get());
        return result;
    }
    // после изменения остатка на складе должно хватать товара на принятые заказы
    void changeStock(int id, int delta) {
        auto product = findById(id);
        if (!product)
            throw std::runtime_error("Товар не найден");
        if (static_cast<long long>(product->stock().value()) + delta < reserved(id))
            throw std::runtime_error("Новый остаток меньше уже зарезервированного количества");
        product->changeStock(delta);
        std::ostringstream message;
        message << "warehouse " << name_ << ": stock changed by " << delta << " for " << product->name()
                << "; available=" << available(id);
        record(message.str());
    }
    void setPrice(int id, Price price) {
        auto product = findById(id);
        if (!product)
            throw std::runtime_error("Товар не найден");
        product->setPrice(price);
    }
    void removeByIndex(std::size_t index) {
        if (index >= products_.size())
            throw std::out_of_range("Индекс вне склада");
        removeById(products_[index]->id());
    }
    void removeById(int id) {
        if (reserved(id))
            throw std::runtime_error("Нельзя удалить товар с активным резервом");
        auto i =
            std::find_if(products_.begin(), products_.end(), [id](const auto& p) { return p->id() == id; });
        if (i == products_.end())
            throw std::runtime_error("Товар не найден");
        std::ostringstream message;
        message << "warehouse " << name_ << ": write-off " << **i;
        record(message.str());
        products_.erase(i);
    }
    void reserve(const std::vector<std::pair<int, int>>& items) {
        // Сначала проверяются все строки; изменение выполняется только после полной проверки.
        for (auto [id, quantity] : items)
            if (quantity <= 0 || available(id) < quantity)
                throw std::runtime_error("Недостаточный остаток товара ID " + std::to_string(id));
        for (auto [id, quantity] : items) {
            reserved_[id] += quantity;
            const Product* product = findById(id);
            record("warehouse " + name_ + ": reserved " + std::to_string(quantity) + " units of " +
                   product->name());
        }
    }
    // при отмене снимаем резерв, физическое количество остаётся прежним
    void release(const std::vector<std::pair<int, int>>& items) {
        for (auto [id, quantity] : items)
            if (reserved(id) < quantity)
                throw std::logic_error("Нарушен учёт резерва");
        for (auto [id, quantity] : items) {
            const Product* product = findById(id);
            reserved_[id] -= quantity;
            if (!reserved_[id])
                reserved_.erase(id);
            record("warehouse " + name_ + ": released " + std::to_string(quantity) + " reserved units of " +
                   product->name());
        }
    }
    // при отправке списываем и резерв, и физический остаток
    void shipReserved(const std::vector<std::pair<int, int>>& items) {
        for (auto [id, quantity] : items) {
            auto product = findById(id);
            if (!product || reserved(id) < quantity || product->stock().value() < quantity)
                throw std::logic_error("Невозможно списать резерв со склада");
        }
        for (auto [id, quantity] : items) {
            Product* product = findById(id);
            const std::string productName = product->name();
            product->changeStock(-quantity);
            reserved_[id] -= quantity;
            if (!reserved_[id])
                reserved_.erase(id);
            record("warehouse " + name_ + ": shipped " + std::to_string(quantity) + " units of " +
                   productName + "; stock=" + std::to_string(product->stock().value()));
        }
    }
    // сначала проверяем второй склад, затем переносим товар
    void moveTo(int id, Warehouse& destination) {
        Product* product = findById(id);
        if (!product)
            throw std::runtime_error("Товар не найден");
        if (reserved(id))
            throw std::runtime_error("Нельзя переместить товар с активным резервом");
        destination.canAdd(*product);
        std::unique_ptr<Product> copy = product->clone();
        const std::string productName = product->name();
        destination.products_.push_back(std::move(copy));
        auto i =
            std::find_if(products_.begin(), products_.end(), [id](const auto& p) { return p->id() == id; });
        products_.erase(i);
        record("warehouse movement: " + productName + " moved from " + name_ + " to " + destination.name_);
    }
};

std::ostream& operator<<(std::ostream& out, const Warehouse& warehouse);
