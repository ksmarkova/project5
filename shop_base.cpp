#include "shop_base.hpp"

std::string statusName(Status s) {
    switch (s) {
    case Status::Pending:
        return "ожидает оплаты";
    case Status::Paid:
        return "оплачен";
    case Status::Shipped:
        return "отправлен";
    case Status::Delivered:
        return "доставлен";
    case Status::Cancelled:
        return "отменён";
    }
    return "неизвестен";
}
std::string regionName(Region r) {
    switch (r) {
    case Region::Spb:
        return "Санкт-Петербург";
    case Region::Moscow:
        return "Москва";
    case Region::Other:
        return "другой регион РФ";
    }
    return "неизвестен";
}
std::ostream& operator<<(std::ostream& out, const Product& product) {
    out << "Product{id=" << product.id() << ", type=" << product.typeName() << ", name=\"" << product.name()
        << "\", category=" << product.category() << ", price=" << product.price().str()
        << ", quantity=" << product.stock().value() << ", weight=" << product.unitWeight().str() << '}';
    return out;
}
std::ostream& operator<<(std::ostream& out, const Warehouse& warehouse) {
    out << "Warehouse{" << warehouse.name() << ", capacity=" << warehouse.size() << '/' << warehouse.maxSize()
        << ", products=[";
    bool first = true;
    for (auto i = warehouse.begin(); i != warehouse.end(); ++i) {
        if (!first)
            out << ", ";
        out << *i;
        first = false;
    }
    return out << "]}";
}
void Product::transferTo(Warehouse& other) const {
    other.addProduct(clone());
}
