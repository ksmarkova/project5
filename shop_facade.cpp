#include "shop_commands.hpp"

void ShopFacade::processInput(const std::string& line, const Handler& chain) {
    const std::vector<std::string> arguments = tokenize(line);
    const bool loggingControl =
        !arguments.empty() && (arguments[0] == "set_logger" || arguments[0] == "set_format");
    try {
        // Служебные команды меняют конфигурацию журнала и не записываются,
        // чтобы не смешивать форматы в одном файле. Ошибка логирования
        // не должна блокировать выполнение пользовательской команды.
        if (!loggingControl && !arguments.empty())
            logSafely(logger_, LogEvent::create("INFO", "USER", line));
        auto command = chain.handle(arguments);
        command->execute(*this);
    } catch (const std::exception& error) {
        errorHandler_->reportError(error.what());
        throw;
    }
}
