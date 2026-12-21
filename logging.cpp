#include "logging.hpp"

#include <chrono>
#include <ctime>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace {
    class JsonSerializer {
        static std::string escape(const std::string& value) {
            static const char* hex = "0123456789abcdef";
            std::string result;
            result.reserve(value.size() + 8);
            for (unsigned char ch : value) {
                switch (ch) {
                case '"':
                    result += "\\\"";
                    break;
                case '\\':
                    result += "\\\\";
                    break;
                case '\b':
                    result += "\\b";
                    break;
                case '\f':
                    result += "\\f";
                    break;
                case '\n':
                    result += "\\n";
                    break;
                case '\r':
                    result += "\\r";
                    break;
                case '\t':
                    result += "\\t";
                    break;
                default:
                    if (ch < 0x20) {
                        result += "\\u00";
                        result += hex[(ch >> 4) & 0x0F];
                        result += hex[ch & 0x0F];
                    } else {
                        result += static_cast<char>(ch);
                    }
                }
            }
            return result;
        }

    public:
        static std::string serialize(const LogEvent& event) {
            std::ostringstream result;
            result << "{\"timestamp\":\"" << escape(event.timestamp) << "\",\"level\":\""
                   << escape(event.level) << "\",\"source\":\"" << escape(event.source) << "\",\"message\":\""
                   << escape(event.message) << "\"}";
            return result.str();
        }
    };

    std::string csvField(std::string value) {
        for (char& ch : value) {
            if (ch == ';' || ch == '\n' || ch == '\r')
                ch = ' ';
        }
        bool quote = value.find('"') != std::string::npos;
        std::string escaped;
        escaped.reserve(value.size() + 2);
        for (char ch : value) {
            if (ch == '"')
                escaped += "\"\"";
            else
                escaped += ch;
        }
        return quote ? "\"" + escaped + "\"" : escaped;
    }

    std::string textTimestamp(std::string timestamp) {
        const auto separator = timestamp.find('T');
        if (separator != std::string::npos)
            timestamp[separator] = ' ';
        return timestamp;
    }

    std::string textField(std::string value) {
        for (char& ch : value)
            if (ch == '\n' || ch == '\r')
                ch = ' ';
        return value;
    }

    std::string defaultText(const LogEvent& event) {
        return TextFormatter().format(event);
    }
} // namespace

std::string LogEvent::currentTimestamp() {
    const auto now = std::chrono::system_clock::now();
    const std::time_t time = std::chrono::system_clock::to_time_t(now);
    std::tm local{};
#if defined(_WIN32)
    localtime_s(&local, &time);
#else
    localtime_r(&time, &local);
#endif
    std::ostringstream result;
    result << std::put_time(&local, "%Y-%m-%dT%H:%M:%S");
    return result.str();
}

LogEvent LogEvent::create(const std::string& level, const std::string& source, const std::string& message) {
    return {currentTimestamp(), level, source, message};
}

std::string TextFormatter::format(const LogEvent& event) const {
    std::ostringstream result;
    result << '[' << textTimestamp(event.timestamp) << "] [" << textField(event.level) << "] ["
           << textField(event.source) << "] " << textField(event.message);
    return result.str();
}

std::string JsonFormatter::format(const LogEvent& event) const {
    return JsonSerializer::serialize(event);
}

std::string CsvFormatter::format(const LogEvent& event) const {
    std::ostringstream result;
    result << csvField(textTimestamp(event.timestamp)) << ';' << csvField(event.level) << ';'
           << csvField(event.source) << ';' << csvField(event.message);
    return result.str();
}

std::unique_ptr<ILogFormatter> createFormatter(const std::string& type) {
    if (type == "text")
        return std::make_unique<TextFormatter>();
    if (type == "json")
        return std::make_unique<JsonFormatter>();
    if (type == "csv")
        return std::make_unique<CsvFormatter>();
    throw std::invalid_argument("Формат должен быть text, json или csv");
}

void ConsoleLogger::log(const LogEvent& event) {
    write(defaultText(event));
}

void ConsoleLogger::write(const std::string& formattedMessage) {
    std::cout << formattedMessage << '\n';
    std::cout.flush();
    if (!std::cout)
        throw std::runtime_error("Ошибка записи в консоль");
}

FileLogger::FileLogger(const std::string& fileName) : fileName_(fileName) {
    if (fileName_.empty())
        throw std::invalid_argument("Имя файла журнала не может быть пустым");
    file_.open(fileName_, std::ios::out | std::ios::app);
    if (!file_.is_open())
        throw std::runtime_error("Не удалось открыть файл журнала: " + fileName_);
}

void FileLogger::log(const LogEvent& event) {
    write(defaultText(event));
}

void FileLogger::write(const std::string& formattedMessage) {
    if (!file_.is_open())
        throw std::runtime_error("Файл журнала закрыт: " + fileName_);
    file_ << formattedMessage << '\n';
    file_.flush();
    if (!file_)
        throw std::runtime_error("Ошибка записи в файл журнала: " + fileName_);
}

const std::string& FileLogger::fileName() const {
    return fileName_;
}

void NullLogger::log(const LogEvent&) {}
void NullLogger::write(const std::string&) {}

void logSafely(const std::shared_ptr<ILogger>& logger, const LogEvent& event) noexcept {
    if (!logger)
        return;
    try {
        logger->log(event);
    } catch (const std::exception& error) {
        std::cerr << "[LOGGING ERROR] " << error.what() << '\n';
    } catch (...) {
        std::cerr << "[LOGGING ERROR] Неизвестная ошибка записи журнала\n";
    }
}

LoggingProxy::LoggingProxy()
    : currentLogger_(std::make_unique<ConsoleLogger>()), formatter_(std::make_unique<TextFormatter>()) {}

LoggingProxy::LoggingProxy(std::unique_ptr<ILogger> logger, std::unique_ptr<ILogFormatter> formatter)
    : currentLogger_(std::move(logger)), formatter_(std::move(formatter)) {
    if (!currentLogger_ || !formatter_) {
        throw std::invalid_argument("LoggingProxy требует логгер и форматтер");
    }
}

// применяем форматтер один раз и отправляем строку текущему логгеру
void LoggingProxy::log(const LogEvent& event) {
    if (!currentLogger_ || !formatter_)
        throw std::logic_error("LoggingProxy не настроен");
    const std::string formatted = formatter_->format(event);
    currentLogger_->write(formatted);
}

void LoggingProxy::write(const std::string& formattedMessage) {
    if (!currentLogger_)
        throw std::logic_error("В LoggingProxy не выбран логгер");
    currentLogger_->write(formattedMessage);
}

void LoggingProxy::setLogger(std::unique_ptr<ILogger> logger) {
    if (!logger)
        throw std::invalid_argument("Нельзя установить пустой логгер");
    currentLogger_ = std::move(logger);
}

void LoggingProxy::setFormatter(std::unique_ptr<ILogFormatter> formatter) {
    if (!formatter)
        throw std::invalid_argument("Нельзя установить пустой форматтер");
    formatter_ = std::move(formatter);
}

// создаём новый логгер до замены, чтобы сохранить старый при ошибке открытия
void LoggingProxy::setLoggerFromString(const std::string& type, const std::string& fileName) {
    if (type == "console")
        setLogger(std::make_unique<ConsoleLogger>());
    else if (type == "file")
        setLogger(std::make_unique<FileLogger>(fileName));
    else if (type == "null")
        setLogger(std::make_unique<NullLogger>());
    else
        throw std::invalid_argument("Логгер должен быть console, file или null");
}

void LoggingProxy::setFormatterFromString(const std::string& type) {
    setFormatter(createFormatter(type));
}
