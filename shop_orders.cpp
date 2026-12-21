#include "shop_orders.hpp"

std::ostream& operator<<(std::ostream& out, const Order& order) {
    std::string compact = order.toString();
    std::replace(compact.begin(), compact.end(), '\n', ' ');
    std::replace(compact.begin(), compact.end(), '\r', ' ');
    return out << compact;
}

bool CourierDelivery::available(const Order& o) const {
    return (o.region() == Region::Spb || o.region() == Region::Moscow) && o.totalWeight().grams() <= 20000;
}
bool PickupDelivery::available(const Order& o) const {
    return o.region() == Region::Spb;
}
bool PostalDelivery::available(const Order& o) const {
    return o.region() == Region::Other && o.totalWeight().grams() <= 10000;
}
